#!/usr/bin/env python3
"""Runs PFTEST.COM (tests/paging/pftest.asm) on DOSBox-X with the normal core
and with the recompiler (kept on while paging is enabled), each with segment
limits on and off (what the Windows 98 settings use), and compares what
it prints: a checksum and the number of page faults, in total and after each
of its parts.

Usage: run_pftest.py <dosbox-x-aar or image_loader> <PFTEST.COM> [--image <image>]

Any other .COM that prints its result works the same way (STRTEST.COM,
tests/cpu/strtest.asm, is run through this too).

AAR_TEST_WRAPPER, if set, is put in front of the command. Exits 1 when a run
prints nothing, does not end, or the two differ.
"""
import os
import shutil
import subprocess
import sys
import tempfile

RUNS = [
    ("normal core", ["-set", "cpu core=normal"]),
    ("recompiler", ["-set", "cpu core=dynamic", "-set", "cpu use dynamic core with paging on=true"]),
    ("normal core, segment limits=false", ["-set", "cpu core=normal", "-set", "cpu segment limits=false"]),
    ("recompiler, segment limits=false", ["-set", "cpu core=dynamic", "-set", "cpu use dynamic core with paging on=true",
                                          "-set", "cpu segment limits=false"]),
]


def run(exe, com, image, settings):
    with tempfile.TemporaryDirectory() as tmp:
        drive_c = os.path.join(tmp, "c")
        os.mkdir(drive_c)
        program = os.path.basename(com).upper()
        shutil.copy(com, os.path.join(drive_c, program))
        wrapper = os.environ.get("AAR_TEST_WRAPPER", "").split()
        runner, app, mount = [], [], drive_c
        if image:
            runner, app, mount = ["--root", tmp], [image], "c"
        cmd = [*wrapper, exe, "--headless", "--no-gl", *runner, "--", *app,
               "-defaultconf", "-nopromptfolder", "-set", "cpu cycles=fixed 12000", "-set", "cpu turbo=true",
               "-set", "sdl showmenu=false", *settings,
               "-c", f"mount c {mount}", "-c", "c:", "-c", f"{program[:-4]} > result.txt", "-c", "exit"]
        try:
            subprocess.run(cmd, capture_output=True, text=True, timeout=300, cwd=tmp)
        except subprocess.TimeoutExpired:
            print("did not end")
            return []
        names = {n.lower(): n for n in os.listdir(drive_c)}
        if "result.txt" not in names:
            return []
        with open(os.path.join(drive_c, names["result.txt"]), "rb") as f:
            return [l for l in f.read().decode("ascii", "replace").replace("\r", "").split("\n") if l.strip()]


def main() -> int:
    exe, com, extra = sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3:]
    image = os.path.abspath(extra[extra.index("--image") + 1]) if "--image" in extra else None
    results = []
    for name, settings in RUNS:
        lines = run(exe, com, image, settings)
        print(f"{name}: {lines[0] if lines else 'no output'}")
        if not lines or "bad0bad0" in lines[0].lower():
            print("FAIL")
            return 1
        results.append(lines)
    failed = False
    for (name, _), lines in zip(RUNS[1:], results[1:]):
        if lines != results[0]:
            failed = True
            print(f"FAIL: {name} differs from {RUNS[0][0]}")
            for a, b in zip(results[0], lines):
                if a != b:
                    print(f"  {RUNS[0][0]}: {a}   {name}: {b}")
    if failed:
        return 1
    print("the runs agree")
    return 0


if __name__ == "__main__":
    sys.exit(main())
