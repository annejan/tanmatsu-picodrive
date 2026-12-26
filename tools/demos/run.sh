#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
# Demo checks on the PC (NOTES.md, "Demos and homebrew"). Set W to a scratch folder.
# run.sh name rom frames [region] [pads]  -> $W/run/name/{out.txt,f.csv,s*.ppm}
W=${W:?scratch folder}
H=$(cd "$(dirname "$0")/../.." && pwd)/build/host/pd_host
n=$1; rom=$2; fr=$3; reg=$4; pads=${5:-none}
o=$W/run/$n; rm -rf "$o"; mkdir -p "$o"
[ -n "$reg" ] && [ "$reg" != - ] && export PD_REGION=$reg
PD_FM1=1 PD_CSV=$o/f.csv PD_SHOTS=$o/s:${EVERY:-600} taskset -c 9 "$H" "$rom" "$fr" "$o/last.ppm" 1 32000 - "$pads" >"$o/out.txt" 2>"$o/err.txt"
grep -h "^system\|^host" "$o/out.txt"; head -3 "$o/err.txt"
python3 -I - "$o/f.csv" <<'PY'
import sys
r=[l.strip().split(',') for l in open(sys.argv[1])]
n=[int(x[1]) for x in r]; h=[x[2] for x in r]
if not n: sys.exit()
w=300
best=max(range(0,max(1,len(n)-w)),key=lambda i:sum(n[i:i+w]))
last=len(h)-1
while last>0 and h[last]==h[-1]: last-=1
print("  instr/frame M: mean %.2f, max frame %.2f at %d, heaviest 300 frames %.2f from %d; picture last changed at frame %d of %d"%(sum(n)/len(n)/1e6,max(n)/1e6,n.index(max(n)),sum(n[best:best+w])/w/1e6,best,last,len(h)))
PY
