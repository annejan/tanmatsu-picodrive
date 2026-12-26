// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// In place of the 68000 core (cpu/fame/famec.c, 287 KB of code) in a build
// for the Master System and the Game Gear only (make MD=0): the badge's
// AppFS did not have room for the whole app during the tests. The core
// still calls these when it starts; no Mega Drive ROM is loaded
// (pd_core_load() refuses them), so none of them ever has to do anything.

#include <cpu/fame/fame.h>

void fm68k_init(void) {}

int fm68k_reset(M68K_CONTEXT* ctx) {
    (void)ctx;
    return 0;
}

int fm68k_emulate(M68K_CONTEXT* ctx, int n, fm68k_call_reason reason) {
    (void)ctx;
    (void)reason;
    return n;
}

int fm68k_would_interrupt(M68K_CONTEXT* ctx) {
    (void)ctx;
    return 0;
}

u32 fm68k_get_pc(const M68K_CONTEXT* ctx) {
    (void)ctx;
    return 0;
}

int fm68k_idle_install(void) {
    return 0;
}

int fm68k_idle_remove(void) {
    return 0;
}
