#!/usr/bin/env python3
"""Runs FLAGT1.COM to FLAGT8.COM (tests/cpu/gen_flagtest.py) on DOSBox-X with the normal
core and with the recompiler, and with the recompiler's optimisations turned
off, and compares the checksums it prints.

Usage: run_flagtest.py <dosbox-x-aar or image_loader> <directory with FLAGT*.COM> [--image <image>]

--image runs an Amiga image through tests/image/image_loader.
AAR_TEST_WRAPPER, if set, is put in front of the command. Exits 1 when a
run prints nothing or two runs differ.
"""
import os
import shutil
import subprocess
import sys
import tempfile

RUNS = [
    ("normal core", ["-set", "cpu core=normal"]),
    ("recompiler", ["-set", "cpu core=dynamic"]),
    ("recompiler, plain", ["-set", "cpu core=dynamic", "-set", "cpu dynrec inline flags=false",
                           "-set", "cpu dynrec known flags branch=false"]),
]


def run(exe, com, image, extra, settings):
    with tempfile.TemporaryDirectory() as tmp:
        drive_c = os.path.join(tmp, "c")
        os.mkdir(drive_c)
        parts = sorted(n for n in os.listdir(com) if n.upper().startswith("FLAGT") and n.upper().endswith(".COM"))
        for n in parts:
            shutil.copy(os.path.join(com, n), os.path.join(drive_c, n.upper()))
        wrapper = os.environ.get("AAR_TEST_WRAPPER", "").split()
        runner, app, mount = [], [], drive_c
        if image:
            runner, app, mount = ["--root", tmp], [image], "c"
        cmd = [*wrapper, exe, "--headless", "--no-gl", *runner, *extra, "--", *app,
               "-defaultconf", "-nopromptfolder", "-set", "cpu cycles=max", "-set", "cpu turbo=true",
               *settings, "-c", f"mount c {mount}", "-c", "c:",
               *[x for n in parts for x in ("-c", f"{n[:-4]} >> result.txt")], "-c", "exit"]
        subprocess.run(cmd, capture_output=True, text=True, timeout=1800)
        names = {n.lower(): n for n in os.listdir(drive_c)}
        if "result.txt" not in names:
            return []
        with open(os.path.join(drive_c, names["result.txt"]), "rb") as f:
            return f.read().decode("ascii", "replace").replace("\r", "").split("\n")


def main() -> int:
    exe, com, extra = sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3:]
    image = None
    if "--image" in extra:
        i = extra.index("--image")
        image = os.path.abspath(extra[i + 1])
        del extra[i:i + 2]
    results = []
    for name, settings in RUNS:
        lines = [l for l in run(exe, com, image, extra, settings) if l.strip()]
        print(f"{name}: {len(lines)} checksums")
        if not lines:
            print("FAIL: no output")
            return 1
        results.append((name, lines))
    bad = 0
    ref_name, ref = results[0]
    for name, lines in results[1:]:
        if len(lines) != len(ref):
            print(f"FAIL: {name} printed {len(lines)} lines, {ref_name} {len(ref)}")
            bad += 1
        for a, b in zip(ref, lines):
            if a != b:
                print(f"FAIL: {ref_name}: {a}   {name}: {b}")
                bad += 1
    if bad:
        return 1
    print("all runs agree")
    return 0


if __name__ == "__main__":
    sys.exit(main())
