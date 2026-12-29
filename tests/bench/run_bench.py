#!/usr/bin/env python3
"""Runs AARBENCH.COM on DOSBox-X (cycles=max) and prints its results.

Usage: run_bench.py <dosbox-x-aar or image_loader> <AARBENCH.COM> [--image <image>] [--normal]

--image runs an Amiga image through tests/image/image_loader (see
tests/dosbox/boot_test.py). --normal uses the normal core instead of the
recompiler. AAR_TEST_WRAPPER, if set, is put in front of the command.
Exits 1 only if the benchmark produced no result line.
"""
import os
import shutil
import subprocess
import sys
import tempfile


def main() -> int:
    exe, com, extra = sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3:]
    core = "normal" if "--normal" in extra else "dynamic"
    extra = [a for a in extra if a != "--normal"]
    image = None
    if "--image" in extra:
        i = extra.index("--image")
        image = os.path.abspath(extra[i + 1])
        del extra[i:i + 2]
    with tempfile.TemporaryDirectory() as tmp:
        drive_c = os.path.join(tmp, "c")
        os.mkdir(drive_c)
        shutil.copy(com, os.path.join(drive_c, "AARBENCH.COM"))
        wrapper = os.environ.get("AAR_TEST_WRAPPER", "").split()
        runner, app, mount = [], [], drive_c
        if image:
            runner, app, mount = ["--root", tmp], [image], "c"
        cmd = [*wrapper, exe, "--headless", "--no-gl", *runner, *extra, "--", *app,
               "-defaultconf", "-nopromptfolder", "-set", "cpu cycles=max",
               "-set", f"cpu core={core}", "-c", f"mount c {mount}", "-c", "c:",
               "-c", "aarbench > result.txt", "-c", "exit"]
        run = subprocess.run(cmd, capture_output=True, text=True, timeout=1800)
        names = {n.lower(): n for n in os.listdir(drive_c)}
        text = ""
        if "result.txt" in names:
            with open(os.path.join(drive_c, names["result.txt"]), "rb") as f:
                text = f.read().decode("ascii", "replace").replace("\r", "")
        lines = [l for l in text.splitlines() if l.startswith("AARBENCH ")]
        print(f"core={core}" + (" (Amiga image)" if image else ""))
        if not lines:
            print("FAIL: no result line; exit code", run.returncode)
            return 1
        start = text.rfind("AARBENCH 1.0")
        print(text[start:].strip())
        return 0


if __name__ == "__main__":
    sys.exit(main())
