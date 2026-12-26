#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""Make a test ROM of our own for the Game Gear or the Master System.

    make_testrom.py out.gg      (or out.sms)

The ROM shows diagonal bars in 16 colours and plays one 440 Hz tone on the
SN76489. It is 32 KB of hand-assembled Z80 code and tables: nothing in it
comes from another ROM, so it can go anywhere a test needs a Game Gear ROM
(free Game Gear homebrew is scarce). The picture has a known content: the
tile at column x, row y is solid colour (x + y) & 15.
"""
import sys

def main():
    out = sys.argv[1]
    gg = out.lower().endswith(".gg")
    rom = bytearray(0x8000)

    REGS, PAL, TILES, NAMES = 0x0100, 0x0140, 0x0200, 0x0400

    def put(addr, data):
        rom[addr:addr + len(data)] = bytes(data)
        return addr + len(data)

    def set_addr(lo, hi):  # ld a,lo / out (BF),a / ld a,hi / out (BF),a
        return [0x3E, lo, 0xD3, 0xBF, 0x3E, hi, 0xD3, 0xBF]

    pal_bytes = 32 if gg else 16
    code = []
    code += [0x21, REGS & 255, REGS >> 8, 0x06, 22, 0x0E, 0xBF, 0xED, 0xB3]        # VDP registers
    code += set_addr(0x00, 0xC0)                                                    # colour RAM
    code += [0x21, PAL & 255, PAL >> 8, 0x06, pal_bytes, 0x0E, 0xBE, 0xED, 0xB3]
    code += set_addr(0x00, 0x40)                                                    # tiles at 0000
    code += [0x21, TILES & 255, TILES >> 8, 0x06, 0x00, 0xED, 0xB3, 0xED, 0xB3]
    code += set_addr(0x00, 0x78)                                                    # name table at 3800
    code += [0x21, NAMES & 255, NAMES >> 8, 0x06, 0x00] + [0xED, 0xB3] * 6
    code += set_addr(0x00, 0x7F) + [0x3E, 0xD0, 0xD3, 0xBE]                         # no sprites
    code += [0x3E, 0x8E, 0xD3, 0x7F, 0x3E, 0x0F, 0xD3, 0x7F, 0x3E, 0x90, 0xD3, 0x7F]  # 440 Hz, full volume
    code += [0x3E, 0xC0, 0xD3, 0xBF, 0x3E, 0x81, 0xD3, 0xBF]                        # display on
    code += [0x18, 0xFE]                                                            # jr $

    put(0x0000, [0xF3, 0xED, 0x56, 0x31, 0xF0, 0xDF, 0xC3, 0x80, 0x00])  # di / im 1 / ld sp / jp 0080
    put(0x0038, [0xED, 0x4D])                                            # reti
    put(0x0066, [0xED, 0x45])                                            # retn
    assert put(0x0080, code) <= REGS

    # Mode 4, display off; name table 3800, sprite table 3F00, border colour 0
    regs = [0x06, 0x80, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0xFF]
    put(REGS, [b for r, v in enumerate(regs) for b in (v, 0x80 | r)])

    # 16 colours: black, then a wheel
    wheel = [(0, 0, 0), (15, 0, 0), (15, 6, 0), (15, 11, 0), (15, 15, 0), (8, 15, 0), (0, 15, 0), (0, 15, 8),
             (0, 15, 15), (0, 8, 15), (0, 0, 15), (8, 0, 15), (15, 0, 15), (15, 0, 8), (8, 8, 8), (15, 15, 15)]
    pal = []
    for r, g, b in wheel:
        if gg:
            pal += [(g << 4) | r, b]               # 12 bits, low byte first
        else:
            pal += [(b >> 2) << 4 | (g >> 2) << 2 | (r >> 2)]
    put(PAL, pal)

    # Tile n is solid colour n: four bit planes a row
    tiles = []
    for n in range(16):
        tiles += [0xFF if n & (1 << plane) else 0x00 for plane in range(4)] * 8
    put(TILES, tiles)

    names = []
    for y in range(24):
        for x in range(32):
            names += [(x + y) & 15, 0x00]
    assert len(names) == 1536
    put(NAMES, names)

    # The header a Master System BIOS looks for; emulators go by the file name
    put(0x7FF0, b"TMR SEGA")
    rom[0x7FFF] = 0x7C if gg else 0x4C  # region (Game Gear international / SMS export), 32 KB
    open(out, "wb").write(rom)

if __name__ == "__main__":
    main()
