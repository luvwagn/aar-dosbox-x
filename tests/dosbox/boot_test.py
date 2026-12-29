#!/usr/bin/env python3
"""Emulator test: DOSBox-X boots headless on the host runner and runs DOS.

Mounts a fresh folder as C:, runs VER and ECHO into a file from the DOS
shell, copies a built-in program from Z: (which, with AAR_BUILTINS_ON_DISK,
DOSBox-X read from builtin/ beside the executable; the copy must match that
file), and lets the runner stop the app after a number of frames, which
also checks that a stop request makes DOSBox-X exit.

With --dynamic, DOSBox-X runs on its recompiler, and the test also checks
the code-cache counters: blocks must have been synced through the AAR code
region hooks, and none rejected.

Usage: boot_test.py <dosbox-x-aar executable> [--dynamic] [--image <image>] [extra runner options...]
AAR_TEST_WRAPPER, if set, is put in front of the command (QEMU for ARM builds).

With --image, the executable is tests/image_loader and <image> the Amiga
image (an A32 build's dosbox-x-aar): the very file that goes to the card runs
on the host runner. The temporary folder is then the AAR root: C: is mounted
by a relative path, as absolute host paths are refused (spec 7.1), and the
image's builtin/ is copied there.
"""
import os
import shutil
import subprocess
import sys
import tempfile


def main() -> int:
    exe, extra = sys.argv[1], sys.argv[2:]
    dynamic = "--dynamic" in extra
    extra = [a for a in extra if a != "--dynamic"]
    image = None
    if "--image" in extra:
        i = extra.index("--image")
        image = os.path.abspath(extra[i + 1])
        del extra[i:i + 2]
    core = ["-set", "cpu core=dynamic"] if dynamic else []
    env = dict(os.environ, AARPC_STATS="1")
    with tempfile.TemporaryDirectory() as tmp:
        drive_c = os.path.join(tmp, "c")
        os.mkdir(drive_c)
        wrapper = os.environ.get("AAR_TEST_WRAPPER", "").split()
        mount = drive_c
        app = []
        builtin_dir = os.path.join(os.path.dirname(os.path.abspath(exe)), "builtin")
        if image:
            builtin_dir = os.path.join(os.path.dirname(image), "builtin")
            if os.path.isdir(builtin_dir):
                shutil.copytree(builtin_dir, os.path.join(tmp, "builtin"))
            extra = ["--root", tmp, *extra]
            mount = "c"
            app = [image]
        cmd = [*wrapper, exe, "--headless", "--no-gl", "--frames", "60", *extra, "--", *app,
               "-defaultconf", "-nopromptfolder", *core,
               "-c", f"mount c {mount}", "-c", "c:",
               "-c", "ver > out.txt", "-c", "echo BOOT-TEST-OK>> out.txt",
               "-c", "copy z:\\bin\\mpxplay.exe c:\\"]
        try:
            run = subprocess.run(cmd, capture_output=True, text=True, timeout=600, env=env)
        except subprocess.TimeoutExpired:
            print("FAIL: DOSBox-X did not exit within 600 s after the stop request")
            return 1
        status = [l for l in run.stderr.splitlines() if l.startswith("aar-host:")]
        print(status[-1] if status else "(no runner status line)")
        failures = []
        if run.returncode != 0:
            failures.append(f"exit code {run.returncode}")
        if not status or "flips=60" not in status[-1]:
            failures.append("the runner did not count 60 presented frames")
        names = {n.lower(): n for n in os.listdir(drive_c)}
        if "out.txt" not in names:
            failures.append("DOS did not create OUT.TXT on drive C")
        else:
            with open(os.path.join(drive_c, names["out.txt"]), "rb") as f:
                text = f.read().decode("ascii", "replace").replace("\r", "")
            if "DOSBox-X version" not in text:
                failures.append(f"VER output missing: {text!r}")
            if "BOOT-TEST-OK" not in text:
                failures.append(f"ECHO output missing: {text!r}")
        on_disk = os.path.join(builtin_dir, "MPXPLAY.EXE")
        if os.path.exists(on_disk):
            if "mpxplay.exe" not in names:
                failures.append("COPY of Z:\\BIN\\MPXPLAY.EXE made no file: the built-in was not on Z:")
            else:
                with open(on_disk, "rb") as a, open(os.path.join(drive_c, names["mpxplay.exe"]), "rb") as b:
                    if a.read() != b.read():
                        failures.append("Z:\\BIN\\MPXPLAY.EXE differs from builtin/MPXPLAY.EXE")
        # An image writes stderr through the runner's console, to stdout.
        output = (run.stderr + "\n" + run.stdout).splitlines()
        stats = [l for l in output if l.startswith("aarpc:")]
        if stats:
            print(stats[-1])
        if dynamic:
            fields = dict(kv.split("=") for kv in stats[-1].split()[2:]) if stats else {}
            if int(fields.get("syncs", "0")) == 0:
                failures.append("the dynamic core synced no code through the AAR hooks")
            if int(fields.get("rejected", "1")) != 0:
                failures.append("code syncs were rejected (a sync outside the code region)")
        for f in failures:
            print("FAIL:", f)
        print("boot_test:", "FAILED" if failures else "passed")
        return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
