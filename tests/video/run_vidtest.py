#!/usr/bin/env python3
"""Runs VIDTEST.COM (tests/video/vidtest.asm) on DOSBox-X in mode 13h, mode X
and VESA 640x480x256, with the indexed (8-bit) output and with the 32-bit
output, and compares the pictures. The two take different draw and scaler
paths (the 32-bit one is upstream's), so they check each other.

Usage: run_vidtest.py <dosbox-x-aar or image_loader> <VIDTEST.COM> [--image <image>]

The picture is the last frame DOSBox-X handed to SDL, which the SDL layer
writes when a file "aarsdl-dump" exists in its directory
(sdl-aar/src/video/aar/SDL_aarframebuffer.c). AAR_TEST_WRAPPER, if set, is
put in front of the command. Exits 1 when a picture is missing, plain, or
the two differ.
"""
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile


def picture(exe, com, image, mode, indexed):
    with tempfile.TemporaryDirectory() as tmp:
        drive_c = os.path.join(tmp, "c")
        os.mkdir(drive_c)
        shutil.copy(com, os.path.join(drive_c, "VIDTEST.COM"))
        open(os.path.join(tmp, "aarsdl-dump"), "w").close()
        wrapper = os.environ.get("AAR_TEST_WRAPPER", "").split()
        runner, app, mount = [], [], drive_c
        if image:
            runner, app, mount = ["--root", tmp], [image], "c"
        cmd = [*wrapper, exe, "--headless", "--no-gl", *runner, "--", *app,
               "-defaultconf", "-nopromptfolder", "-set", "cpu cycles=fixed 12000",
               "-set", "cpu core=dynamic", "-set", "sdl showmenu=false",
               "-set", "video scanline render on demand=true",
               "-set", "video skip render if nothing changed=true",
               "-set", "render indexed output=" + ("true" if indexed else "false"),
               "-c", f"mount c {mount}", "-c", "c:", "-c", f"vidtest {mode}", "-c", "exit"]
        subprocess.run(cmd, capture_output=True, text=True, timeout=600, cwd=tmp)
        path = os.path.join(tmp, "aarsdl-frame.bin")
        if not os.path.exists(path):
            return None
        data = open(path, "rb").read()
    end = data.index(b"\n")
    _, w, h, bpp = data[:end].split()
    w, h, bpp = int(w), int(h), int(bpp)
    pal, px = data[end + 1:end + 1025], data[end + 1025:]
    if bpp == 1:
        rgb = b"".join(pal[4 * p:4 * p + 3] for p in px)
    else:   # BGRA
        rgb = b"".join(px[i + 2:i + 3] + px[i + 1:i + 2] + px[i:i + 1] for i in range(0, len(px), bpp))
    return w, h, len(set(rgb[i:i + 3] for i in range(0, len(rgb), 3))), hashlib.md5(rgb).hexdigest()


def main() -> int:
    exe, com, extra = sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3:]
    image = os.path.abspath(extra[extra.index("--image") + 1]) if "--image" in extra else None
    bad = 0
    for mode, name in ((1, "mode 13h"), (2, "mode X"), (3, "VESA 640x480x256")):
        a = picture(exe, com, image, mode, True)
        b = picture(exe, com, image, mode, False)
        print(f"{name}: indexed {a}, 32-bit {b}")
        if not a or not b or a != b or a[2] < 100:
            print("FAIL")
            bad += 1
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
