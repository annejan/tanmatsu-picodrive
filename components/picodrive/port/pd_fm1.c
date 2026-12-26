// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// A second YM2612, for the other core.
//
// PicoDrive's FM chip is one global (`ym2612`), and the emulator's own core
// reads and writes parts of it between the chip's calls: the address latch,
// the timers, the status, the DAC. A second task that renders from the same
// chip would race with those. So the other core gets a chip of its own:
// PicoDrive's ym2612.c compiled once more under other names. Nothing in the
// submodule changes. This file is PicoDrive's code under its licence
// (LICENSE) with the lines below around it.
//
// pd_fm.c feeds this chip the register writes and the lengths to render.

#define ym2612               fm1_ym2612
#define ym_tl_tab            fm1_ym_tl_tab
#define ym_tl_tab2           fm1_ym_tl_tab2
#define YM2612GetRegs        fm1_YM2612GetRegs
#define YM2612Init_          fm1_YM2612Init_
#define YM2612PicoStateLoad_ fm1_YM2612PicoStateLoad_
#define YM2612PicoStateLoad2 fm1_YM2612PicoStateLoad2
#define YM2612PicoStateLoad3 fm1_YM2612PicoStateLoad3
#define YM2612PicoStateSave2 fm1_YM2612PicoStateSave2
#define YM2612PicoStateSave3 fm1_YM2612PicoStateSave3
#define YM2612ResetChip_     fm1_YM2612ResetChip_
#define YM2612UpdateOne_     fm1_YM2612UpdateOne_
#define YM2612Write_         fm1_YM2612Write_

#include <pico/sound/ym2612.c>

#undef ym2612
extern YM2612 ym2612;  // the emulator's own

#include "pd_fm.h"

void pd_fm1_init(int clock, int rate, int flags) {
    fm1_YM2612Init_(clock, rate, flags);
}

void pd_fm1_reset(void) {
    fm1_YM2612ResetChip_();
}

void pd_fm1_write(unsigned addr, unsigned value) {
    fm1_YM2612Write_((addr & 0x100) ? 2 : 0, addr & 0xff);
    fm1_YM2612Write_((addr & 0x100) ? 3 : 1, value);
}

void pd_fm1_render(int32_t* buffer, int length, bool dac_enabled) {
    // The emulator's core keeps the DAC switch (register 0x2b never reaches
    // the chip's write function); channel 6 is silent while it is on.
    fm1_ym2612.dacen = dac_enabled ? 0x80 : 0;
    fm1_YM2612UpdateOne_((s32*)buffer, length, 1, 1);
}

// The sound state of this chip into the emulator's own, for a save state.
// What the emulator's core keeps itself stays: latch, timers, status,
// registers, DAC.
void pd_fm1_to_main(void) {
    static YM2612 keep;
    keep           = ym2612;
    ym2612         = fm1_ym2612;
    ym2612.OPN.ST  = keep.OPN.ST;
    ym2612.addr_A1 = keep.addr_A1;
    ym2612.dacen   = keep.dacen;
    ym2612.dacout  = keep.dacout;
    memcpy(ym2612.REGS, keep.REGS, sizeof(ym2612.REGS));
}

// The emulator's own chip into this one, after a state was loaded
void pd_fm1_from_main(void) {
    fm1_ym2612 = ym2612;
}
