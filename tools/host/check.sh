#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
# Host checks of the port's core glue, on test ROMs that are not in the
# repository:
#   tools/host/check.sh <folder with the test ROMs>
# For each Mega Drive ROM: the YM2612 on a second thread gives the same sound
# sample for sample, the same picture and the same state file as without it,
# and a state loads to the same picture. For the Master System and Game Gear
# ROMs: a picture, and a state that loads to the same picture. For all: the
# ROM read in steps, with a sign of life at each 256 KB as on the badge, gives
# the same picture and the same state file.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
roms=${1:?folder with the test ROMs}
out=$root/build/host/check
mkdir -p "$out"
[ -x "$root/build/host/pd_host" ] || "$root/tools/host/build.sh" >/dev/null
host=$root/build/host/pd_host
fail=0
# The load in steps gave a sign of life for each 256 KB of the file, and one
# at its end
steps() {
    want=$(( ($(stat -c %s "$1") + 262143) / 262144 ))
    got=$(sed -n 's/^load: \([0-9]*\) signs of life$/\1/p' "$out/s.txt")
    [ -n "$got" ] && [ "$got" -ge "$want" ]
}
for rom in "$roms"/*.bin "$roms"/*.md; do
    [ -f "$rom" ] || continue
    n=$(basename "$rom")
    PD_SND=$out/a.raw "$host" "$rom" 1800 "$out/a.ppm" 1 32000 "$out/a.st" >"$out/a.txt" 2>/dev/null
    PD_FM1=1 PD_SND=$out/b.raw "$host" "$rom" 1800 "$out/b.ppm" 1 32000 "$out/b.st" >"$out/b.txt" 2>/dev/null
    PD_FM1=1 PD_MEM=1 "$host" "$rom" 1800 - 1 32000 "$out/m.st" >"$out/m.txt" 2>/dev/null
    PD_STEPS=1 "$host" "$rom" 1800 "$out/s.ppm" 1 32000 "$out/s.st" >"$out/s.txt" 2>/dev/null
    ok=ok
    cmp -s "$out/a.st" "$out/m.st" || ok="STATE BY MEMORY DIFFERS"
    grep -q "same picture after load" "$out/m.txt" || ok="$ok, STATE LOAD (memory)"
    cmp -s "$out/a.raw" "$out/b.raw" || ok="$ok, SOUND DIFFERS"
    cmp -s "$out/a.ppm" "$out/b.ppm" || ok="$ok, PICTURE DIFFERS"
    cmp -s "$out/a.st" "$out/b.st" || ok="$ok, STATE FILE DIFFERS"
    grep -q "same picture after load" "$out/a.txt" || ok="$ok, STATE LOAD (one thread)"
    grep -q "same picture after load" "$out/b.txt" || ok="$ok, STATE LOAD (two threads)"
    steps "$rom" || ok="$ok, NO SIGN OF LIFE IN THE LOAD"
    cmp -s "$out/a.ppm" "$out/s.ppm" || ok="$ok, PICTURE DIFFERS (load in steps)"
    cmp -s "$out/a.st" "$out/s.st" || ok="$ok, STATE FILE DIFFERS (load in steps)"
    [ "$ok" = ok ] || fail=1
    echo "$n: $ok"
done
for rom in "$roms"/*.sms "$roms"/*.gg; do
    [ -f "$rom" ] || continue
    n=$(basename "$rom")
    "$host" "$rom" 600 "$out/c.ppm" 1 32000 "$out/c.st" >"$out/c.txt" 2>/dev/null
    PD_MEM=1 "$host" "$rom" 600 - 1 32000 "$out/n.st" >"$out/n.txt" 2>/dev/null
    PD_STEPS=1 "$host" "$rom" 600 "$out/s.ppm" 1 32000 "$out/s.st" >"$out/s.txt" 2>/dev/null
    ok=ok
    grep -q "same picture after load" "$out/c.txt" || ok="STATE LOAD"
    cmp -s "$out/c.st" "$out/n.st" || ok="$ok, STATE BY MEMORY DIFFERS"
    grep -q "same picture after load" "$out/n.txt" || ok="$ok, STATE LOAD (memory)"
    steps "$rom" || ok="$ok, NO SIGN OF LIFE IN THE LOAD"
    cmp -s "$out/c.ppm" "$out/s.ppm" || ok="$ok, PICTURE DIFFERS (load in steps)"
    cmp -s "$out/c.st" "$out/s.st" || ok="$ok, STATE FILE DIFFERS (load in steps)"
    [ "$ok" = ok ] || fail=1
    echo "$n: $ok"
done
exit $fail
