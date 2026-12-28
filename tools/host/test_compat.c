// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Do the files of a released version still load? tools/host/test_compat.sh
// builds this file twice: with the source of the released version (-DOLD)
// and with the source of this tree. The old program writes a game's state
// and battery RAM and the settings as the app does (the same functions:
// pd_core_state_to_memory(), pd_core_sram(), safefile_write(),
// settings_save()); the new program reads them as the app does.
//
//   save  <rom> <frames> <state> <srm> <more>   run, write both files, run on: the picture's hash
//   load  <rom> <state> <srm> <frames> <more>   read both files, run on: the picture's hash
//   start <rom> <srm>                            read the battery RAM, run 60 frames, write it: its bytes
//   write <settings.txt> <picture> <volume> <region> <six> <two> <fast> [game]
//   read  <settings.txt>                         what the app has after it read the file

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pd_core.h"
#include "safefile.h"
#include "settings.h"

static uint16_t pic[PD_PIC_W * PD_PIC_H];
static uint8_t  state[PD_STATE_MAX];

static void sound(const int16_t* samples, int frames) {
    (void)samples;
    (void)frames;
}

static uint32_t no_clock(void) {
    return 0;
}

// The same buttons at the same frame in every run
static uint32_t pad_at(int frame) {
    static const uint32_t pads[] = {0, PD_START, 0, PD_RIGHT, PD_RIGHT | PD_B, PD_DOWN, PD_A, PD_C | PD_LEFT};
    return pads[(frame / 20) % 8];
}

static void run(int from, int frames) {
    for (int i = from; i < from + frames; i++) {
        pd_core_set_pad(0, pad_at(i));
        pd_core_frame(pic);
    }
}

static unsigned long long hash_pic(void) {
    unsigned long long h = 1469598103934665603ull;
    for (size_t i = 0; i < sizeof(pic) / sizeof(pic[0]); i++) {
        h = (h ^ pic[i]) * 1099511628211ull;
    }
    return h;
}

static void load_rom(const char* path) {
    pd_core_set_clock(no_clock);
    pd_core_init(32000, sound);
    const char* error = pd_core_load(path);
    if (error != NULL) {
        fprintf(stderr, "%s: %s\n", path, error);
        exit(1);
    }
}

// As load_sram() of main/main.c
static long read_sram(const char* path) {
    size_t   size;
    uint8_t* data = pd_core_sram(&size);
    if (data == NULL) {
        return -1;
    }
    const long got = safefile_read(path, data, size);
    pd_core_sram_changed();
    return got;
}

// As the saver task of main/main.c
static bool write_sram(const char* path) {
    size_t         size;
    const uint8_t* data = pd_core_sram(&size);
    return data != NULL && safefile_write(path, data, size);
}

int main(int argc, char** argv) {
    const char* const what = argc > 1 ? argv[1] : "";
    if (strcmp(what, "save") == 0 && argc == 7) {
        const int frames = atoi(argv[3]);
        load_rom(argv[2]);
        run(0, frames);
        const size_t size = pd_core_state_to_memory(state, sizeof(state));
        if (size == 0 || !safefile_write(argv[4], state, size)) {
            fprintf(stderr, "no state written\n");
            return 1;
        }
        const bool sram = write_sram(argv[5]);
        run(frames, atoi(argv[6]));
        printf("picture %016llx state %zu sram %s\n", hash_pic(), size, sram ? "written" : "none");
        return 0;
    }
    if (strcmp(what, "load") == 0 && argc == 7) {
        load_rom(argv[2]);
        const long sram = read_sram(argv[4]);
        const long size = safefile_read(argv[3], state, sizeof(state));
        if (size <= 0 || !pd_core_state_from_memory(state, (size_t)size)) {
            fprintf(stderr, "%s does not load\n", argv[3]);
            return 1;
        }
        run(atoi(argv[5]), atoi(argv[6]));
        printf("picture %016llx state %ld sram %s\n", hash_pic(), size, sram >= 0 ? "read" : "none");
        return 0;
    }
    if (strcmp(what, "start") == 0 && argc == 4) {
        load_rom(argv[2]);
        const long got = read_sram(argv[3]);
        run(0, 60);
        size_t         size;
        const uint8_t* data = pd_core_sram(&size);
        if (data == NULL || !write_sram(argv[3])) {
            fprintf(stderr, "no battery RAM written\n");
            return 1;
        }
        printf("battery RAM: %ld bytes read, bytes %u %u after this start\n", got, data[0], data[1]);
        return 0;
    }
    if (strcmp(what, "write") == 0 && argc >= 9) {
        settings_t s;
        settings_defaults(&s);
        s.picture     = atoi(argv[3]);
        s.volume      = atoi(argv[4]);
        s.region      = atoi(argv[5]);
        s.six_buttons = atoi(argv[6]) != 0;
        s.two_players = atoi(argv[7]) != 0;
        s.fast        = atoi(argv[8]) != 0;
#ifndef OLD
        snprintf(s.game, sizeof(s.game), "%s", argc > 9 ? argv[9] : "");
#endif
        return settings_save(&s, argv[2]) ? 0 : 1;
    }
    if (strcmp(what, "read") == 0 && argc == 3) {
        settings_t s;
        if (!settings_load(&s, argv[2])) {
            fprintf(stderr, "%s: no file\n", argv[2]);
            return 1;
        }
        printf("picture %d volume %d region %d six %d two %d fast %d\n", s.picture, s.volume, s.region, s.six_buttons,
               s.two_players, s.fast);
#ifndef OLD
        // A game with no choices of its own takes the three that 0.1 had for all games
        game_settings_t g;
        char            none[400];
        snprintf(none, sizeof(none), "%.380s.no-such-game", argv[2]);
        const bool own = game_settings_load(&g, &s, none);
        printf("game \"%s\"; a game without its own file: %s, region %d six %d two %d slot %d\n", s.game,
               own ? "A FILE?" : "no file", g.region, g.six_buttons, g.two_players, g.slot);
#endif
        return 0;
    }
    fprintf(stderr, "see the head of tools/host/test_compat.c\n");
    return 2;
}
