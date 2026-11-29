#!/usr/bin/env python3
"""Calculate Source Lines of Code (SLOC) for DMK and print comparison tables."""

from pathlib import Path
import re
import sys

EXTENSIONS = {".c", ".h", ".cpp", ".rs"}
EXCLUDED_PARTS = {
    "Drivers",
    "Middlewares",
    "dep",
    "sdk",
    "pico-sdk",
    "freertos_port",
    "lib",
    "build",
    "third_party",
    "vendor",
    ".git",
}

BLOCK_COMMENT_RE = re.compile(r"/\*.*?\*/", re.DOTALL)

COMPETITORS = [
    ("[KMK](https://github.com/KMKfw/kmk_firmware) (kmk)", "Python", 7626, "✓"),
    ("[JMK](https://github.com/JanLunge/jmk) (crates + firmware)", "Rust", 10840, "✗"),
    ("[ZMK](https://github.com/zmkfirmware/zmk) (app)", "C", 24500, "✓"),
    ("[TMK](https://github.com/tmk/tmk_keyboard) (tmk\\_core)", "C", 33000, "✗"),
    ("[RMK](https://github.com/HaoboGu/rmk)", "Rust", 54000, "✗"),
    ("[QMK / Vial-QMK](https://github.com/vial-kb/vial-qmk)", "C", 76000, "✓"),
]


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


def fmt_k(n: int) -> str:
    return f"~{n / 1000:.1f}K" if n < 30000 else f"~{round(n / 1000)}K"


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    core_files, core_sloc = scan_dir(repo_root / "dmk_core")
    plat_files, plat_sloc = scan_dir(repo_root / "platforms")
    total_sloc = core_sloc + plat_sloc

    print(f"dmk_core : {core_sloc:6d} SLOC ({core_files} files)")
    print(f"platforms: {plat_sloc:6d} SLOC ({plat_files} files)")
    print(f"Total    : {total_sloc:6d} SLOC ({core_files + plat_files} files)\n")

    print("=== Markdown (EN) ===")
    print("| Project | Language | SLOC | Relative to DMK | Modularity |")
    print("| :------ | :------- | :--- | :-------------- | :--------- |")
    print(f"| **DMK** ({fmt_k(core_sloc)} core + {fmt_k(plat_sloc)} platforms) | C | {fmt_k(total_sloc)} | 1× (100%) | ✓ |")
    for name, lang, sloc, mod in COMPETITORS:
        ratio = sloc / total_sloc
        pct = round(ratio * 100)
        print(f"| {name} | {lang} | {fmt_k(sloc)} | {ratio:.1f}× ({pct}%) | {mod} |")

    print("\n=== Markdown (RU) ===")
    print("| Проект | Язык | SLOC | Относительно DMK | Модульность |")
    print("| :----- | :--- | :--- | :--------------- | :---------- |")
    print(f"| **DMK** ({fmt_k(core_sloc)} ядро + {fmt_k(plat_sloc)} платформы) | C | {fmt_k(total_sloc)} | 1× (100%) | ✓ |")
    for name, lang, sloc, mod in COMPETITORS:
        ratio = sloc / total_sloc
        pct = round(ratio * 100)
        print(f"| {name} | {lang} | {fmt_k(sloc)} | {ratio:.1f}× ({pct}%) | {mod} |")

    return 0


if __name__ == "__main__":
    sys.exit(main())
