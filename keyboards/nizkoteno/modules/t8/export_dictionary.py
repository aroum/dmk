"""Generate the Russian T8 dictionary in grouped-key order."""

import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "language_model"))
from export_model import emit_array, read_dictionary

GROUPS = ("илъэ", "ажмч", "евфщ", "одхш", "рпыь", "сбзя", "тгую", "нйкц")
ALPHABET = "абвгдежзийклмнопрстуфхцчшщъыьэюя"
KEYS = {letter: key for key, group in enumerate(GROUPS) for letter in group}
LETTERS = {letter: i + 1 for i, letter in enumerate(ALPHABET)}


def export(source, output, limit):
    scores, pairs, _ = read_dictionary(source)
    chosen = sorted(scores, key=lambda word: (-scores[word], word))[:limit]
    words = sorted(chosen, key=lambda word: (tuple(KEYS[letter] for letter in word), word))
    ids = {word: i for i, word in enumerate(words)}
    packed = []
    offsets = []
    for word in words:
        offsets.append(len(packed))
        packed.extend((len(word), min(scores[word], 255), *(LETTERS[letter] for letter in word)))
    bits = len(words).bit_length()
    bigrams = sorted(
        ((ids[a] << bits) | ids[b], 4 + min(score, 64) // 4)
        for (a, b), score in pairs.items()
        if score > 0 and a in ids and b in ids
    )
    with output.open("w", encoding="ascii") as file:
        file.write(f"enum {{ T8_WORD_COUNT = {len(words)}, T8_BIGRAM_COUNT = {len(bigrams)}, T8_ID_BITS = {bits} }};\n")
        emit_array(file, "uint8_t t8_word_data", packed)
        emit_array(file, "uint32_t t8_offsets", offsets)
        emit_array(file, "uint64_t t8_bigram_keys", [key for key, _ in bigrams] or [0])
        emit_array(file, "uint8_t t8_bigram_scores", [score for _, score in bigrams] or [0])
        emit_array(file, "uint8_t t8_letter_group", [0] + [KEYS[letter] for letter in ALPHABET])
        emit_array(file, "uint8_t t8_group_letter", [LETTERS[group[0]] for group in GROUPS])
    print(f"T8: {len(words)} words, {len(bigrams)} bigrams")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--words", required=True, type=int)
    args = parser.parse_args()
    if args.words < 1:
        parser.error("--words must be positive")
    export(args.source, args.destination, args.words)
