#!/usr/bin/env python3
"""Runs SKIPTEST.COM (tests/video/skiptest.asm) with "skip unchanged lines=check":
random drawing on the S3 card through every way to video memory. DOSBox-X then
compares every line that it would skip and logs SKIPLINES for one that changed.
Also: the last picture is the same with the option on and off, and the
320x400 to 640x480 case, whose picture froze with "skip render if nothing
changed=true", shows its last write.

Usage: run_skiptest.py <dosbox-x-aar or image_loader> <SKIPTEST.COM> [--image <image>]

AAR_TEST_WRAPPER, if set, is put in front of the command. The runs go side by
side, about a minute in all with 4 cores.
"""
import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ARGS = ["p 1", "p 2", "u 3", "p h 4", "p t 5"]


def run(exe, com, image, args, *settings):
    """(log, last picture) of a run"""
    with tempfile.TemporaryDirectory() as tmp:
        os.mkdir(os.path.join(tmp, "c"))
        shutil.copy(com, os.path.join(tmp, "c", "SKIPTEST.COM"))
        open(os.path.join(tmp, "aarsdl-dump"), "w").close()
        runner, app, mount = [], [], os.path.join(tmp, "c")
        if image:
            runner, app, mount = ["--root", tmp], [image], "c"
        cmd = [*os.environ.get("AAR_TEST_WRAPPER", "").split(), exe, "--headless", "--no-gl", *runner, "--", *app,
               "-defaultconf", "-nopromptfolder", "-set", "cpu cycles=fixed 20000", "-set", "cpu core=dynamic",
               "-set", "cpu cputype=pentium_mmx", "-set", "sdl showmenu=false", "-set", "video vmemsize=8",
               "-set", "video scanline render on demand=true", "-set", "render indexed output=true",
               "-set", "render scaler=none"]
        for s in settings:
            cmd += ["-set", s]
        cmd += ["-c", f"mount c {mount}", "-c", "c:", "-c", f"skiptest {args}", "-c", "exit"]
        done = subprocess.run(cmd, capture_output=True, timeout=600, cwd=tmp)
        path = os.path.join(tmp, "aarsdl-frame.bin")
        frame = open(path, "rb").read() if os.path.exists(path) else b""
    return (done.stdout + done.stderr).decode("latin-1"), frame


def main() -> int:
    exe, com, extra = sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3:]
    image = os.path.abspath(extra[extra.index("--image") + 1]) if "--image" in extra else None
    opt = "video skip unchanged lines="
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(min(4, os.cpu_count() or 1)) as pool:
        checks = {a: pool.submit(run, exe, com, image, a, opt + "check") for a in ARGS}
        on = pool.submit(run, exe, com, image, "p 1", opt + "true")
        off = pool.submit(run, exe, com, image, "p 1", opt + "false")
        frozen = pool.submit(run, exe, com, image, "f", "video skip render if nothing changed=true")
        for a, f in checks.items():
            log, frame = f.result()
            missed = [line for line in log.splitlines() if "SKIPLINES" in line]
            ok = not missed and frame.startswith(b"AARSDL 640 480 ")
            print(f"skiptest {a}: {len(missed)} missed", "ok" if ok else "FAIL", *missed[:3], sep="\n  ")
            bad += not ok
        same = on.result()[1] == off.result()[1] != b""
        print("same last picture on and off:", "ok" if same else "FAIL")
        frame = frozen.result()[1]
        px = frame[frame.index(b"\n") + 1 + 1024:] if frame else b""
        shown = px[120 * 640:121 * 640] == b"\x55" * 640
        print("last write after 320x400 is shown:", "ok" if shown else "FAIL")
    return 1 if bad or not same or not shown else 0


if __name__ == "__main__":
    sys.exit(main())
