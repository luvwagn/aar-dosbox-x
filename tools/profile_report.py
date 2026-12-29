#!/usr/bin/env python3
"""Lists where an image spent its time, from tests/image/image_loader's
AAR_IMAGE_PROFILE file and the image's .elf (for the symbols).

Usage: profile_report.py <profile file> <image.elf> [nm program] [count]
"""
import bisect
import subprocess
import sys


def main() -> int:
    prof, elf = sys.argv[1], sys.argv[2]
    nm = sys.argv[3] if len(sys.argv) > 3 else "arm-none-eabi-nm"
    top = int(sys.argv[4]) if len(sys.argv) > 4 else 40
    syms = []
    out = subprocess.run([nm, "-C", "--defined-only", "-n", elf], capture_output=True, text=True).stdout
    for line in out.splitlines():
        parts = line.split(None, 2)
        if len(parts) == 3 and parts[1] in "tTwW":
            syms.append((int(parts[0], 16), parts[2]))
    addrs = [a for a, _ in syms]
    total, image, outside, by_fn = 0, 0, [], {}
    for line in open(prof):
        w = line.split()
        if w[0] == "total":
            total = int(w[1])
        elif w[0] == "outside":
            outside.append((w[1], int(w[2])))
        elif w[0] == "image":
            off, n = int(w[1], 16), int(w[2])
            i = bisect.bisect_right(addrs, off + 15) - 1
            name = syms[i][1] if i >= 0 else "?"
            by_fn[name] = by_fn.get(name, 0) + n
            image += n
    print(f"samples {total}: image {image} ({100.0 * image / max(total, 1):.1f}%), "
          f"outside {total - image} ({100.0 * (total - image) / max(total, 1):.1f}%)")
    for page, n in sorted(outside, key=lambda x: -x[1])[:8]:
        print(f"  outside {page:>12} {n:8d} {100.0 * n / max(total, 1):5.1f}%")
    for name, n in sorted(by_fn.items(), key=lambda x: -x[1])[:top]:
        print(f"{n:8d} {100.0 * n / max(total, 1):5.1f}%  {name[:100]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
