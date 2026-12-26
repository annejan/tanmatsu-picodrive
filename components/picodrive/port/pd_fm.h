// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The YM2612 on the other core. See pd_fm.c.
#pragma once

#include <stdbool.h>
#include <stdint.h>

// pd_fm1.c: the second chip
void pd_fm1_init(int clock, int rate, int flags);
void pd_fm1_reset(void);
void pd_fm1_write(unsigned addr, unsigned value);
void pd_fm1_render(int32_t* buffer, int length, bool dac_enabled);
void pd_fm1_to_main(void);
void pd_fm1_from_main(void);

// pd_fm.c: the hand-over. `out` gets every frame's finished sound, on the
// worker's task.
// `mix` adds a frame of FM (32 bits) to the other sound (16 bits), the way
// PicoDrive's mixer does.
typedef void (*pd_fm_out_t)(const int16_t* samples, int frames);
typedef void (*pd_fm_mix_t)(int16_t* dest, int32_t* fm, int frames);
bool pd_fm_start(pd_fm_out_t out, pd_fm_mix_t mix, uint32_t (*clock)(void));

// From the emulator's task, in the order the chip would have seen them
void pd_fm_write(unsigned addr, unsigned value);
void pd_fm_render(int length, bool dac_enabled);
// The frame's sound without FM and not yet mixed (interleaved stereo): the
// worker mixes it with the FM and passes it on. Waits while the worker is two frames behind.
void pd_fm_submit(const int16_t* samples, int frames);
// Waits until the worker has nothing left to do
void pd_fm_drain(void);
// Forgets the writes of the frame that is being made
void pd_fm_forget(void);

// Clock ticks the worker spent rendering, since the start (it wraps)
uint32_t pd_fm_work_total(void);
uint32_t pd_fm_dropped(void);  // writes lost to a full list, since the start
