"""Extend Kazuar with attested word forms verified by OpenCorpora via pymorphy3."""

import argparse
from collections import Counter
import gzip
import hashlib
from pathlib import Path
import re
import shutil
import zipfile

from export_model import WORD, normalize, read_dictionary

RUSSIAN_WORD = re.compile(r"(?<![а-я])[а-я]{2,24}(?![а-я])")


def subtitle_counts(archive_path):
    counts = Counter()
    with zipfile.ZipFile(archive_path) as archive:
        source_name = next(name for name in archive.namelist() if name.endswith(".txt"))
        with archive.open(source_name) as lines:
            for raw in lines:
                line = " ".join(normalize(raw.decode("utf-8", errors="ignore")).split())
                digest = hashlib.blake2s(line.encode(), digest_size=2).digest()
                if int.from_bytes(digest, "little") % 50:
                    counts.update(RUSSIAN_WORD.findall(line))
    return counts


def frequency_counts(path):
    counts = Counter()
    with path.open(encoding="utf-8") as lines:
        for line in lines:
            fields = line.rsplit(maxsplit=1)
            if len(fields) == 2 and fields[1].isdigit():
                word = normalize(fields[0])
                count = int(fields[1])
                if count >= 2 and WORD.fullmatch(word):
                    counts[word] += count
    return counts


def extend(kazuar, subtitles, frequency_words, destination, words):
    import pymorphy3

    scores, _, existing = read_dictionary(kazuar)
    if words <= len(scores):
        raise ValueError(f"{words:,} words already fit within Kazuar's {len(scores):,} candidates")

    local = subtitle_counts(subtitles)
    external = frequency_counts(frequency_words)
    # The FrequencyWords corpus has roughly five times the count for the
    # highest-frequency Russian tokens. Keep the two signals in the same range.
    count = {word: max(local.get(word, 0), (external.get(word, 0) + 4) // 5)
             for word in local.keys() | external.keys() if word not in existing}
    ranked = sorted(count, key=lambda word: (-count[word], word))
    morphology = pymorphy3.MorphAnalyzer()

    needed = words - len(scores)
    selected = []
    for word in ranked:
        if local.get(word, 0) < 2 and external.get(word, 0) < 2:
            continue
        if morphology.word_is_known(word):
            # Preserve Kazuar's original scores. Uncommon additions remain
            # conservative candidates for automatic correction.
            score = min(72, 30 + 4 * (count[word].bit_length() - 1))
            selected.append((word, score))
            if len(selected) == needed:
                break
    if len(selected) != needed:
        raise ValueError(f"Only {len(scores) + len(selected):,} verified forms are available")

    with gzip.open(kazuar, "rt", encoding="utf-8") as source, gzip.open(destination, "wt", encoding="utf-8") as output:
        shutil.copyfileobj(source, output)
        output.write("\n")
        for word, score in selected:
            output.write(f"word={word},f={score}\n")
    print(f"{words:,} candidates: {len(scores):,} Kazuar, {len(selected):,} corpus-attested OpenCorpora")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kazuar", type=Path)
    parser.add_argument("subtitles", type=Path)
    parser.add_argument("frequency_words", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--words", type=int, default=400000)
    args = parser.parse_args()
    extend(args.kazuar, args.subtitles, args.frequency_words, args.output, args.words)


if __name__ == "__main__":
    main()
