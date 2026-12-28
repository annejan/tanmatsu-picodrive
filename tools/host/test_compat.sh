#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
# Do the files of a released version still load in this tree?
#   tools/host/test_compat.sh [tag] [more ROMs...]      (default tag: v0.1.1)
# Builds tools/host/test_compat.c twice: with main/settings.c, main/safefile.c
# and the core's glue of the tag (from git, into build/host/compat/<tag>), and
# with this tree's. The released program writes a state, the battery RAM and
# settings.txt; this tree's program reads them. The ROMs are our own
# (tools/testrom); name more files to try them too.
# What it does not cover: main/main.c, which makes the files' names
# (<name>.srm, <name>.state) and does not build on a PC.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
tag=${1:-v0.1.1}
[ $# -gt 0 ] && shift
out=$root/build/host/compat
old=$out/$tag
pd=$root/components/picodrive
rm -rf "$old" "$out/files"
mkdir -p "$old" "$out/files"
git -C "$root" archive "$tag" main/settings.c main/settings.h main/safefile.c main/safefile.h \
    components/picodrive/port components/picodrive/sources.txt components/picodrive/defines.txt \
    components/picodrive/wraps.txt | tar -x -C "$old"
was=$(git -C "$root" ls-tree "$tag" components/picodrive/picodrive | cut -c15-54)
now=$(git -C "$pd/picodrive" rev-parse HEAD)
if [ "$was" != "$now" ]; then
    echo "The core of $tag is commit $was, this tree has $now: check the old one out and build by hand." >&2
    exit 2
fi
one=$(taskset -c 9 true 2>/dev/null && echo "taskset -c 9" || true)
build() {  # <program> <tree with main/ and components/picodrive/port> [-DOLD]
    opd=$2/components/picodrive
    srcs=$(sed "s#^#$pd/picodrive/#" "$opd/sources.txt")
    wraps=$(sed 's/^/-Wl,--wrap=/' "$opd/wraps.txt" | tr '\n' ' ')
    # shellcheck disable=SC2046,SC2086
    $one gcc -O2 -g -w -fno-strict-aliasing $3 $(cat "$opd/defines.txt") -I "$pd/picodrive" -I "$pd/picodrive/zlib" \
        -I "$opd/port" -I "$2/main" -o "$1" "$root/tools/host/test_compat.c" "$2/main/settings.c" \
        "$2/main/safefile.c" "$opd/port/pd_core.c" "$opd/port/pd_stubs.c" "$opd/port/pd_fm.c" "$opd/port/pd_fm1.c" \
        $srcs $wraps -lm -lpthread
}
build "$out/compat_old" "$old" -DOLD
build "$out/compat_new" "$root"
f=$out/files
python3 "$root/tools/testrom/make_sramrom.py" "$f" >/dev/null
python3 "$root/tools/testrom/make_testrom.py" "$f/tpk-bars.gg" >/dev/null
bad=0

# The last line a program prints is its result; the core's own lines go before it
last() { "$@" 2>/dev/null | tail -n 1; }

# States, and the battery RAM beside them
for rom in "$f/tpk-sram.md" "$f/tpk-sram.sms" "$f/tpk-bars.gg" "$@"; do
    name=$(basename "$rom")
    want=$(last "$out/compat_old" save "$rom" 300 "$f/$name.state" "$f/$name.srm" 120)
    same=$(last "$out/compat_old" load "$rom" "$f/$name.state" "$f/$name.srm" 300 120)
    got=$(last "$out/compat_new" load "$rom" "$f/$name.state" "$f/$name.srm" 300 120)
    cold=$(last "$out/compat_new" save "$rom" 0 "$f/cold.state" "$f/cold.srm" 120)
    # (a game that stands still has the same picture without the state: then only "it loads" is shown)
    [ "${cold%% state*}" = "${want%% state*}" ] && moves="a still picture" || moves="not the picture of a fresh start"
    if [ -n "$want" ] && [ "${want%% state*}" = "${got%% state*}" ] && [ "${want%% state*}" = "${same%% state*}" ]; then
        echo "state of $tag, $name: loads, and the game goes on to the same picture ($got; $moves)"
    else
        echo "state of $tag, $name: FAILS ($tag after its own save: $want; $tag after a load: $same; this tree: $got)"
        bad=1
    fi
done

# Battery RAM alone: our ROMs count their starts in it
for rom in "$f/tpk-sram.md" "$f/tpk-sram.sms"; do
    name=$(basename "$rom")
    rm -f "$f/$name.srm"
    last "$out/compat_old" start "$rom" "$f/$name.srm" >/dev/null
    two=$(last "$out/compat_old" start "$rom" "$f/$name.srm")
    three=$(last "$out/compat_new" start "$rom" "$f/$name.srm")
    case "$name: $two / $three" in
        *.md:*"bytes 0 2 after"*/*"bytes 0 3 after"* | *.sms:*"bytes 2 "*/*"bytes 3 "*)
            echo "battery RAM of $tag, $name: read, the count goes from 2 to 3 ($three)" ;;
        *)
            echo "battery RAM of $tag, $name: FAILS ($tag: $two; this tree: $three)"
            bad=1 ;;
    esac
done

# settings.txt: every value that the released version can write
n=0
for picture in 0 1 2; do for volume in 0 37 100; do for region in 0 1 2 3; do for bits in 000 100 010 001 111; do
    six=$(echo $bits | cut -c1); two=$(echo $bits | cut -c2); fast=$(echo $bits | cut -c3)
    "$out/compat_old" write "$f/settings.txt" $picture $volume $region "$six" "$two" "$fast"
    wrote=$("$out/compat_old" read "$f/settings.txt")
    read=$("$out/compat_new" read "$f/settings.txt" 2>/dev/null)
    want="$wrote
game \"\"; a game without its own file: no file, region $region six $six two $two slot 1"
    if [ "$read" != "$want" ]; then
        echo "settings of $tag FAIL: wrote '$wrote', this tree reads '$read'"
        bad=1
    fi
    n=$((n + 1))
done; done; done; done
echo "settings.txt of $tag: $n files read, each value as it was written; a game takes the region, the pad and the players from it"

# And back: the released version reads what this tree writes (it has no "game=")
"$out/compat_new" write "$f/settings.txt" 2 55 3 1 1 1 "/sd/roms/megadrive/A game (Europe).md"
back=$("$out/compat_old" read "$f/settings.txt")
if [ "$back" = "picture 2 volume 55 region 3 six 1 two 1 fast 1" ]; then
    echo "settings.txt of this tree: $tag reads it ($back)"
else
    echo "settings.txt of this tree: $tag FAILS to read it ($back)"
    bad=1
fi
[ $bad = 0 ] && echo "compat: the files of $tag load: ok" || { echo "compat: FAILED"; exit 1; }
