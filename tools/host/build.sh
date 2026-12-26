#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
# Host test build: PicoDrive with the badge's source list, defines and core
# glue (port/pd_core.c), and tools/host/pd_host.c in place of the badge.
# Usage: tools/host/build.sh [out folder]   (default build/host)
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
out=${1:-$root/build/host}
pd=$root/components/picodrive
mkdir -p "$out"
srcs=$(sed "s#^#$pd/picodrive/#" "$pd/sources.txt")
wraps=$(sed 's/^/-Wl,--wrap=/' "$pd/wraps.txt" | tr '\n' ' ')
$(taskset -c 9 true 2>/dev/null && echo taskset -c 9) gcc -O2 -g -w -fno-strict-aliasing $(cat "$pd/defines.txt") \
    -I "$pd/picodrive" -I "$pd/picodrive/zlib" -I "$pd/port" \
    -o "$out/pd_host" "$root/tools/host/pd_host.c" "$pd/port/pd_core.c" "$pd/port/pd_stubs.c" "$pd/port/pd_fm.c" "$pd/port/pd_fm1.c" $srcs $wraps -lm -lpthread
echo "$out/pd_host"
