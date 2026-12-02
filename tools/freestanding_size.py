#!/ usr / bin / env python3

"""Report the text/data/bss size of the C-profile runtime artifacts.

Usage:
  tools/freestanding_size.py --build-dir build/freestanding
  tools/freestanding_size.py --default-build-dir build/Release --c-build-dir build/freestanding
"""

from __future__ import annotations

import argparse
import subprocess
from pathlib import Path


def find_artifact(build_dir: Path, name: str) -> Path | None:
    candidates = [
        build_dir / "lib" / name,
        build_dir / "bin" / name,
    ]
    for candidate in candidates:
        if candidate.exists() or candidate.is_symlink():
            return candidate
    matches = sorted((build_dir / "lib").glob(name + "*")) + sorted((build_dir / "bin").glob(name + "*"))
    return matches[0] if matches else None


def size_row(path: Path) -> tuple[str, int, int, int, int]:
    output = subprocess.check_output(["size", str(path)], text=True).splitlines()
    if len(output) < 2:
        raise RuntimeError(f"unexpected size output for {path}")
    fields = output[-1].split()
    if len(fields) < 6:
        raise RuntimeError(f"unexpected size row for {path}: {output[-1]}")
    text, data, bss, total = (int(value) for value in fields[:4])
    return path.name, text, data, bss, total


def report(build_dir: Path, title: str) -> None:
    names = [
        "libabix-runtime-rcu.so",
        "libabix-runtime-pool.so",
        "abix_freestanding_smoke",
    ]
    rows = []
    for name in names:
        artifact = find_artifact(build_dir, name)
        if artifact is not None:
            rows.append(size_row(artifact))
    print(f"\n### {title}\n")
    print("| Artifact | text | data | bss | total |")
    print("| --- | ---: | ---: | ---: | ---: |")
    for name, text, data, bss, total in rows:
        print(f"| `{name}` | {text} | {data} | {bss} | {total} |")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", type=Path)
    parser.add_argument("--default-build-dir", type=Path)
    parser.add_argument("--c-build-dir", type=Path)
    args = parser.parse_args()

    if args.build_dir is not None:
        report(args.build_dir, f"ABIX C profile — {args.build_dir}")
        return 0

    if args.default_build_dir is None or args.c_build_dir is None:
        parser.error("use --build-dir or both --default-build-dir and --c-build-dir")

    report(args.default_build_dir, f"Default profile — {args.default_build_dir}")
    report(args.c_build_dir, f"C profile — {args.c_build_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
