#!/usr/bin/env python3
"""Disassembles the busiest translated blocks outside the image (the
recompiler's generated code) from an insncount file, in address order, with
the number of times each block ran.

Usage: insn_hot.py <insns.txt> <map.txt> [blocks] [objdump program]
"""
import struct
import subprocess
import sys
import tempfile


def main() -> int:
    insns, mapf = sys.argv[1:3]
    top = int(sys.argv[3]) if len(sys.argv) > 3 else 40
    objdump = sys.argv[4] if len(sys.argv) > 4 else "arm-none-eabi-objdump"
    base, size = (int(x, 16) for x in open(mapf).read().split())
    count, blocks, total = {}, [], 0
    for line in open(insns):
        w = line.split()
        if w[0] == "total":
            total = int(w[1])
        elif w[0] == "tb":
            count[int(w[1], 16)] = int(w[2])
        elif w[0] == "code":
            pc = int(w[1], 16)
            if not base <= pc < base + size and pc >> 24 != 0 and pc >> 28 == 5:
                blocks.append((pc, [int(x, 16) for x in w[2:]]))
    blocks = sorted(blocks[:top])
    for pc, words in blocks:
        with tempfile.NamedTemporaryFile(suffix=".bin") as f:
            f.write(struct.pack("<%dI" % len(words), *words))
            f.flush()
            out = subprocess.run([objdump, "-D", "-b", "binary", "-marm", "--adjust-vma=%#x" % pc, f.name],
                                 capture_output=True, text=True).stdout
        n = count.get(pc, 0)
        print(f"---- {pc:#x}: {n // max(len(words), 1)} runs, {n / 1e6:.1f} M instructions, {100.0 * n / max(total, 1):.2f}%")
        for l in out.splitlines()[7:]:
            print("   " + l.split("\t", 1)[-1] if "\t" in l else l)
    return 0


if __name__ == "__main__":
    sys.exit(main())
