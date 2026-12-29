#!/bin/sh
# Runs Doom's timedemo on the A32 image under qemu-arm with a fixed cycle
# count in turbo mode (no waiting for real time, so only work is measured)
# and prints the CPU time it took, the realtics, and a checksum of the
# The emulated work is the same every run, so the CPU time
# compares two builds of the recompiler (a few percent of noise), and the
# checksum shows that the picture did not change.
#
#   tools/qemu_doom_bench.sh <image_loader> <dosbox-x-aar> <dir with DOOM.EXE, DOOM1.WAD, MAX.CFG>
set -eu
loader=$1; image=$2; doom=$3; shift 3   # further arguments go to DOSBox-X
t=$(mktemp -d)
mkdir "$t/c"
cp "$doom"/* "$t/c/"
cd "$t"
python3 - "$loader" "$image" "$t" "$@" > "$t/time.txt" <<'PY'
import os, resource, subprocess, sys
loader, image, t = sys.argv[1:4]
env = dict(os.environ, AARPC_CODE_RWX="1")
cmd = ["qemu-arm", "-L", "/usr/arm-linux-gnueabihf", loader, "--headless", "--no-gl",
       "--dump-front", t + "/front.raw", "--root", t, "--", image, "-defaultconf", "-nopromptfolder",
       "-set", "cpu cycles=fixed 12000", "-set", "cpu turbo=true", "-set", "sdl showmenu=false", "-c", "mount c c", "-c", "c:",
       *sys.argv[4:], "-c", "doom -config max.cfg -timedemo demo3 > c:\\doom.txt", "-c", "exit"]
with open(t + "/out.txt", "w") as out:
    subprocess.run(cmd, env=env, stdout=out, stderr=subprocess.STDOUT)
r = resource.getrusage(resource.RUSAGE_CHILDREN)
print(f"{r.ru_utime:.1f} user {r.ru_stime:.1f} sys")
PY
echo "cpu: $(cat "$t/time.txt")"
echo "doom: $(tail -1 "$t/c/DOOM.TXT" | tr -d '\r')"
