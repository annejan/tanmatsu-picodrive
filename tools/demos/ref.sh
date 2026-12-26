#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
# Demo checks on the PC (NOTES.md, "Demos and homebrew"). Set W to a scratch folder.
# ref.sh name rom frames : Genesis Plus GX pictures at the same frames
W=${W:?scratch folder}
n=$1; rom=$2; fr=$3; e=${EVERY:-600}
o=$W/ref/$n; rm -rf "$o"; mkdir -p "$o"
args=""; i=$e; c=0
while [ $i -lt $fr ] && [ $c -lt 31 ]; do args="$args -s $i:$o/s$(printf %06d $i).ppm"; i=$((i+e)); c=$((c+1)); done
cd $(cd "$(dirname "$0")/../.." && pwd)/build && taskset -c 9 ${REFCORE:-gpgx}/harness $REFOPT -q -n "$fr" $args "$rom" >"$o/out.txt" 2>&1
tail -2 "$o/out.txt"
