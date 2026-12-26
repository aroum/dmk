"""Validate a Nizkoteno Russian neural model and embed it in firmware."""

import math
from pathlib import Path
import struct
import sys


def main():
    variant = sys.argv[1]
    source, output = map(Path, sys.argv[2:])
    data = source.read_bytes()
    if variant == "s1":
        width, heads, hidden = 48, 4, 128
        header = struct.pack("<4s8Bf", b"MKS1", 43, width, 6, heads, hidden, 64, 0, 0, 100)
    elif variant == "s2":
        width, heads, hidden = 96, 6, 256
        header = struct.pack("<4s4BHHf", b"MKS2", 43, width, 6, heads, hidden, 64, 100)
    else:
        raise SystemExit(f"Unknown student variant {variant}")
    layer = [width, *([width * width] * 4), width, *([width * hidden] * 3)]
    sizes = [43 * width, *(layer * 6), width]
    if not data.startswith(header) or len(data) != len(header) + sum(size + 4 for size in sizes):
        raise SystemExit(f"Expected the Russian {variant.upper()} shape and payload")
    offset = len(header)
    for count in sizes:
        scale = struct.unpack_from("<f", data, offset)[0]
        if not math.isfinite(scale) or scale <= 0:
            raise SystemExit(f"Invalid scale at {offset}")
        offset += 4 + count
    with output.open("w", encoding="ascii") as file:
        file.write("static const uint8_t nizkoteno_neural_weights[] = {\n")
        for i in range(0, len(data), 16):
            file.write("    " + ", ".join(f"0x{byte:02x}" for byte in data[i:i+16]) + ",\n")
        file.write("};\n")


if __name__ == "__main__":
    main()
