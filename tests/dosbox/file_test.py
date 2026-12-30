#!/usr/bin/env python3
"""Emulator test: files on a mounted folder keep their bytes (Amiga images).

DOS copies, joins, appends to and overwrites files on a mounted folder, through DOSBox-X's
LocalFile and the file cache of Amiga images (platform/posix/filecache.c); then the host files
are compared. Sizes are around the cache's 4, 32 and 64 KB steps.

Usage: file_test.py <image_loader> <Amiga image>
AAR_TEST_WRAPPER, if set, is put in front of the command (QEMU).
"""
import os
import random
import subprocess
import sys
import tempfile


def main() -> int:
    loader, image = sys.argv[1], os.path.abspath(sys.argv[2])
    rnd = random.Random(1)
    sizes = [0, 1, 511, 4095, 4096, 4097, 32768, 65535, 65537, 400001]
    with tempfile.TemporaryDirectory() as root:
        c = os.path.join(root, "c")
        os.mkdir(c)
        data = {}
        for i, n in enumerate(sizes):
            data[f"S{i}.BIN"] = rnd.randbytes(n)
        for name, d in data.items():
            with open(os.path.join(c, name), "wb") as f:
                f.write(d)
        steps, want = ["@echo off"], {}
        for i in range(1, len(sizes)):     # COPY of an empty file makes none
            steps.append(f"copy /b s{i}.bin d{i}.bin")
            want[f"D{i}.BIN"] = data[f"S{i}.BIN"]
        steps += ["copy /b s3.bin+s9.bin+s1.bin join.bin",
                  "copy /b s9.bin over.bin", "copy /b s5.bin over.bin",
                  "copy /b over.bin again.bin", "del d2.bin", "ren d4.bin moved.bin"]
        want["JOIN.BIN"] = data["S3.BIN"] + data["S9.BIN"] + data["S1.BIN"]
        want["OVER.BIN"] = want["AGAIN.BIN"] = data["S5.BIN"]
        want["MOVED.BIN"] = want.pop("D4.BIN")
        del want["D2.BIN"]
        steps += [f"echo line {i}>>log.txt" for i in range(40)]
        want["LOG.TXT"] = "".join(f"line {i}\r\n" for i in range(40)).encode()
        steps += ["type log.txt>log2.txt"]
        want["LOG2.TXT"] = want["LOG.TXT"]
        with open(os.path.join(c, "STEPS.BAT"), "w", newline="") as f:
            f.write("\r\n".join(steps) + "\r\n")
        wrapper = os.environ.get("AAR_TEST_WRAPPER", "").split()
        cmd = [*wrapper, loader, "--headless", "--no-gl", "--root", root, "--", image,
               "-defaultconf", "-nopromptfolder", "-c", "mount c c", "-c", "c:",
               "-c", "call steps.bat", "-c", "exit"]
        run = subprocess.run(cmd, capture_output=True, text=True, timeout=600, cwd=root)
        failures = [] if run.returncode == 0 else [f"exit code {run.returncode}"]
        have = {n.upper(): os.path.join(c, n) for n in os.listdir(c)}
        for name, d in {**data, **want}.items():
            got = open(have[name], "rb").read() if name in have else None
            if got != d:
                failures.append(f"{name}: {'missing' if got is None else f'{len(got)} bytes'}, "
                                f"expected {len(d)} bytes" + (", other contents" if got and len(got) == len(d) else ""))
        if "D2.BIN" in have or "D4.BIN" in have:
            failures.append("DEL or REN left the old name")
        if failures:
            print((run.stdout + run.stderr)[-1500:])
        for x in failures:
            print("FAIL:", x)
        print("file test:", "FAILED" if failures else "ok")
        return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
