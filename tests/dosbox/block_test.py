#!/usr/bin/env python3
"""Emulator test: a DOS disk image in an AAR block store.

Makes a 1.44 MB FAT floppy image with mtools holding IN.TXT, offers it to the
Amiga image as block store TEST.IMG (the runner's --block-dir), and in
DOSBox-X: IMGMOUNT C BLOCK:TEST.IMG, copies IN.TXT out to a folder drive and
OUT.TXT in to C:. Then checks both copies: the read went through
aar_block_read, the write through aar_block_write, and the image is still a
FAT volume mtools can read (platform/posix/blockfs.c).

Usage: block_test.py <image_loader> <Amiga image>
AAR_TEST_WRAPPER, if set, is put in front of the command (QEMU).
Prints SKIP and exits 0 when mtools (mformat, mcopy, mtype) is missing.
"""
import os
import shutil
import subprocess
import sys
import tempfile

IN_TEXT = "READ FROM AN AAR BLOCK STORE\r\n"
OUT_TEXT = "WRITTEN TO AN AAR BLOCK STORE\r\n"


def mtools(*args, **kw):
    env = dict(os.environ, MTOOLS_SKIP_CHECK="1")
    return subprocess.run(list(args), check=True, capture_output=True, env=env, **kw)


def main() -> int:
    loader, image = sys.argv[1], os.path.abspath(sys.argv[2])
    if not all(shutil.which(t) for t in ("mformat", "mcopy", "mtype")):
        print("SKIP: mtools not installed")
        return 0
    with tempfile.TemporaryDirectory() as root:
        blocks = os.path.join(root, "blocks")
        os.mkdir(blocks)
        os.mkdir(os.path.join(root, "d"))
        disk = os.path.join(blocks, "TEST.IMG")
        with open(disk, "wb") as f:
            f.truncate(1474560)
        mtools("mformat", "-i", disk, "-f", "1440", "::")
        src = os.path.join(root, "in.txt")
        with open(src, "w", newline="") as f:
            f.write(IN_TEXT)
        mtools("mcopy", "-i", disk, src, "::IN.TXT")
        with open(os.path.join(root, "d", "OUT.TXT"), "w", newline="") as f:
            f.write(OUT_TEXT)

        wrapper = os.environ.get("AAR_TEST_WRAPPER", "").split()
        cmd = [*wrapper, loader, "--headless", "--no-gl", "--root", root,
               "--block-dir", blocks, "--", image,
               "-defaultconf", "-nopromptfolder",
               "-c", "mount d d", "-c", "imgmount c BLOCK:TEST.IMG -t floppy",
               "-c", "copy c:\\in.txt d:\\copy.txt", "-c", "copy d:\\out.txt c:\\out.txt",
               "-c", "exit"]
        run = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
        status = [l for l in (run.stderr + run.stdout).splitlines() if l.startswith("aar-host:")]
        print(status[-1] if status else "(no runner status line)")
        failures = []
        if run.returncode != 0:
            failures.append(f"exit code {run.returncode}")
        names = {n.lower(): n for n in os.listdir(os.path.join(root, "d"))}
        if "copy.txt" not in names:
            failures.append("IN.TXT was not copied out of the block store")
        else:
            with open(os.path.join(root, "d", names["copy.txt"]), newline="") as f:
                got = f.read()
            if got != IN_TEXT:
                failures.append(f"read back {got!r}, not {IN_TEXT!r}")
        try:
            got = mtools("mtype", "-i", disk, "::OUT.TXT", text=True).stdout
            if got.replace("\r", "") != OUT_TEXT.replace("\r", ""):
                failures.append(f"OUT.TXT in the image holds {got!r}")
        except subprocess.CalledProcessError as e:
            failures.append(f"mtools cannot read OUT.TXT from the image: {e.stderr!r}")
        for f in failures:
            print("FAIL:", f)
        print("block_test:", "FAILED" if failures else "passed")
        return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
