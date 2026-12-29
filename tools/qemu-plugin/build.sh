#!/bin/sh
# Builds libinsncount.so. Usage: build.sh <QEMU source directory> [output directory]
set -eu
src=$1; out=${2:-.}
gcc -O2 -fPIC -shared -Wall -Wextra -I"$src/include/qemu" $(pkg-config --cflags glib-2.0) \
    -o "$out/libinsncount.so" "$(dirname "$0")/insncount.c"
