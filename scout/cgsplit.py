#!/usr/bin/env python3
"""Split a callgrind profile by emulator part, from the exclusive cost of each
function and the source file it is in.
Usage: cgsplit.py callgrind.out frames [-v]"""
import re, subprocess, sys, collections
out, frames = sys.argv[1], int(sys.argv[2])
RULES = [
    (r'cpu/fame/|cpu/musashi/|pico/sek\.c', '68000 (main, and sub on Sega CD)'),
    (r'cpu/cz80/|pico/z80if\.c', 'Z80'),
    (r'cpu/sh2/|cpu/drc/', 'SH2'),
    (r'pico/32x/draw', '32X video'),
    (r'pico/32x/', '32X bus, PWM'),
    (r'pico/cd/(gfx|cell_map)', 'CD graphics chip'),
    (r'pico/cd/(pcm|cdd|cdc|cd_|cue|mcd_|libchdr)|mp3|tremor|ogg', 'CD sound and drive'),
    (r'pico/cd/', 'CD bus, sub-68000 glue'),
    (r'pico/(draw|draw2|mode4)\.c', 'video'),
    (r'sound/ym2612', 'YM2612 FM'),
    (r'sound/(ym2413|emu2413)', 'YM2413 FM'),
    (r'sound/sn76496', 'PSG'),
    (r'sound/(sound|mix|resampler)|pico/sound/', 'sound mix, DAC, resample'),
    (r'pico/videoport\.c', 'VDP port, FIFO, DMA'),
    (r'pico/(memory|sms|cart|misc|eeprom)\.c|pico/carthw', 'bus and memory handlers'),
    (r'pico/pico|pico/pico_cmn', 'frame loop'),
    (r'libretro|harness', 'frontend'),
    (r'mem(cpy|set|move)|string|libc', 'libc memcpy/memset'),
]
txt = subprocess.run(['callgrind_annotate', '--threshold=100', '--auto=no', out],
                     capture_output=True, text=True).stdout
cat = collections.Counter(); total = 0; unk = collections.Counter()
for line in txt.splitlines():
    m = re.match(r'\s*([\d,]+) \([\d. ]+%\)\s+(\S.*)$', line)
    if not m or 'PROGRAM TOTALS' in line: continue
    n = int(m.group(1).replace(',', '')); name = m.group(2)
    # the sub-68000 of the Sega CD and the SH2 use the same interpreter file
    for pat, c in RULES:
        if re.search(pat, name):
            cat[c] += n; break
    else:
        cat['other'] += n; unk[name[:70]] += n
    total += n
print(f"{out}: {total/frames/1e6:.3f} M instructions a frame over {frames} frames")
for c, n in cat.most_common():
    print(f"  {c:28s} {n/frames/1e6:7.3f} M  {100*n/total:5.1f}%")
if '-v' in sys.argv:
    for k, n in unk.most_common(8): print('   other:', k, n)
