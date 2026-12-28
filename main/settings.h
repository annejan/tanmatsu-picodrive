// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What the player chose, kept in a text file on the card ("name=value" a
// line). A file from another version reads as far as its names are known.
#pragma once

#include <stdbool.h>

enum { PICTURE_WHOLE, PICTURE_FIT, PICTURE_TV, PICTURE_MODES };
enum { REGION_AUTO, REGION_US, REGION_EU, REGION_JP, REGION_MODES };

#define SETTINGS_PATH_LEN 256
#define SLOTS             4

typedef struct {
    int  picture;  // PICTURE_*
    int  volume;   // 0-100
    bool fast;     // the fast renderer (Mega Drive)
    // What a game starts with that has no choices of its own yet
    // (game_settings_t). Version 0.1 had these three for all games.
    int  region;       // REGION_*
    bool six_buttons;  // Mega Drive pad with six buttons
    bool two_players;  // the pad is player 1, the keys are player 2
    char game[SETTINGS_PATH_LEN];  // the file that was chosen last, "" for none
} settings_t;

void settings_defaults(settings_t* s);
// Defaults for what the file does not say. False when there is no file.
bool settings_load(settings_t* s, const char* path);
bool settings_save(const settings_t* s, const char* path);

// One game's own choices, in a file beside its saves.
typedef struct {
    int  region;       // REGION_*
    bool six_buttons;
    bool two_players;
    int  slot;  // 1 to SLOTS: the one that Save, Load, F2 and F3 use
} game_settings_t;

// What `s` says for what the file does not say. False when there is no file.
bool game_settings_load(game_settings_t* g, const settings_t* s, const char* path);
bool game_settings_save(const game_settings_t* g, const char* path);

// The machine for one game: the player's choice, and where that is "as the
// game asks", Europe (50 Hz) for a file whose name says so: "(PAL)", "[PAL]",
// "(Europe)", "(E)" or "50Hz", in capitals or not. A Master System, Game Gear
// or SG-1000 ROM has no word for 50 Hz in it, and a demo made for 50 Hz runs
// out of step with its music at 60.
int settings_region_for_file(int region, const char* file_name);

const char* settings_picture_name(int picture);
const char* settings_region_name(int region);
