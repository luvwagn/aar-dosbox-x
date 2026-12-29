#!/usr/bin/env python3
"""Emulator test: the emulated PC's clock shows the host's local time.

Runs the Amiga image on the host runner (tests/image/image_loader, under
QEMU) in several time zones at once. A DOS program reads the real-time clock
(INT 1Ah, what Windows reads at its start) and DIR shows the date of a file on
a mounted folder; both must be local time. The runner gives the time in UTC
and the offset as a locale setting, as aar-run does from the Amiga's
(platform/posix/timezone.c).
The runner's own TZ is kept from the image (--env, a stand-in for ENV:), as
the C library in the image would read it: an Amiga usually has no ENV:TZ. In
one run there is one, and it must not matter.

Usage: clock_test.py <image_loader> <Amiga image>
AAR_TEST_WRAPPER, if set, is put in front of the command (QEMU).
"""
import datetime
import os
import re
import subprocess
import sys
import tempfile

# TZ of the host runner, minutes east of UTC. Half hours check the minutes.
ENV_TZ = {"NST3:30": "EST5"}  # what ENV:TZ holds, in the run of that zone
ZONES = (("PST8", -480), ("NST3:30", -210), ("UTC0", 0), ("IST-5:30", 330))
FILE_UTC = datetime.datetime(2026, 7, 4, 3, 10, tzinfo=datetime.timezone.utc)

# RTC.COM: prints year, month, day, hour, minute, second of the RTC, 14 digits
RTC_COM = bytes.fromhex(
    "b404 cd1a"      # mov ah,4 / int 1Ah: CX = century, year; DX = month, day
    "52 51"          # push dx / push cx
    "58 e81900"      # pop ax / call word
    "58 e81500"      # pop ax / call word
    "b402 cd1a"      # mov ah,2 / int 1Ah: CX = hour, minute; DH = second
    "52 89c8"        # push dx / mov ax,cx
    "e80b00"         # call word
    "58 88e0"        # pop ax / mov al,ah
    "e80c00"         # call byte
    "b8004c cd21"    # exit
    # word: AX as four digits
    "50 88e0 e80100 58"              # push ax / mov al,ah / call byte / pop ax
    # byte: AL as two digits
    "50 b104 d2e8 e80100 58"         # push ax / shr al,4 / call digit / pop ax
    # digit: the low four bits of AL
    "240f 0430 88c2 b402 cd21 c3")   # and al,15 / add al,'0' / int 21h, 2 / ret


def start(root, loader, image, tz):
    d = os.path.join(root, tz.replace(":", "_"))
    os.makedirs(os.path.join(d, "out"))
    envdir = os.path.join(d, "env")
    os.mkdir(envdir)
    if tz in ENV_TZ:
        with open(os.path.join(envdir, "TZ"), "w") as f:
            f.write(ENV_TZ[tz])
    with open(os.path.join(d, "out", "RTC.COM"), "wb") as f:
        f.write(RTC_COM)
    old = os.path.join(d, "out", "OLD.TXT")
    open(old, "w").close()
    os.utime(old, (FILE_UTC.timestamp(),) * 2)
    wrapper = os.environ.get("AAR_TEST_WRAPPER", "").split()
    cmd = [*wrapper, loader, "--headless", "--no-gl", "--root", d, "--env", envdir, "--", image,
           "-defaultconf", "-nopromptfolder", "-c", "mount c out", "-c", "c:",
           "-c", "rtc > rtc.txt", "-c", "dir old.txt > dir.txt", "-c", "exit"]
    log = open(os.path.join(d, "log.txt"), "w")
    return d, subprocess.Popen(cmd, stdout=log, stderr=log, cwd=d, env={**os.environ, "TZ": tz})


def read(d, name):
    for n in os.listdir(os.path.join(d, "out")):
        if n.lower() == name:
            with open(os.path.join(d, "out", n), encoding="latin-1") as f:
                return f.read()
    return ""


def main() -> int:
    loader, image = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    failures = []
    with tempfile.TemporaryDirectory() as root:
        runs = [(tz, east, *start(root, loader, image, tz)) for tz, east in ZONES]
        begin = datetime.datetime.now(datetime.timezone.utc)
        for tz, east, d, proc in runs:
            try:
                if proc.wait(timeout=600) != 0:
                    failures.append(f"{tz}: exit code {proc.returncode}")
            except subprocess.TimeoutExpired:
                proc.kill()
                failures.append(f"{tz}: did not end")
            shift = datetime.timedelta(minutes=east)
            got = read(d, "rtc.txt").strip()
            try:
                rtc = datetime.datetime.strptime(got, "%Y%m%d%H%M%S").replace(tzinfo=datetime.timezone.utc)
                now = datetime.datetime.now(datetime.timezone.utc)
                off = (rtc - shift - begin).total_seconds()
                print(f"{tz}: RTC {rtc:%Y-%m-%d %H:%M:%S}, {off:+.0f} s from the start of the test")
                if not -5 <= off <= (now - begin).total_seconds() + 5:
                    failures.append(f"{tz}: the RTC is not local time")
            except ValueError:
                failures.append(f"{tz}: RTC.COM printed {got!r}")
            line = next((l for l in read(d, "dir.txt").splitlines() if l.upper().startswith("OLD ")), "")
            want = FILE_UTC + shift
            print(f"{tz}: {line.strip()}")
            hour = f"0?({want.hour}|{want.hour % 12 or 12})"  # 24 or 12 hour clock
            if not (re.search(rf"\b{want.month:02}.{want.day:02}.{want.year}\b", line)
                    and re.search(rf"\b{hour}:{want.minute:02}", line)):
                failures.append(f"{tz}: OLD.TXT should be of {want:%m/%d/%Y %H:%M}")
            if failures:
                with open(os.path.join(d, "log.txt"), errors="replace") as f:
                    print(f.read()[-1500:])
    for f in failures:
        print("FAIL:", f)
    print("clock_test:", "FAILED" if failures else "passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
