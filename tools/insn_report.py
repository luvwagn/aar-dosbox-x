#!/usr/bin/env python3
"""Lists where an image executed its instructions, from the insncount QEMU
plugin's block counts (tools/qemu-plugin), the image map written by
tests/image/image_loader (AAR_IMAGE_MAP) and the image's .elf.

Usage: insn_report.py <insns.txt> <map.txt> <image.elf> [count] [nm program]

Instructions in the image are listed by function; everything else by 1 MB
region (the recompiler's code cache is one of them, the loader and the C
library others).
"""
import bisect
import subprocess
import sys


def main() -> int:
    insns, mapf, elf = sys.argv[1:4]
    top = int(sys.argv[4]) if len(sys.argv) > 4 else 40
    nm = sys.argv[5] if len(sys.argv) > 5 else "arm-none-eabi-nm"
    base, size = (int(x, 16) for x in open(mapf).read().split())
    syms = []
    out = subprocess.run([nm, "-C", "--defined-only", "-n", elf], capture_output=True, text=True).stdout
    for line in out.splitlines():
        parts = line.split(None, 2)
        if len(parts) == 3 and parts[1] in "tTwW":
            syms.append((int(parts[0], 16), parts[2]))
    addrs = [a for a, _ in syms]
    total, image, by_fn, regions = 0, 0, {}, {}
    for line in open(insns):
        w = line.split()
        if w[0] == "total":
            total = int(w[1])
        elif w[0] == "tb":
            pc, n = int(w[1], 16), int(w[2])
            if base <= pc < base + size:
                i = bisect.bisect_right(addrs, pc - base) - 1
                name = syms[i][1] if i >= 0 else "?"
                by_fn[name] = by_fn.get(name, 0) + n
                image += n
            else:
                regions[pc >> 20] = regions.get(pc >> 20, 0) + n
    pct = lambda n: 100.0 * n / max(total, 1)
    print(f"instructions {total / 1e6:.1f} million: image {pct(image):.1f}%, outside {pct(total - image):.1f}%")
    for r, n in sorted(regions.items(), key=lambda x: -x[1])[:6]:
        print(f"  outside {r << 20:#12x} {n / 1e6:10.1f} M {pct(n):5.1f}%")
    for name, n in sorted(by_fn.items(), key=lambda x: -x[1])[:top]:
        print(f"{n / 1e6:10.1f} M {pct(n):5.1f}%  {name[:100]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
