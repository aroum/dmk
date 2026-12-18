"""Pack the pinned makes-sense dictionary for the Studio firmware."""
import argparse
import itertools
from pathlib import Path
import struct


def pack_words(text):
    words = sorted({word for word in text.splitlines()
                    if 2 <= len(word) <= 20 and word.isascii() and word.isalpha() and word.islower()})
    entries = bytearray()
    offsets = []
    for first in "abcdefghijklmnopqrstuvwxyz":
        offsets.append(len(entries))
        previous = first
        for word in (word for word in words if word[0] == first):
            shared = min(15, sum(1 for _ in itertools.takewhile(
                lambda pair: pair[0] == pair[1], zip(previous, word))))
            suffix = word[shared:].encode("ascii")
            entries.append((shared << 4) | min(15, len(suffix)))
            if len(suffix) >= 15:
                entries.append(len(suffix) - 15)
            entries.extend(suffix)
            previous = word
    offsets.append(len(entries))
    return struct.pack("<27H", *offsets) + entries


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("words", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.write_bytes(pack_words(args.words.read_text(encoding="utf-8")))
