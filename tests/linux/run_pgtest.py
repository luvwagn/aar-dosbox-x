#!/usr/bin/env python3
"""Boots the PGTEST floppy (tests/linux/build.sh) on DOSBox-X with the normal
core and with the recompiler kept on under paging, and compares the checksums
its init prints on the serial console.

Usage: run_pgtest.py <dosbox-x-aar or image_loader> <floppy.img> <seconds per run> [--image <image>] [--busybox]
                     [--make-reference <file> | --reference <file>]

--busybox is for the BBTEST floppy (build.sh with BUSYBOX=...): the lines
between "BBTEST start" and "BBTEST end" are compared, and the processor is a
Pentium Pro (the C library of that userland uses CMOV).

--make-reference runs only the normal core and keeps its lines in a file;
--reference runs only the recompiler and compares with such a file (the
normal core takes several times as long).

The machine switches itself off when init is done; a run that takes longer
than the stated time is stopped. AAR_TEST_WRAPPER, if set, is put in front of the
command. Exits 1 when a run did not reach "PGTEST end" or the two differ.
"""
import os
import shutil
import signal
import subprocess
import sys
import tempfile

RUNS = [
    ("normal core", ["-set", "cpu core=normal"]),
    ("recompiler", ["-set", "cpu core=dynamic", "-set", "cpu use dynamic core with paging on=true"]),
]


def run(exe, floppy, image, seconds, settings, busybox):
    with tempfile.TemporaryDirectory() as tmp:
        shutil.copy(floppy, os.path.join(tmp, "floppy.img"))
        wrapper = os.environ.get("AAR_TEST_WRAPPER", "").split()
        runner, app = (["--root", tmp], [image]) if image else ([], [])
        where = "" if image else tmp + os.sep
        cmd = [*wrapper, exe, "--headless", "--no-gl", *runner, "--", *app,
               "-defaultconf", "-nopromptfolder", "-set", "dosbox memsize=32",
               "-set", "cpu cycles=fixed 20000", "-set", "cpu turbo=true", "-set", "sdl showmenu=false",
               "-set", "dos floppy drive data rate limit=0",
               "-set", "fdc, primary instant mode=true",   # main-ai: no seek and rotation times
               *(["-set", "cpu cputype=ppro_slow"] if busybox else []),
               "-set", f"serial serial1=file file:{where}serial.txt", *settings,
               "-c", f"imgmount a {where}floppy.img -t floppy", "-c", "boot a:"]
        proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=tmp)
        try:
            proc.wait(timeout=seconds)
        except subprocess.TimeoutExpired:
            proc.send_signal(signal.SIGTERM)    # a stop request: files are closed
            try:
                proc.wait(timeout=30)
            except subprocess.TimeoutExpired:
                proc.kill()
        path = os.path.join(tmp, "serial.txt")
        if not os.path.exists(path):
            return []
        text = open(path, "rb").read().decode("ascii", "replace").replace("\r", "")
    if busybox:
        start, end = text.find("BBTEST start"), text.find("BBTEST end")
        return [l for l in text[start:end + 10].split("\n") if l.strip()] if start >= 0 else []
    start = text.find("PGTEST start")
    return [l for l in text[start:].split("\n") if l[:6] in ("PGTEST", "demand", "cow   ", "string", "stack ", "protec", "fpu   ", "exec  ")] if start >= 0 else []


def main() -> int:
    exe, floppy, seconds, extra = sys.argv[1], os.path.abspath(sys.argv[2]), int(sys.argv[3]), sys.argv[4:]
    image = os.path.abspath(extra[extra.index("--image") + 1]) if "--image" in extra else None
    busybox = "--busybox" in extra
    make_ref = extra[extra.index("--make-reference") + 1] if "--make-reference" in extra else None
    ref = extra[extra.index("--reference") + 1] if "--reference" in extra else None
    results = []
    names = []
    for name, settings in RUNS:
        if (make_ref and name != RUNS[0][0]) or (ref and name == RUNS[0][0]):
            continue
        lines = run(exe, floppy, image, seconds, settings, busybox)
        print(f"{name}: {len(lines)} lines, {lines[-2] if len(lines) > 1 else 'nothing'}")
        if not lines or lines[-1] != ("BBTEST end" if busybox else "PGTEST end"):
            print("FAIL: did not reach the end")
            return 1
        results.append(lines)
        names.append(name)
    if make_ref:
        with open(make_ref, "w") as f:
            f.write("\n".join(results[0]) + "\n")
        print("reference written")
        return 0
    if ref:
        with open(ref) as f:
            results.insert(0, f.read().split("\n")[:-1])
        names.insert(0, "reference")
    if results[0] != results[1]:
        for a, b in zip(*results):
            if a != b:
                print(f"FAIL: {names[0]}: {a}   {names[1]}: {b}")
        return 1
    print("the runs agree")
    return 0


if __name__ == "__main__":
    sys.exit(main())
