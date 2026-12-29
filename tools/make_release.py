#!/usr/bin/env python3
"""Packs the release archive for the Amiga from finished A32 build output.

    make_release.py <version> <A32 build directory> <output directory>
                    [--dosbox-x <tree>] [--allow-dirty]

Only what is named here goes in, so test scripts, benchmark programs and
disk images cannot slip into a release. The archive's SOURCE.txt names the
commits it was built from. As the GPL wants the source of exactly these
binaries to be available, the script refuses to pack when this repository or
the DOSBox-X tree has uncommitted changes, or when the DOSBox-X tree is not at
the commit this repository pins. --dosbox-x is the tree the build used, if it
was configured with -DDOSBOX_X_ROOT. Whether the commits are pushed is for you
to check (docs/releasing.md).
"""
import argparse
import os
import re
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Built-in DOS programs that may not be passed on: Tenberry's DOS/4GW is
# proprietary. DOSBox-X leaves a missing one off drive Z:, and DOS32A, which
# is free, stays there.
LEFT_OUT = {"DOS4GW.EXE"}

# archive path: path in this repository
FILES = {
    "README.txt": "dist/amiga/README.txt",
    "DOSBox-X": "dist/amiga/DOSBox-X",
    "dosbox-x.conf": "dist/amiga/dosbox-x.conf",
    "Run-win98": "dist/win98/Run-win98",
    "win98a.conf": "dist/win98/win98a.conf",
    "win98-pc/README.TXT": "dist/win98/README.TXT",
    "win98-pc/1-INSTALL.BAT": "dist/win98/1-INSTALL.BAT",
    "win98-pc/2-WINDOWS.BAT": "dist/win98/2-WINDOWS.BAT",
    "win98-pc/SETTINGS.BAT": "dist/win98/SETTINGS.BAT",
    "win98-pc/win98.conf": "dist/win98/win98.conf",
    "win98-pc/dos/INSTALL.BAT": "dist/win98/dos/INSTALL.BAT",
    "LICENSE": "LICENSE",
    "THIRD-PARTY.md": "docs/third-party.md",
    "licences/libslirp.txt": "third_party/libslirp/COPYRIGHT",
    "licences/SDL.txt": "upstream/SDL/LICENSE.txt",
    "licences/AAR.txt": "upstream/aar/LICENSE",
}


def git(tree, *args):
    return subprocess.run(["git", "-C", tree, *args], check=True, capture_output=True, text=True).stdout.strip()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("version")
    ap.add_argument("build")
    ap.add_argument("out")
    ap.add_argument("--dosbox-x", default=os.path.join(ROOT, "upstream", "dosbox-x"))
    ap.add_argument("--allow-dirty", action="store_true", help="for a trial: pack all the same, and say so in SOURCE.txt")
    a = ap.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9._-]+", a.version):
        sys.exit("version: letters, digits, dots, dashes and underscores only")

    pins = {line.split()[3]: line.split()[2] for line in git(ROOT, "ls-tree", "HEAD", "upstream/").splitlines()}
    problems = []
    if git(ROOT, "status", "--porcelain", "--ignore-submodules=all"):
        problems.append("this repository has uncommitted changes")
    # An empty submodule folder would answer for this repository instead.
    if not os.path.exists(os.path.join(a.dosbox_x, ".git")):
        sys.exit(f"{a.dosbox_x} is not a checked out DOSBox-X tree")
    if git(a.dosbox_x, "rev-parse", "HEAD") != pins["upstream/dosbox-x"]:
        problems.append("the DOSBox-X tree is not at the commit pinned in upstream/dosbox-x")
    if git(a.dosbox_x, "status", "--porcelain"):
        problems.append("the DOSBox-X tree has uncommitted changes")
    if problems:
        print("\n".join("problem: " + p for p in problems), file=sys.stderr)
        if not a.allow_dirty:
            return 1

    image = os.path.join(a.build, "dosbox-x-aar")
    builtin = os.path.join(a.build, "builtin")
    with open(image, "rb") as f:
        head = f.read(20)
    if head[:5] != b"\x7fELF\x01" or head[18:20] != b"\x28\x00":
        sys.exit(f"{image} is not a 32-bit ARM image")

    source = [
        f"DOSBox-X for AAR {a.version} was built from:",
        "",
        f"  https://github.com/luvwagn/aar-dosbox-x   {git(ROOT, 'rev-parse', 'HEAD')}",
        f"  https://github.com/luvwagn/dosbox-x       {pins['upstream/dosbox-x']}",
        f"  https://github.com/libsdl-org/SDL         {pins['upstream/SDL']}",
        f"  https://github.com/BlitterStudio/aar      {pins['upstream/aar']}",
        "",
        "docs/building.md in the first one tells how.",
    ]
    if problems:
        source += ["", "TRIAL PACKAGE, not for release:"] + ["  " + p for p in problems]

    top = "DOSBox-X-AAR"
    os.makedirs(a.out, exist_ok=True)
    path = os.path.join(a.out, f"dosbox-x-aar-{a.version}.zip")
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.write(image, f"{top}/dosbox-x-aar")
        for name in sorted(os.listdir(builtin)):
            if name.upper() not in LEFT_OUT:
                z.write(os.path.join(builtin, name), f"{top}/builtin/{name}")
        for name, src in FILES.items():
            z.write(os.path.join(ROOT, src), f"{top}/{name}")
        z.write(os.path.join(a.dosbox_x, "vs/libpng/LICENSE"), f"{top}/licences/libpng.txt")
        z.write(os.path.join(a.dosbox_x, "vs/zlib/LICENSE"), f"{top}/licences/zlib.txt")
        texts = os.path.join(ROOT, "docs", "licences")
        for name in sorted(os.listdir(texts)):
            z.write(os.path.join(texts, name), f"{top}/licences/{name}")
        z.write(os.path.join(a.build, "AARBENCH.COM"), f"{top}/c/AARBENCH.COM")
        z.writestr(f"{top}/SOURCE.txt", "\n".join(source) + "\n")
    print(f"{path}: {os.path.getsize(path)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
