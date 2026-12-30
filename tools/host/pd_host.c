// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Host test of the port's core glue: runs a ROM for N frames through
// pd_core.c, the way the badge does, and writes a picture and a hash of it.
//   pd_host rom frames [shot.ppm] [draw-one-in-k] [rate] [state-file] [pads]
// "-" skips an argument. pads is the badge test's script, frame:mask:frames
// with commas between (mask in hex, PD_* bits); without it Start is pressed
// now and then.
// Environment: PD_FM1=1 runs the YM2612 on a second thread (pd_fm.c);
// PD_FAST=1 uses the fast renderer; PD_SND=file writes the sound (stereo, 16 bits, the rate given).
// PD_MEM=1 saves and loads the state through memory (pd_core_state_to_memory());
// PD_REGION=n is pd_core_region(n).
// PD_STEPS=1 reads the ROM as the badge does, with a sign of life at each
// 256 KB (pd_core_on_load()), and says how many came.
// PD_SRAM=file reads the battery RAM from that file before the first frame and
// writes it after the last (the badge's safefile.c is not in this build).
// PD_CSV=file writes a line a frame: frame, host instructions of this thread
// (perf counter; 0 where the kernel refuses), hash of the picture.
// PD_SHOTS=prefix:n writes prefix<frame>.ppm every n frames.
// With a state file: saves a state at the half, runs on, loads it and checks
// that the same frames give the same picture again.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <linux/perf_event.h>
#include "pd_core.h"

static int  perf_fd = -1;
static void perf_open(void) {
    struct perf_event_attr a = {0};
    a.type           = PERF_TYPE_HARDWARE;
    a.size           = sizeof a;
    a.config         = PERF_COUNT_HW_INSTRUCTIONS;
    a.exclude_kernel = 1;
    a.exclude_hv     = 1;
    perf_fd          = (int)syscall(SYS_perf_event_open, &a, 0, -1, -1, 0);
}
static uint64_t perf_read(void) {
    uint64_t v = 0;
    if (perf_fd >= 0 && read(perf_fd, &v, sizeof v) != sizeof v) v = 0;
    return v;
}

static long  sound_frames;
static long  sound_energy;
static FILE* sound_file;
static void  sound(const int16_t* s, int frames) {
    if (sound_file) fwrite(s, 4, (size_t)frames, sound_file);
    sound_frames += frames;
    for (int i = 0; i < frames * 2; i++) sound_energy += s[i] < 0 ? -s[i] : s[i];
}

static uint32_t now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec);
}

static const char* pad_script;
static uint32_t pad_at(int frame) {
    if (pad_script == NULL) return (frame % 400) < 4 ? PD_START : 0;
    uint32_t bits = 0;
    for (const char* p = pad_script; *p;) {
        unsigned f = 0, m = 0, l = 0;
        int used = 0;
        if (sscanf(p, "%u:%x:%u%n", &f, &m, &l, &used) < 3) break;
        if ((unsigned)frame >= f && (unsigned)frame < f + l) bits |= m;
        p += used;
        if (*p == ',') p++;
    }
    return bits;
}

static uint64_t hash_pic(const uint16_t* pic) {
    int x, y, w, h;
    pd_core_geometry(&x, &y, &w, &h);
    uint64_t v = 1469598103934665603ull;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) v = (v ^ pic[(y + j) * PD_PIC_W + x + i]) * 1099511628211ull;
    return v;
}

static void write_ppm(const char* file, const uint16_t* pic) {
    int x, y, w, h;
    pd_core_geometry(&x, &y, &w, &h);
    FILE* f = fopen(file, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const uint16_t p = pic[(y + j) * PD_PIC_W + x + i];
            const uint8_t rgb[3] = {(p >> 11) << 3, ((p >> 5) & 63) << 2, (p & 31) << 3};
            fwrite(rgb, 1, 3, f);
        }
    fclose(f);
}

// The state by way of memory: the file is then written and read here
static bool state_io(const char* path, bool save) {
    if (getenv("PD_MEM") == NULL) return pd_core_state(path, save);
    static uint8_t buf[PD_STATE_MAX];
    if (save) {
        const size_t n = pd_core_state_to_memory(buf, sizeof(buf));
        FILE*        f = fopen(path, "wb");
        if (n == 0 || f == NULL) return false;
        fwrite(buf, 1, n, f);
        fclose(f);
        fprintf(stderr, "state: %zu bytes\n", n);
        return true;
    }
    FILE* f = fopen(path, "rb");
    if (f == NULL) return false;
    const size_t n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    return pd_core_state_from_memory(buf, n);
}

static int load_steps;

static void load_step(void) {
    load_steps++;
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const int   frames = atoi(argv[2]);
    const char* shot   = argc > 3 && argv[3][0] != '-' ? argv[3] : NULL;
    const int   k      = argc > 4 ? atoi(argv[4]) : 1;
    const int   rate   = argc > 5 ? atoi(argv[5]) : 32000;
    const char* state  = argc > 6 && argv[6][0] != '-' ? argv[6] : NULL;
    pad_script         = argc > 7 ? argv[7] : NULL;
    static uint16_t pics[2][PD_PIC_W * PD_PIC_H];

    if (getenv("PD_SND")) sound_file = fopen(getenv("PD_SND"), "wb");
    pd_core_set_clock(now_ns);
    pd_core_time_parts(true);
    pd_core_fm_other_core(getenv("PD_FM1") != NULL);
    pd_core_fast_renderer(getenv("PD_FAST") != NULL);
    if (getenv("PD_REGION")) pd_core_region(atoi(getenv("PD_REGION")));
    pd_core_init(rate, sound);
    if (getenv("PD_STEPS")) pd_core_on_load(load_step);
    const char* err = pd_core_load(argv[1]);
    if (err) {
        fprintf(stderr, "%s\n", err);
        return 1;
    }
    if (getenv("PD_STEPS")) printf("load: %d signs of life\n", load_steps);
    if (getenv("PD_SRAM")) {
        size_t   n;
        uint8_t* d = pd_core_sram(&n);
        FILE*    f = fopen(getenv("PD_SRAM"), "rb");
        if (d && f) fread(d, 1, n, f);
        if (f) fclose(f);
    }
    uint32_t num, den;
    pd_core_fps(&num, &den);
    uint64_t at_half = 0;
    uint64_t total   = 0;
    FILE*    csv     = getenv("PD_CSV") ? fopen(getenv("PD_CSV"), "w") : NULL;
    char     shots[200] = "";
    int      shot_every = 0;
    if (getenv("PD_SHOTS") && strrchr(getenv("PD_SHOTS"), ':')) {
        snprintf(shots, sizeof shots, "%s", getenv("PD_SHOTS"));
        char* c    = strrchr(shots, ':');
        shot_every = atoi(c + 1);
        *c         = 0;
    }
    if (csv) perf_open();
    for (int i = 0; i < frames; i++) {
        pd_core_set_pad(0, pad_at(i));
        if (state && i == frames / 2) {
            if (!state_io(state, true)) fprintf(stderr, "state save failed\n");
        }
        const uint64_t before = csv ? perf_read() : 0;
        pd_core_frame((i % k) == 0 || i == frames - 1 ? pics[i & 1] : NULL);
        total += pd_core_frame_time();
        if (csv) {
            const uint64_t n = perf_read() - before;
            fprintf(csv, "%d,%llu,%016llx\n", i, (unsigned long long)n, (unsigned long long)hash_pic(pics[i & 1]));
        }
        if (shot_every > 0 && i > 0 && (i % shot_every) == 0) {
            char name[260];
            snprintf(name, sizeof name, "%s%06d.ppm", shots, i);
            write_ppm(name, pics[i & 1]);
        }
        if (state && i == frames / 2 + 60) at_half = hash_pic(pics[i & 1]);
    }
    if (csv) fclose(csv);
    const uint16_t* last = pics[(frames - 1) & 1];
    int x, y, w, h;
    pd_core_geometry(&x, &y, &w, &h);
    pd_core_times_t t;
    pd_core_take_times(&t);
    size_t sram;
    pd_core_sram(&sram);
    printf("system %d %s %ux%u at +%d+%d, %u/%u fps, hash %016llx, sound %.1f frames a frame (energy %ld), sram %zu\n",
           (int)pd_core_system(), pd_core_pal() ? "PAL" : "NTSC", w, h, x, y, num, den, (unsigned long long)hash_pic(last),
           (double)sound_frames / frames, sound_energy / (sound_frames ? sound_frames : 1), sram);
    printf("host us a frame: total %.1f, 68000 %.1f, Z80 %.1f, video %.1f, FM %.1f%s, PSG %.1f\n", total / 1e3 / frames,
           t.m68k / 1e3 / frames, t.z80 / 1e3 / frames, t.video / 1e3 / frames, t.fm / 1e3 / frames,
           pd_core_fm_on_other_core() ? " (other thread)" : "", t.psg / 1e3 / frames);
    if (getenv("PD_SRAM")) {
        size_t   n;
        uint8_t* d = pd_core_sram(&n);
        FILE*    f = d ? fopen(getenv("PD_SRAM"), "wb") : NULL;
        if (f) {
            fwrite(d, 1, n, f);
            fclose(f);
            printf("battery RAM: bytes %u %u, changed %d\n", d[0], d[1], (int)pd_core_sram_changed());
        }
    }
    if (shot) write_ppm(shot, last);
    if (state) {
        // Back to the half, the same 60 frames again: the same picture
        if (!state_io(state, false)) {
            fprintf(stderr, "state load failed\n");
            return 1;
        }
        for (int i = frames / 2; i <= frames / 2 + 60; i++) {
            pd_core_set_pad(0, pad_at(i));
            pd_core_frame((i % k) == 0 || i == frames / 2 + 60 ? pics[i & 1] : NULL);
        }
        const uint64_t again = hash_pic(pics[(frames / 2 + 60) & 1]);
        printf("state: %s (%016llx, %016llx)\n", again == at_half ? "same picture after load" : "DIFFERENT picture after load",
               (unsigned long long)at_half, (unsigned long long)again);
    }
    pd_core_unload();  // waits for the sound of the last frames
    if (sound_file) fclose(sound_file);
    return 0;
}
