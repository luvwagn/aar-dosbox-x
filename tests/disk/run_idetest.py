#!/usr/bin/env python3
"""Runs IDETEST.COM (tests/disk/idetest.asm) on DOSBox-X with a raw hard disk in
an AAR block store, with the normal core and with the recompiler, and checks
every sector of the image afterwards: what the program was told is written
must be there, also after a reset, an error or another command in the middle
of a write, and nothing else may have changed.

Usage: run_idetest.py <image_loader> <IDETEST.COM> --image <dosbox-x-aar>

AAR_TEST_WRAPPER, if set, is put in front of the command.
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile

SECTORS = 20160         # 20 cylinders, 16 heads, 63 sectors
# first sector on the disk, how many, number of the first (the pattern depends on it)
WRITTEN = [(1000, 48, 0), (2000, 10, 100), (20157, 3, 200), (3000, 5, 300)]
FILL = b"\xa5" * 512


def sector(n):
    return struct.pack("<256H", *((n * 31 + w * 7) & 0xFFFF for w in range(256)))


def expected():
    return {start + i: sector(n + i) for start, count, n in WRITTEN for i in range(count)}


def run(loader, com, image, core):
    with tempfile.TemporaryDirectory() as root:
        os.mkdir(os.path.join(root, "blocks"))
        os.mkdir(os.path.join(root, "d"))
        shutil.copy(com, os.path.join(root, "d", "IDETEST.COM"))
        disk = os.path.join(root, "blocks", "DISK.IMG")
        with open(disk, "wb") as f:
            f.write(FILL * SECTORS)
        cmd = [*os.environ.get("AAR_TEST_WRAPPER", "").split(), loader, "--headless", "--no-gl",
               "--root", root, "--block-dir", os.path.join(root, "blocks"), "--", image,
               "-defaultconf", "-nopromptfolder", "-set", f"cpu core={core}", "-set", "cpu cycles=fixed 12000",
               "-set", "cpu turbo=true", "-set", "sdl showmenu=false",
               "-set", "ide, primary hard disk instant mode=true",
               "-c", "mount d d", "-c", "imgmount 2 BLOCK:DISK.IMG -t hdd -fs none -size 512,63,16,20 -ide 1m",
               "-c", "d:", "-c", "idetest > result.txt", "-c", "exit"]
        try:
            p = subprocess.run(cmd, capture_output=True, text=True, timeout=300, cwd=root)
        except subprocess.TimeoutExpired:
            return "did not end"
        names = {n.lower(): n for n in os.listdir(os.path.join(root, "d"))}
        text = ""
        if "result.txt" in names:
            with open(os.path.join(root, "d", names["result.txt"]), "rb") as f:
                text = f.read().decode("ascii", "replace").strip()
        if text != "IDETEST OK":
            return text or "no output: " + p.stdout[-300:] + p.stderr[-300:]
        want = expected()
        with open(disk, "rb") as f:
            data = f.read()
        bad = [s for s in range(SECTORS) if data[s * 512:s * 512 + 512] != want.get(s, FILL)]
        return f"wrong sectors in the image: {bad[:20]}" if bad else ""


def main() -> int:
    loader, com, extra = sys.argv[1], sys.argv[2], sys.argv[3:]
    image = os.path.abspath(extra[extra.index("--image") + 1])
    failed = False
    for core in ("normal", "dynamic"):
        error = run(loader, com, image, core)
        print(f"core={core}: {error or 'passed'}")
        failed |= bool(error)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
