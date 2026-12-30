#!/usr/bin/env python3
"""Packs the release archive (LHA) for the Amiga from finished A32 build output.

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
import posixpath
import re
import subprocess
import sys

import amiga_docs
import lha

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Built-in DOS programs that stay out of the archive. DOSBox-X leaves a missing
# one off drive Z:.
LEFT_OUT = {
    "DOS4GW.EXE",    # proprietary (Tenberry); DOS32A, which is free, stays
    "MPXPLAY.EXE",   # no permission to pass it on found
    "EVAL.EXE",      # the same
    "CDPLAY.EXE",    # SJGPLAY renamed: only unchanged, and not commercially
    "SJGPLAY.ZIP",
}

# Markdown documents, converted for the Amiga: archive path, format, source
DOCS = [
    ("Getting-started.guide", "guide", "docs/getting-started.md"),
    ("THIRD-PARTY.txt", "text", "docs/third-party.md"),
]

# Workbench icons (tools/mkicon.py): archive path: file in dist/amiga/icons.
# "../" is beside the drawer, for the drawer's own icon.
ICONS = {
    "../DOSBox-X.info": "drawer.info",
    "c.info": "c.info",
    "DOSBox-X.info": "DOSBox-X.info",
    "Run-win98.info": "Run-win98.info",
    "Getting-started.guide.info": "Getting-started.guide.info",
    "README.txt.info": "README.txt.info",
}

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
        f"DOSBox-X {a.version} for AAR was built from:",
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

    top = "DOSBox-X"
    os.makedirs(a.out, exist_ok=True)
    path = os.path.join(a.out, f"dosbox-x-aar-{a.version}.lha")
    members = {}

    def add(name, src):
        with open(src, "rb") as f:
            members[name] = f.read()

    add("dosbox-x-aar", image)
    for name in sorted(os.listdir(builtin)):
        if name.upper() not in LEFT_OUT:
            add(f"builtin/{name}", os.path.join(builtin, name))
    for name, src in FILES.items():
        add(name, os.path.join(ROOT, src))
    for name, src in ICONS.items():
        add(name, os.path.join(ROOT, "dist", "amiga", "icons", src))
    for name, kind, src in DOCS:
        with open(os.path.join(ROOT, src), encoding="utf-8") as f:
            members[name] = amiga_docs.convert(kind, f.read(), name)
    for lib in ("libpng", "zlib"):
        add(f"licences/{lib}.txt", os.path.join(a.dosbox_x, "vs", lib, "LICENSE"))
    texts = os.path.join(ROOT, "docs", "licences")
    for name in sorted(os.listdir(texts)):
        add(f"licences/{name}", os.path.join(texts, name))
    add("c/AARBENCH.COM", os.path.join(a.build, "AARBENCH.COM"))
    members["SOURCE.txt"] = ("\n".join(source) + "\n").encode()
    # All files get the date of the commit, so the same input gives the same archive.
    date = int(git(ROOT, "log", "-1", "--format=%ct"))
    lha.write(path, [(posixpath.normpath(f"{top}/{name}"), data, date) for name, data in members.items()])
    print(f"{path}: {os.path.getsize(path)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
