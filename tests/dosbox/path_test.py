#!/usr/bin/env python3
"""Emulator test: DOSBox-X's host paths become AmigaDOS paths (Amiga images).

Runs the Amiga image on the host runner (tests/image/image_loader, under
QEMU) and has DOSBox-X use folders by POSIX-style paths that AmigaDOS reads
differently ("./games/", "games/sub/../"), and by a volume path
("DH1:Games", allowed with the runner's --abs, as aar-run's ABS allows it on
the Amiga). It reads, creates a folder, writes, renames and deletes through
them, then checks the host files (platform/posix/amigapath.c, pathwrap.c).

Usage: path_test.py <image_loader> <Amiga image>
AAR_TEST_WRAPPER, if set, is put in front of the command (QEMU).
"""
import os
import subprocess
import sys
import tempfile


def main() -> int:
    loader, image = sys.argv[1], os.path.abspath(sys.argv[2])
    with tempfile.TemporaryDirectory() as root:
        games = os.path.join(root, "games", "sub")
        os.makedirs(games)
        with open(os.path.join(games, "X.TXT"), "w", newline="") as f:
            f.write("FROM DOT PATH\r\n")
        os.mkdir(os.path.join(root, "out"))
        # A volume path: with --abs the runner opens "DH1:Games" as a host
        # path, relative to its working directory.
        vol = os.path.join(root, "DH1:Games")
        os.mkdir(vol)
        with open(os.path.join(vol, "Y.TXT"), "w", newline="") as f:
            f.write("FROM VOLUME PATH\r\n")
        with open(os.path.join(vol, "OLD.TXT"), "w", newline="") as f:
            f.write("DELETE ME\r\n")

        # DOSBox-X runs at most a handful of -c commands, so the steps are a
        # batch file on D:.
        steps = ["mount c ./games/",
                 "copy c:\\sub\\x.txt d:\\a.txt",
                 "mount e DH1:Games",
                 "copy e:\\y.txt d:\\b.txt",
                 "md e:\\newdir",
                 "copy d:\\a.txt e:\\newdir\\n.txt",
                 "ren e:\\newdir\\n.txt m.txt",
                 "del e:\\old.txt",
                 "mount f games/sub/../",
                 "copy f:\\sub\\x.txt d:\\c.txt"]
        with open(os.path.join(root, "out", "STEPS.BAT"), "w", newline="") as f:
            f.write("\r\n".join(steps) + "\r\n")
        wrapper = os.environ.get("AAR_TEST_WRAPPER", "").split()
        cmd = [*wrapper, loader, "--headless", "--no-gl", "--root", root, "--abs",
               "--", image, "-defaultconf", "-nopromptfolder",
               "-c", "mount d out", "-c", "call d:\\steps.bat", "-c", "exit"]
        run = subprocess.run(cmd, capture_output=True, text=True, timeout=600, cwd=root)
        status = [l for l in (run.stderr + run.stdout).splitlines() if l.startswith("aar-host:")]
        print(status[-1] if status else "(no runner status line)")
        failures = []
        if run.returncode != 0:
            failures.append(f"exit code {run.returncode}")

        def read(*parts):
            p = os.path.join(root, *parts)
            if not os.path.exists(p):
                return None
            with open(p, newline="") as f:
                return f.read()

        out = {n.lower(): n for n in os.listdir(os.path.join(root, "out"))}
        out.pop("steps.bat", None)
        for name, want, how in (("a.txt", "FROM DOT PATH", "mount c ./games/"),
                                ("b.txt", "FROM VOLUME PATH", "mount e DH1:Games"),
                                ("c.txt", "FROM DOT PATH", "mount f games/sub/../")):
            got = read("out", out[name]) if name in out else None
            if not got or want not in got:
                failures.append(f"{how}: copy gave {got!r}")
        newdir = os.path.join(vol, "NEWDIR")
        if not os.path.isdir(newdir):
            failures.append("MD E:\\NEWDIR made no folder in DH1:Games")
        else:
            names = [n.upper() for n in os.listdir(newdir)]
            if names != ["M.TXT"]:
                failures.append(f"after COPY and REN, NEWDIR holds {names}")
        if os.path.exists(os.path.join(vol, "OLD.TXT")):
            failures.append("DEL E:\\OLD.TXT left the file")
        for f in failures:
            print("FAIL:", f)
        if failures:
            print(run.stdout[-3000:])
        print("path_test:", "FAILED" if failures else "passed")
        return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
