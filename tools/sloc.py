#!/usr/bin/env python3
"""Calculate Source Lines of Code (SLOC) for DMK core and platforms."""

from pathlib import Path
import re
import sys

EXTENSIONS = {".c", ".h", ".cpp", ".rs"}
EXCLUDED_PARTS = {
    "sdk",
    "pico-sdk",
    "lib",
    "build",
    "third_party",
    "vendor",
    ".git",
}

BLOCK_COMMENT_RE = re.compile(r"/\*.*?\*/", re.DOTALL)


def count_sloc(path: Path) -> int:
    """Count non-empty, non-comment source lines in a C/C++/Rust file."""
    text = path.read_text(encoding="utf-8", errors="ignore")
    text = BLOCK_COMMENT_RE.sub("", text)
    sloc = 0
    for line in text.splitlines():
        stripped = line.strip()
        if not stripped or stripped.startswith("//"):
            continue
        sloc += 1
    return sloc


def scan_dir(root: Path) -> tuple[int, int]:
    """Return (files_count, total_sloc) under root, skipping excluded dirs."""
    files = 0
    total = 0
    if not root.exists():
        return 0, 0
    for path in root.rglob("*"):
        if not path.is_file() or path.suffix not in EXTENSIONS:
            continue
        if any(part in EXCLUDED_PARTS or part.startswith("build") for part in path.parts):
            continue
        files += 1
        total += count_sloc(path)
    return files, total


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    core_files, core_sloc = scan_dir(repo_root / "dmk_core")
    plat_files, plat_sloc = scan_dir(repo_root / "platforms")
    total_files = core_files + plat_files
    total_sloc = core_sloc + plat_sloc

    print(f"dmk_core : {core_sloc:6d} SLOC ({core_files} files)")
    print(f"platforms: {plat_sloc:6d} SLOC ({plat_files} files)")
    print("-" * 36)
    print(f"Total    : {total_sloc:6d} SLOC ({total_files} files)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
