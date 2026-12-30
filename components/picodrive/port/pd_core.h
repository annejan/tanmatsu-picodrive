// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The badge's side of PicoDrive, without anything of the badge in it: the
// same file runs in the host test (tools/host). It gives PicoDrive the
// platform functions it asks for and wraps load, frame, pad, save and state.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The picture PicoDrive draws into: 320 pixels a line, 240 lines, RGB565.
// The part to show is in pd_core_geometry().
#define PD_PIC_W 320
#define PD_PIC_H 240

// Pad bits, as PicoDrive wants them: MXYZ SACB RLDU.
#define PD_UP    (1u << 0)
#define PD_DOWN  (1u << 1)
#define PD_LEFT  (1u << 2)
#define PD_RIGHT (1u << 3)
#define PD_B     (1u << 4)   // Master System: button 1
#define PD_C     (1u << 5)   // Master System: button 2
#define PD_A     (1u << 6)
#define PD_START (1u << 7)   // Master System: Pause; Game Gear: Start
#define PD_Z     (1u << 8)
#define PD_Y     (1u << 9)
#define PD_X     (1u << 10)
#define PD_MODE  (1u << 11)

typedef enum {
    PD_SYSTEM_NONE = 0,
    PD_SYSTEM_MD,   // Mega Drive / Genesis
    PD_SYSTEM_SMS,  // Master System (and SG-1000)
    PD_SYSTEM_GG,   // Game Gear
    PD_SYSTEM_OTHER // Sega CD, 32X, Pico: not supported by this port
} pd_system_t;

// Called by the core once per emulated frame with that frame's sound:
// interleaved stereo, `frames` stereo frames at the rate of pd_core_init().
typedef void (*pd_sound_cb_t)(const int16_t* samples, int frames);

// Once. `rate` is the sound rate in Hz.
void pd_core_init(int rate, pd_sound_cb_t sound);

// Loads a ROM file (.md .bin .gen .smd .sms .gg .sg, or one of them in a
// .zip). NULL when it runs, else a text for the user.
const char* pd_core_load(const char* path);

// While pd_core_load() reads the ROM: `step` after each 256 KB, a sign of
// life for whoever watches the app. NULL: the ROM is read in one piece.
void pd_core_on_load(void (*step)(void));
void        pd_core_unload(void);

pd_system_t pd_core_system(void);
bool        pd_core_pal(void);         // 50 Hz machine
// The frame rate as a fraction: frames a second = num / den.
void        pd_core_fps(uint32_t* num, uint32_t* den);

// Changes the sound rate after the load (the codec's measured rate).
void pd_core_set_rate(int rate);

// Six-button pad on port 0 and 1 (Mega Drive only).
void pd_core_six_buttons(bool on);

// The renderer that draws a whole frame in one pass (Mega Drive only):
// faster, wrong in games that change the picture in the middle of a frame,
// and without shadow and highlight.
void pd_core_fast_renderer(bool on);

void pd_core_set_pad(int port, uint32_t bits);

// Runs one frame. `pic` is a PD_PIC_W x PD_PIC_H RGB565 picture to draw
// into, or NULL to run the frame without drawing it.
void pd_core_frame(uint16_t* pic);

// The part of the picture that the last drawn frame filled.
void pd_core_geometry(int* x, int* y, int* w, int* h);

void pd_core_reset(void);

// Battery RAM. pd_core_sram() gives the bytes (NULL when the cartridge has
// none); pd_core_sram_changed() is true once after the game wrote to it.
uint8_t* pd_core_sram(size_t* size);
bool     pd_core_sram_changed(void);

// Save state to and from a file. True when it worked.
bool pd_core_state(const char* path, bool save);

// The same state in memory, so that the card is not in the frame: the bytes
// are those of the file. To memory: the size, or 0 when it failed or did
// not fit in `cap` (PD_STATE_MAX is enough for the three systems).
#define PD_STATE_MAX (512 * 1024)
size_t pd_core_state_to_memory(uint8_t* data, size_t cap);
bool   pd_core_state_from_memory(const uint8_t* data, size_t size);

// The machine's region, for the next pd_core_load(): 0 as the game asks
// (America, then Europe, then Japan), 1 America (60 Hz), 2 Europe (50 Hz),
// 3 Japan (60 Hz).
void pd_core_region(int region);

// The YM2612 on the other core, one frame behind (pd_fm.c). Takes effect
// at the next pd_core_load(). The sound callback then runs on the worker's
// task for a Mega Drive game.
void pd_core_fm_other_core(bool on);
bool pd_core_fm_on_other_core(void);
// Waits until the other core has passed on the sound of every frame so far:
// after it the sound callback is not running.
void pd_core_sound_drain(void);

// A clock for the times below: ticks of any length, may wrap (only
// differences shorter than one wrap are taken).
void pd_core_set_clock(uint32_t (*now)(void));

// Ticks the last pd_core_frame() took, without the time the sound callback
// (or the hand-over to the other core) waited.
uint32_t pd_core_frame_time(void);

// Ticks per part since the last call, when pd_core_time_parts(true): the
// timing costs time itself. With the YM2612 on the other core, fm is the
// worker's time and is not part of the frame's.
typedef struct {
    uint64_t m68k;   // 68000, with its bus handlers
    uint64_t z80;    // Z80, with its bus handlers
    uint64_t video;  // line renderer
    uint64_t fm;     // YM2612
    uint64_t psg;    // SN76496
} pd_core_times_t;
void pd_core_time_parts(bool on);
void pd_core_take_times(pd_core_times_t* out);

#ifdef __cplusplus
}
#endif
