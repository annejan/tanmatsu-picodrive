#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""Test ROMs for battery RAM: each start adds one to a byte of the cartridge's
RAM and then stands still. Run, stop, run again: the byte counts the starts,
when the RAM came back from the card.

    make_sramrom.py out-folder     writes tpk-sram.md and tpk-sram.sms

Mega Drive: the byte at 0x200001 (the second byte of the save file).
Master System: the byte at 0x8000 of the cartridge RAM (the first byte).
"""
import struct
import sys


def megadrive():
    rom = bytearray(0x10000)
    halt = 0x220
    for v in range(64):
        struct.pack_into(">I", rom, v * 4, halt)
    struct.pack_into(">II", rom, 0, 0x00FFFE00, 0x200)  # stack, start
    rom[0x100:0x110] = b"SEGA MEGA DRIVE "
    rom[0x110:0x120] = b"(C)TPK 2026.DEC "
    rom[0x120:0x150] = b"BATTERY RAM TEST".ljust(48)
    rom[0x150:0x180] = b"BATTERY RAM TEST".ljust(48)
    rom[0x180:0x18E] = b"GM 00000000-00"
    rom[0x190:0x1A0] = b"J".ljust(16)
    struct.pack_into(">IIII", rom, 0x1A0, 0, len(rom) - 1, 0x00FF0000, 0x00FFFFFF)
    rom[0x1B0:0x1B4] = b"RA\xF8\x20"  # battery RAM, 8 bits, odd addresses
    struct.pack_into(">II", rom, 0x1B4, 0x00200001, 0x002003FF)
    rom[0x1F0:0x200] = b"JUE".ljust(16)
    code = bytes.fromhex(
        "13FC 0001 00A1 30F1"  # move.b #1,$A130F1   the RAM in place of the ROM
        "5239 0020 0001"       # addq.b #1,$200001
        "13FC 0000 00A1 30F1"  # move.b #0,$A130F1
        "4EF9 0000 0220"       # jmp $220
    )
    rom[0x200:0x200 + len(code)] = code
    rom[halt:halt + 2] = bytes.fromhex("60FE")  # bra.s itself
    return bytes(rom)


def mastersystem():
    rom = bytearray(0x8000)
    code = bytes.fromhex(
        "F3"        # di
        "31 F0 DF"  # ld sp,$DFF0
        "3E 08"     # ld a,$08        cartridge RAM at $8000
        "32 FC FF"  # ld ($FFFC),a
        "21 00 80"  # ld hl,$8000
        "34"        # inc (hl)
        "3E 00"     # ld a,$00
        "32 FC FF"  # ld ($FFFC),a
        "18 FE"     # jr itself
    )
    rom[0:len(code)] = code
    rom[0x66:0x68] = bytes.fromhex("ED45")  # retn, for the Pause button
    rom[0x7FF0:0x7FF8] = b"TMR SEGA"
    rom[0x7FFF] = 0x4C  # export Master System, 32 KB
    return bytes(rom)


if __name__ == "__main__":
    out = sys.argv[1]
    open(f"{out}/tpk-sram.md", "wb").write(megadrive())
    open(f"{out}/tpk-sram.sms", "wb").write(mastersystem())
