"""Export a compact Russian word and bigram model from Kazuar's text dictionary."""

import argparse
import gzip
import re
from pathlib import Path

WORD = re.compile("[а-я]{1,24}")


def normalize(word):
    return word.casefold().replace("ё", "е")


def read_dictionary(source):
    scores = {}
    known = set()
    pairs = {}
    previous = None
    with gzip.open(source, "rt", encoding="utf-8") as lines:
        for line in lines:
            fields = dict(part.split("=", 1) for part in line.strip().split(",") if "=" in part)
            if "word" in fields:
                word = normalize(fields["word"])
                flags = fields.get("flags", "")
                if WORD.fullmatch(word):
                    known.add(word)
                previous = word if word in known and not flags else None
                if previous:
                    scores[word] = max(scores.get(word, 0), int(fields["f"]))
            elif "bigram" in fields and previous:
                word = normalize(fields["bigram"])
                if WORD.fullmatch(word):
                    pair = (previous, word)
                    pairs[pair] = max(pairs.get(pair, 0), int(fields["f"]))
    return scores, pairs, known


def emit_array(output, declaration, values, columns=16):
    output.write(f"static const {declaration}[] = {{\n")
    for i in range(0, len(values), columns):
        output.write("    " + ", ".join(map(str, values[i : i + columns])) + ",\n")
    output.write("};\n")


def word_hash(word):
    value = 2166136261
    for letter in word:
        value = ((value ^ (ord(letter) - ord("а") + 1)) * 16777619) & 0xFFFFFFFF
    return value


def export(source, destination, limit):
    scores, pairs, known = read_dictionary(source)
    words = sorted(sorted(scores, key=lambda word: (-scores[word], word))[:limit])
    if not words:
        raise ValueError("No Russian words in the dictionary")
    ids = {word: i for i, word in enumerate(words)}
    # Offsets and one-based prefix winners can reach WORD_COUNT itself.
    wide = len(words) > 65535
    index_type = "uint32_t" if wide else "uint16_t"
    bigram_type = "uint64_t" if wide else "uint32_t"
    id_bits = max(16, len(words).bit_length())
    bigrams = sorted(
        ((ids[a] << id_bits) | ids[b], 4 + min(score, 64) // 4)
        for (a, b), score in pairs.items()
        if a in ids and b in ids and score > 0
    )
    suffix_buckets = [[] for _ in range(32 * 32)]
    for index, word in enumerate(words):
        if len(word) >= 3:
            suffix = (ord(word[-2]) - ord("а")) * 32 + ord(word[-1]) - ord("а")
            suffix_buckets[suffix].append(index)
    suffix_order = []
    suffix_starts = []
    for bucket in suffix_buckets:
        suffix_starts.append(len(suffix_order))
        suffix_order.extend(bucket)
    suffix_starts.append(len(suffix_order))
    data = []
    offsets = []
    prefix_best = [0] * (32 * 32)
    prefix_scores = [-1] * (32 * 32)
    next_best = [0] * (32 * 32 * 32)
    next_scores = [-256] * (32 * 32 * 32)
    for index, word in enumerate(words):
        if len(word) > 2:
            prefix = (ord(word[0]) - ord("а")) * 32 + ord(word[1]) - ord("а")
            score = min(scores[word], 255) - (len(word) - 2)
            if score > prefix_scores[prefix]:
                prefix_scores[prefix] = score
                prefix_best[prefix] = index + 1
            by_next = prefix * 32 + ord(word[2]) - ord("а")
            if score > next_scores[by_next]:
                next_scores[by_next] = score
                next_best[by_next] = index + 1
        offsets.append(len(data))
        data.extend((len(word), min(scores[word], 255), *(ord(c) - ord("а") + 1 for c in word)))
    known_hashes = sorted({word_hash(word) for word in known.difference(ids)})
    with destination.open("w", encoding="ascii") as output:
        output.write(f"enum {{ WORD_COUNT = {len(words)}, BIGRAM_COUNT = {len(bigrams)} }};\n")
        output.write(f"typedef {bigram_type} bigram_key_t;\n")
        output.write(f"enum {{ BIGRAM_ID_BITS = {id_bits} }};\n")
        emit_array(output, "uint8_t word_data", data)
        emit_array(output, "uint32_t word_offsets", offsets, 12)
        emit_array(output, f"{index_type} prefix_best", prefix_best)
        output.write("#ifdef NIZKOTENO_NEURAL_MODEL\n")
        emit_array(output, f"{index_type} prefix_next_best", next_best)
        output.write("#endif\n")
        emit_array(output, f"{index_type} suffix_order", suffix_order or [0])
        emit_array(output, f"{index_type} suffix_starts", suffix_starts)
        emit_array(output, "bigram_key_t bigram_keys", [key for key, _ in bigrams] or [0], 10)
        emit_array(output, "uint8_t bigram_weights", [weight for _, weight in bigrams] or [0])
        output.write(f"enum {{ KNOWN_HASH_COUNT = {len(known_hashes)} }};\n")
        emit_array(output, "uint32_t known_hashes", known_hashes or [0], 10)
    print(f"{len(words)} words, {len(bigrams)} bigrams, {len(known_hashes)} additional spelling guards")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--words", type=int, default=30000)
    args = parser.parse_args()
    if args.words < 1:
        parser.error("--words must be positive")
    export(args.source, args.destination, args.words)
