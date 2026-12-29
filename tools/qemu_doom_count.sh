#!/bin/sh
# Doom's timedemo on the A32 image under a qemu-arm with the insncount plugin
# (tools/qemu-plugin): prints the exact number of ARM instructions executed,
# which is the same on every run (to about 0.02%)and the realtics. Leaves the per-block counts and the image map in the directory it
# prints, for tools/insn_report.py.
#
#   tools/qemu_doom_count.sh <qemu-arm> <libinsncount.so> <image_loader> <dosbox-x-aar> <dir with DOOM.EXE, DOOM1.WAD, MAX.CFG>
# The settings are those of dist/amiga/dosbox-x.conf, with a fixed cycle count
# in turbo mode. Further arguments go to DOSBox-X. DEMO_CMD replaces the command that is run.
set -eu
qemu=$1; plugin=$2; loader=$3; image=$4; doom=$5; shift 5
t=$(mktemp -d)
mkdir "$t/c"
cp "$doom"/* "$t/c/"
cd "$t"
AARPC_CODE_RWX=1 AAR_IMAGE_MAP="$t/map.txt" "$qemu" -L /usr/arm-linux-gnueabihf -plugin "$plugin,out=$t/insns.txt" \
    "$loader" --headless --no-gl --dump-front "$t/front.raw" --root "$t" -- "$image" -defaultconf -nopromptfolder \
    -set "cpu cycles=fixed 12000" -set "cpu turbo=true" -set "sdl showmenu=false" \
    -set "cpu core=dynamic" -set "dosbox memsize=16" -set "mixer rate=22050" \
    -set "video scanline render on demand=true" -set "video skip render if nothing changed=true" \
    -c "mount c c" -c "c:" \
    "$@" -c "${DEMO_CMD:-doom -config max.cfg -timedemo demo3 > c:\\doom.txt}" -c "exit" > "$t/out.txt" 2>&1 || true
head -1 "$t/insns.txt" | awk '{printf "instructions: %.1f million\n", $2/1e6}'
grep -a "timed" "$t/c/DOOM.TXT" 2>/dev/null | tr -d '\r' | sed 's/^/doom: /' || true
echo "dir: $t"
