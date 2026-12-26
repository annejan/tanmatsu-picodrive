#!/bin/sh
# Usage: heap.sh <name> <harness> <args...>: peak heap (malloc) with massif, and
# the anonymous mmap calls the core makes itself (ROM, 32X and CD memory).
name=$1; shift
mkdir -p heap
taskset -c 10 valgrind -q --tool=massif --massif-out-file=heap/$name.massif "$@" >/dev/null 2>&1
awk -F= '/^mem_heap_B=/ {if ($2>m) m=$2} END {printf "%s: peak malloc heap %.2f MB\n", n, m/1048576}' n=$name heap/$name.massif
taskset -c 10 strace -f -e trace=mmap,mremap,munmap -o heap/$name.strace "$@" >/dev/null 2>&1
grep -E 'mmap\(.*MAP_ANONYMOUS' heap/$name.strace | awk -F'[(,]' '{s=$3+0; if (s>=65536) print "  mmap", s}' | sort | uniq -c | sort -k3 -n | tail -12
