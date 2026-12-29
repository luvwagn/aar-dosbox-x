#!/usr/bin/env python3
"""Emulator test: segment register loads while the descriptors change (segload.asm).

Runs SEGLOAD.COM in the Amiga image on the host runner (tests/image/image_loader, under QEMU) on the
normal core and the recompiler, with "segment limits" on and off. All checks must pass, and the limit must be
kept exactly when the setting is on.

Usage: run_segload.py <image_loader> <SEGLOAD.COM> --image <Amiga image>
AAR_TEST_WRAPPER, if set, is put in front of the command (QEMU).
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

RUNS = [(core, limits) for core in ("normal", "dynamic") for limits in ("true", "false")]


def main() -> int:
    loader, com = os.path.abspath(sys.argv[1]), sys.argv[2]
    image = os.path.abspath(sys.argv[sys.argv.index("--image") + 1])
    wrapper = os.environ.get("AAR_TEST_WRAPPER", "").split()
    failed = 0
    with tempfile.TemporaryDirectory() as root:
        procs = []
        for core, limits in RUNS:
            d = os.path.join(root, core + limits)
            os.makedirs(os.path.join(d, "c"))
            shutil.copy(com, os.path.join(d, "c", "SEGLOAD.COM"))
            cmd = wrapper + [loader, "--headless", "--no-gl", "--root", d, "--", image, "-defaultconf", "-nopromptfolder",
                             "-set", "cpu core=" + core, "-set", "cpu cputype=pentium_mmx", "-set", "cpu cycles=fixed 30000",
                             "-set", "cpu segment limits=" + limits, "-c", "mount c c", "-c", "c:",
                             "-c", "segload > out.txt", "-c", "exit"]
            procs.append((core, limits, d, subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)))
        for core, limits, d, p in procs:
            try:
                p.communicate(timeout=600)
            except subprocess.TimeoutExpired:
                p.kill()
            out = ""
            for name in ("OUT.TXT", "out.txt"):
                if os.path.exists(os.path.join(d, "c", name)):
                    out = open(os.path.join(d, "c", name), errors="replace").read().strip()
            good = re.fullmatch(r"[A-Z]+ limits (on|off) SEGLOAD OK", out)
            good = good and good.group(1) == ("on" if limits == "true" else "off")
            print("%-8s limits=%-5s %s %s" % (core, limits, "ok    " if good else "FAILED", out or "(no output)"))
            failed += not good
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
