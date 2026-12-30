// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// See pd_core.h. This file includes PicoDrive's headers, so the binary that
// holds it is under PicoDrive's licence terms as well (LICENSE).

#include "pd_core.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <pico/pico_int.h>
#include <pico/sound/ym2612.h>
#include <pico/state.h>

#include "pd_fm.h"

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "esp_log.h"
#endif

// ---- What PicoDrive asks of its platform ----------------------------------

void lprintf(const char* fmt, ...) {
    char    line[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    size_t n = strlen(line);
    while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) {
        line[--n] = '\0';
    }
#ifdef ESP_PLATFORM
    ESP_LOGI("pico", "%s", line);
#else
    fprintf(stderr, "pico: %s\n", line);
#endif
}

// The cartridge and the other large blocks: PSRAM on the badge.
static void* big_alloc(size_t size) {
#ifdef ESP_PLATFORM
    void* p = heap_caps_calloc(1, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p == NULL) {
        ESP_LOGE("pico", "No memory for %u bytes: PSRAM %u free", (unsigned)size,
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    }
    return p;
#else
    return calloc(1, size);
#endif
}

void* plat_mmap(unsigned long addr, size_t size, int need_exec, int is_fixed) {
    (void)addr;
    (void)need_exec;
    (void)is_fixed;
    return big_alloc(size);
}

void* plat_mremap(void* ptr, size_t oldsize, size_t newsize) {
    if (newsize <= oldsize) {
        return ptr;
    }
    void* p = big_alloc(newsize);
    if (p != NULL) {
        memcpy(p, ptr, oldsize);
        free(ptr);
    }
    return p;
}

void plat_munmap(void* ptr, size_t size) {
    (void)size;
    free(ptr);
}

void* plat_mem_get_for_drc(size_t size) {
    (void)size;
    return NULL;
}
int plat_mem_set_exec(void* ptr, size_t size) {
    (void)ptr;
    (void)size;
    return -1;
}
void cache_flush_d_inval_i(void* start, void* end) {
    (void)start;
    (void)end;
}
void emu_32x_startup(void) {}

static uint16_t* cur_pic;
static int       geo_x, geo_y, geo_w = PD_PIC_W, geo_h = 224;

void emu_video_mode_change(int start_line, int line_count, int start_col, int col_count) {
    geo_x = start_col;  // 0 with POPT_DIS_32C_BORDER, which pd_core_init() sets
    geo_y = start_line;
    geo_w = col_count;
    geo_h = line_count;
    if (geo_x < 0) geo_x = 0;
    if (geo_x + geo_w > PD_PIC_W) geo_w = PD_PIC_W - geo_x;
    if (geo_y < 0) geo_y = 0;
    if (geo_y + geo_h > PD_PIC_H) geo_h = PD_PIC_H - geo_y;
    Pico.m.dirtyPal = 1;
}

// ---- Times ----------------------------------------------------------------

static uint32_t (*clock_now)(void);
static bool     time_parts;
static uint32_t out_wait;    // in the sound output, of the frame that runs
static uint32_t frame_time;  // the last frame, without the sound output

void pd_core_set_clock(uint32_t (*now)(void)) {
    clock_now = now;
}

void pd_core_time_parts(bool on) {
    time_parts = on && clock_now != NULL;
}

uint32_t pd_core_frame_time(void) {
    return frame_time;
}

// ---- Sound ----------------------------------------------------------------

static pd_sound_cb_t sound_cb;
static int16_t       sound_buf[2 * (54000 / 50 + 16)];  // one PAL frame at the highest rate
static bool          fm_wanted;  // the YM2612 on the other core, when there is one
static bool          fm_other;   // ... and its worker runs
static pd_system_t   machine;

static void write_sound(int bytes) {
    const uint32_t t0 = clock_now != NULL ? clock_now() : 0;
    if (fm_other && machine == PD_SYSTEM_MD) {
        pd_fm_submit(PicoIn.sndOut, bytes / 4);
    } else if (sound_cb != NULL) {
        sound_cb(PicoIn.sndOut, bytes / 4);
    }
    if (clock_now != NULL) {
        out_wait += clock_now() - t0;
    }
}

void pd_core_fm_other_core(bool on) {
    fm_wanted = on;
}

bool pd_core_fm_on_other_core(void) {
    return fm_other && machine == PD_SYSTEM_MD;
}

void pd_core_sound_drain(void) {
    if (fm_other) {
        pd_fm_drain();
    }
}

// The parts are timed with the linker's --wrap on their entry functions
// (wraps.txt). A part that runs inside another, such as a renderer flush
// that a 68000 write to the VDP starts, counts for itself and not for its
// caller.
enum { T_M68K, T_Z80, T_VIDEO, T_FM, T_PSG, T_PARTS };
static uint64_t part_time[T_PARTS];
static uint32_t child_time;  // time of the timed calls inside the current one

#define TIMED(part, call)                               \
    do {                                                \
        if (!time_parts) {                              \
            call;                                       \
            break;                                      \
        }                                               \
        const uint32_t outer = child_time;              \
        child_time           = 0;                       \
        const uint32_t t0    = clock_now();             \
        call;                                           \
        const uint32_t dt    = clock_now() - t0;        \
        part_time[part]     += dt - child_time;         \
        child_time           = outer + dt;              \
    } while (0)

// The YM2612. With the chip on the other core (pd_fm.c) the emulator's own
// chip still gets every write, which keeps its registers, its timers and its
// status right, but it renders nothing: the write and the length go on the
// frame's list.
int __real_YM2612UpdateOne_(s32* buffer, int length, int stereo, int is_buf_empty);
int __wrap_YM2612UpdateOne_(s32* buffer, int length, int stereo, int is_buf_empty) {
    if (fm_other) {
        if (is_buf_empty) {
            memset(buffer, 0, (size_t)(length << stereo) * sizeof(s32));
        }
        pd_fm_render(length, ym2612.dacen != 0);
        return 0;
    }
    int r;
    TIMED(T_FM, r = __real_YM2612UpdateOne_(buffer, length, stereo, is_buf_empty));
    return r;
}

int __real_YM2612Write_(unsigned int a, unsigned int v);
int __wrap_YM2612Write_(unsigned int a, unsigned int v) {
    if (fm_other && (a & 1)) {
        pd_fm_write(ym2612.OPN.ST.address | ((unsigned)ym2612.addr_A1 << 8), v);
    }
    return __real_YM2612Write_(a, v);
}

// PicoDrive's mixer adds the 32-bit FM to the 16-bit PSG and DAC, filters
// and limits. With the FM on the other core it runs there, on all three.
void __real_mix_32_to_16_stereo(s16* dest, s32* src, int count);
void __wrap_mix_32_to_16_stereo(s16* dest, s32* src, int count) {
    if (fm_other && machine == PD_SYSTEM_MD) {
        return;
    }
    __real_mix_32_to_16_stereo(dest, src, count);
}

static void fm_mix(int16_t* dest, int32_t* fm, int frames) {
    __real_mix_32_to_16_stereo(dest, (s32*)fm, frames);
}

void __real_YM2612Init_(int clock, int rate, int flags);
void __wrap_YM2612Init_(int clock, int rate, int flags) {
    __real_YM2612Init_(clock, rate, flags);
    if (fm_other) {
        pd_fm_drain();
        pd_fm_forget();
        pd_fm1_init(clock, rate, flags);
    }
}

void __real_YM2612ResetChip_(void);
void __wrap_YM2612ResetChip_(void) {
    __real_YM2612ResetChip_();
    if (fm_other) {
        pd_fm_drain();
        pd_fm_forget();
        pd_fm1_reset();
    }
}

void __real_SN76496Update(short* buffer, int length, int stereo);
void __wrap_SN76496Update(short* buffer, int length, int stereo) {
    TIMED(T_PSG, __real_SN76496Update(buffer, length, stereo));
}

void __real_PicoDrawSync(int to, int blank_last_line, int limit_sprites);
void __wrap_PicoDrawSync(int to, int blank_last_line, int limit_sprites) {
    TIMED(T_VIDEO, __real_PicoDrawSync(to, blank_last_line, limit_sprites));
}

void __real_PicoFrameFull(void);  // the fast renderer
void __wrap_PicoFrameFull(void) {
    TIMED(T_VIDEO, __real_PicoFrameFull());
}

void __real_PicoLineSMS(int line);
void __wrap_PicoLineSMS(int line) {
    TIMED(T_VIDEO, __real_PicoLineSMS(line));
}

int __real_fm68k_emulate(void* ctx, int cycles, int reason);
int __wrap_fm68k_emulate(void* ctx, int cycles, int reason) {
    int r;
    TIMED(T_M68K, r = __real_fm68k_emulate(ctx, cycles, reason));
    return r;
}

int __real_Cz80_Exec(void* cpu, int cycles);
int __wrap_Cz80_Exec(void* cpu, int cycles) {
    int r;
    TIMED(T_Z80, r = __real_Cz80_Exec(cpu, cycles));
    return r;
}

void pd_core_take_times(pd_core_times_t* out) {
    static uint32_t fm_work_seen;
    out->m68k  = part_time[T_M68K];
    out->z80   = part_time[T_Z80];
    out->video = part_time[T_VIDEO];
    out->fm    = part_time[T_FM];
    out->psg   = part_time[T_PSG];
    if (fm_other) {
        const uint32_t work = pd_fm_work_total();
        out->fm            += work - fm_work_seen;
        fm_work_seen        = work;
    }
    memset(part_time, 0, sizeof(part_time));
}

// ---- The machine ----------------------------------------------------------

static bool loaded;
static bool fast_renderer;

void pd_core_init(int rate, pd_sound_cb_t sound) {
    sound_cb   = sound;
    PicoIn.opt = POPT_EN_STEREO | POPT_EN_FM | POPT_EN_PSG | POPT_EN_Z80 | POPT_EN_GG_LCD | POPT_ACC_SPRITES |
                 POPT_DIS_32C_BORDER | POPT_EN_YM2413;
    PicoIn.sndRate      = rate;
    PicoIn.autoRgnOrder = 0x184;  // US, EU, JP
    PicoInit();
}

// The sound output for the worker's task
static void fm_out(const int16_t* samples, int frames) {
    if (sound_cb != NULL) {
        sound_cb(samples, frames);
    }
}

// The fast renderer draws a whole Mega Drive frame in one pass, as 8-bit
// colour numbers into PicoDrive's own picture (328 a line, 8 to the left of
// the picture); pd_core_frame() then turns them into RGB565.
static bool fast_active(void) {
    return fast_renderer && machine == PD_SYSTEM_MD;
}

static void apply_renderer(void) {
    PicoIn.opt &= ~(POPT_ALT_RENDERER | POPT_EN_SOFTSCALE);
    if (fast_active()) {
        PicoIn.opt |= POPT_ALT_RENDERER;
        PicoDrawSetOutFormat(PDF_NONE, 0);
    } else {
        PicoDrawSetOutFormat(PDF_RGB555, 0);
    }
    Pico.m.dirtyPal = 1;
}

void pd_core_fast_renderer(bool on) {
    fast_renderer = on;
    if (loaded) {
        apply_renderer();
    }
}

static void (*load_step)(void);

static void load_progress(int percent) {
    (void)percent;
    load_step();
}

void pd_core_on_load(void (*step)(void)) {
    load_step              = step;
    PicoCartLoadProgressCB = step != NULL ? load_progress : NULL;
}

const char* pd_core_load(const char* path) {
    pd_core_unload();
    // Before the load: the load starts the chips
    fm_other = fm_wanted && pd_fm_start(fm_out, fm_mix, clock_now);
    const enum media_type_e type = PicoLoadMedia(path, NULL, 0, NULL, NULL, NULL, NULL);
    switch (type) {
        case PM_MD_CART:
        case PM_MARK3:
            break;
        case PM_BAD_DETECT:
            return "This file is not a ROM\nthat the emulator knows.";
        case PM_ERROR:
            return "The ROM could not be read.";
        default:
            PicoCartUnload();
            return "Sega CD, 32X and Pico\nare not supported.";
    }
    if (PicoIn.AHW & PAHW_GG) {
        machine = PD_SYSTEM_GG;
    } else if (PicoIn.AHW & PAHW_8BIT) {
        machine = PD_SYSTEM_SMS;
    } else if (PicoIn.AHW == 0) {
#ifdef PD_NO_68K
        PicoCartUnload();
        return "This build has no Mega Drive:\nMaster System and Game Gear only.";
#endif
        machine = PD_SYSTEM_MD;
    } else {
        machine = PD_SYSTEM_OTHER;
        PicoCartUnload();
        return "Sega CD, 32X and Pico\nare not supported.";
    }
    PicoLoopPrepare();
    PicoIn.writeSound = write_sound;
    memset(sound_buf, 0, sizeof(sound_buf));
    PicoIn.sndOut = sound_buf;
    PsndRerate(0);
    apply_renderer();
    loaded = true;
    return NULL;
}

void pd_core_unload(void) {
    if (fm_other) {
        pd_fm_drain();
        pd_fm_forget();
    }
    if (loaded) {
        PicoCartUnload();
        loaded = false;
    }
    machine = PD_SYSTEM_NONE;
}

pd_system_t pd_core_system(void) {
    return machine;
}

bool pd_core_pal(void) {
    return Pico.m.pal != 0;
}

void pd_core_fps(uint32_t* num, uint32_t* den) {
    // The frame rates PicoDrive's sound code uses (pico/sound/sound.c).
    if (Pico.m.pal) {
        *num = 50;
        *den = 1;
    } else {
        *num = 60;
        *den = 1;
    }
}

void pd_core_set_rate(int rate) {
    if (rate != PicoIn.sndRate) {
        PicoIn.sndRate = rate;
        if (loaded) {
            PsndRerate(1);
                }
    }
}

void pd_core_six_buttons(bool on) {
    PicoSetInputDevice(0, on ? PICO_INPUT_PAD_6BTN : PICO_INPUT_PAD_3BTN);
    PicoSetInputDevice(1, on ? PICO_INPUT_PAD_6BTN : PICO_INPUT_PAD_3BTN);
}

void pd_core_set_pad(int port, uint32_t bits) {
    if (port >= 0 && port < 4) {
        PicoIn.pad[port] = (unsigned short)bits;
    }
}

void pd_core_frame(uint16_t* pic) {
    const uint32_t t0 = clock_now != NULL ? clock_now() : 0;
    child_time        = 0;
    out_wait          = 0;
    const bool fast = fast_active();
    if (pic != NULL) {
        cur_pic = pic;
        if (!fast) {
            PicoDrawSetOutBuf(pic, PD_PIC_W * 2);
        }
        PicoIn.skipFrame = 0;
    } else {
        PicoIn.skipFrame = 1;
    }
    PicoFrame();
    PicoIn.skipFrame = 0;
    if (fast && pic != NULL) {
        if (Pico.m.dirtyPal) {
            PicoDrawUpdateHighPal();
        }
        const unsigned short* pal = Pico.est.HighPal;
        const uint32_t        c0  = time_parts ? clock_now() : 0;
        for (int y = 0; y < geo_h; y++) {
            const unsigned char* from = Pico.est.Draw2FB + (geo_y + y) * 328 + 8 + geo_x;
            uint16_t*            to   = pic + (geo_y + y) * PD_PIC_W + geo_x;
            for (int x = 0; x < geo_w; x++) {
                to[x] = pal[from[x]];
            }
        }
        if (time_parts) {
            part_time[T_VIDEO] += (uint32_t)(clock_now() - c0);
        }
    }
    if (clock_now != NULL) {
        frame_time = clock_now() - t0 - out_wait;
    }
}

void pd_core_geometry(int* x, int* y, int* w, int* h) {
    *x = geo_x;
    *y = geo_y;
    *w = geo_w;
    *h = geo_h;
}

void pd_core_reset(void) {
    PicoReset();
}

uint8_t* pd_core_sram(size_t* size) {
    *size = 0;
    if (!loaded || Pico.sv.data == NULL) {
        return NULL;
    }
    *size = Pico.sv.size;
    return *size != 0 ? Pico.sv.data : NULL;
}

bool pd_core_sram_changed(void) {
    const bool changed = Pico.sv.changed != 0;
    Pico.sv.changed    = 0;
    return changed;
}

// A state file in memory, for PicoDrive's state code
typedef struct {
    uint8_t* data;
    size_t   size, pos, cap;
    bool     eof, full;
} mem_file_t;

static size_t mem_read(void* p, size_t size, size_t n, void* file) {
    mem_file_t*  m    = file;
    size_t       want = size * n;
    const size_t left = m->pos < m->size ? m->size - m->pos : 0;  // a seek may go past the end
    if (want > left) {
        want   = left;
        m->eof = true;
    }
    memcpy(p, m->data + m->pos, want);
    m->pos += want;
    return size != 0 ? want / size : 0;
}

static size_t mem_write(void* p, size_t size, size_t n, void* file) {
    mem_file_t*  m    = file;
    size_t       want = size * n;
    const size_t room = m->pos < m->cap ? m->cap - m->pos : 0;
    if (want > room) {
        want    = room;
        m->full = true;
    }
    memcpy(m->data + m->pos, p, want);
    m->pos += want;
    if (m->pos > m->size) m->size = m->pos;
    return size != 0 ? want / size : 0;
}

static size_t mem_eof(void* file) {
    return ((mem_file_t*)file)->eof;
}

static int mem_seek(void* file, long offset, int whence) {
    mem_file_t* m   = file;
    long        pos = whence == SEEK_SET ? offset : whence == SEEK_CUR ? (long)m->pos + offset : (long)m->size + offset;
    if (pos < 0) {
        return -1;  // past the end is allowed, as with a file: the next read finds nothing
    }
    m->pos = (size_t)pos;
    m->eof = false;
    return 0;
}

// Before a save: the worker's chip has the sound as it is now
static void state_before(bool save) {
    if (pd_core_fm_on_other_core()) {
        pd_fm_drain();
        if (save) {
            pd_fm1_to_main();
        }
    }
}

static void state_after(bool save) {
    if (!save) {
        if (pd_core_fm_on_other_core()) {
            pd_fm_drain();
            pd_fm_forget();  // the load wrote the registers again
            pd_fm1_from_main();
        }
        Pico.m.dirtyPal = 1;
    }
}

bool pd_core_state(const char* path, bool save) {
    if (!loaded) {
        return false;
    }
    state_before(save);
    const bool ok = PicoState(path, save ? 1 : 0) == 0;
    state_after(save);
    return ok;
}

size_t pd_core_state_to_memory(uint8_t* data, size_t cap) {
    if (!loaded) {
        return 0;
    }
    mem_file_t m = {.data = data, .cap = cap};
    state_before(true);
    const bool ok = PicoStateFP(&m, 1, mem_read, mem_write, mem_eof, mem_seek) == 0;
    return ok && !m.full ? m.size : 0;
}

bool pd_core_state_from_memory(const uint8_t* data, size_t size) {
    if (!loaded) {
        return false;
    }
    mem_file_t m = {.data = (uint8_t*)data, .size = size, .cap = size};
    state_before(false);
    const bool ok = PicoStateFP(&m, 0, mem_read, mem_write, mem_eof, mem_seek) == 0;
    state_after(false);
    return ok;
}

void pd_core_region(int region) {
    // PicoDrive's bits: 1 Japan NTSC, 2 Japan PAL, 4 America, 8 Europe
    static const int bits[] = {0, 4, 8, 1};
    PicoIn.regionOverride   = region >= 0 && region < 4 ? bits[region] : 0;
}
