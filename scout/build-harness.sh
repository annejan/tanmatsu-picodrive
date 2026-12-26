#!/bin/sh
# Usage: build-harness.sh <core build folder>   (holds picodrive_libretro.so)
# Writes <folder>/harness, linked to the core with an rpath.
set -e
here=$(cd "$(dirname "$0")" && pwd)
d=$(cd "$1" && pwd)
gcc -O2 -g -Wall -I "$d/platform/libretro/libretro-common/include" \
    -o "$d/harness" "$here/harness.c" "$d/picodrive_libretro.so" -Wl,-rpath,"$d"
