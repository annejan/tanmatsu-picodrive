#!/bin/sh
# Usage: cg.sh <name> <frames> <harness> <harness args...>
# Runs the harness under callgrind, counting only inside measured_frame, and
# prints the split. Run from the build folder; output in cg/<name>.out.
name=$1; frames=$2; shift 2
mkdir -p cg
taskset -c 10 valgrind -q --tool=callgrind --toggle-collect=measured_frame \
    --callgrind-out-file=cg/$name.out "$@" -n $frames >cg/$name.log 2>&1
tail -2 cg/$name.log | head -1 | cut -c1-120
python3 "$(dirname "$0")/cgsplit.py" cg/$name.out $frames
