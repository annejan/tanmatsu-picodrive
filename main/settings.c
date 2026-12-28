// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT

#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "safefile.h"

void settings_defaults(settings_t* s) {
    s->picture     = PICTURE_WHOLE;
    s->volume      = 60;
    s->region      = REGION_AUTO;
    s->six_buttons = true;
    s->two_players = false;
    s->fast        = false;
    s->game[0]     = '\0';
}

static int in_range(int value, int low, int high, int otherwise) {
    return value >= low && value <= high ? value : otherwise;
}

bool settings_load(settings_t* s, const char* path) {
    settings_defaults(s);
    char       text[512 + SETTINGS_PATH_LEN];
    const long got = safefile_read(path, text, sizeof(text) - 1);
    if (got < 0) {
        return false;
    }
    text[got] = '\0';
    for (char* line = strtok(text, "\r\n"); line != NULL; line = strtok(NULL, "\r\n")) {
        char* eq = strchr(line, '=');
        if (eq == NULL) {
            continue;
        }
        *eq             = '\0';
        const int value = atoi(eq + 1);
        if (strcmp(line, "picture") == 0) {
            s->picture = in_range(value, 0, PICTURE_MODES - 1, s->picture);
        } else if (strcmp(line, "volume") == 0) {
            s->volume = in_range(value, 0, 100, s->volume);
        } else if (strcmp(line, "region") == 0) {
            s->region = in_range(value, 0, REGION_MODES - 1, s->region);
        } else if (strcmp(line, "six_buttons") == 0) {
            s->six_buttons = value != 0;
        } else if (strcmp(line, "two_players") == 0) {
            s->two_players = value != 0;
        } else if (strcmp(line, "fast") == 0) {
            s->fast = value != 0;
        } else if (strcmp(line, "game") == 0 && strlen(eq + 1) < sizeof(s->game)) {
            strcpy(s->game, eq + 1);
        }
    }
    return true;
}

bool settings_save(const settings_t* s, const char* path) {
    char      text[256 + SETTINGS_PATH_LEN];
    const int n = snprintf(text, sizeof(text),
                           "picture=%d\nvolume=%d\nregion=%d\nsix_buttons=%d\ntwo_players=%d\nfast=%d\ngame=%s\n",
                           s->picture, s->volume, s->region, s->six_buttons ? 1 : 0, s->two_players ? 1 : 0,
                           s->fast ? 1 : 0, s->game);
    return n > 0 && (size_t)n < sizeof(text) && safefile_write(path, text, (size_t)n);
}

bool game_settings_load(game_settings_t* g, const settings_t* s, const char* path) {
    g->region      = s->region;
    g->six_buttons = s->six_buttons;
    g->two_players = s->two_players;
    g->slot        = 1;
    char       text[256];
    const long got = safefile_read(path, text, sizeof(text) - 1);
    if (got < 0) {
        return false;
    }
    text[got] = '\0';
    for (char* line = strtok(text, "\r\n"); line != NULL; line = strtok(NULL, "\r\n")) {
        char* eq = strchr(line, '=');
        if (eq == NULL) {
            continue;
        }
        *eq             = '\0';
        const int value = atoi(eq + 1);
        if (strcmp(line, "region") == 0) {
            g->region = in_range(value, 0, REGION_MODES - 1, g->region);
        } else if (strcmp(line, "six_buttons") == 0) {
            g->six_buttons = value != 0;
        } else if (strcmp(line, "two_players") == 0) {
            g->two_players = value != 0;
        } else if (strcmp(line, "slot") == 0) {
            g->slot = in_range(value, 1, SLOTS, g->slot);
        }
    }
    return true;
}

bool game_settings_save(const game_settings_t* g, const char* path) {
    char      text[128];
    const int n = snprintf(text, sizeof(text), "region=%d\nsix_buttons=%d\ntwo_players=%d\nslot=%d\n", g->region,
                           g->six_buttons ? 1 : 0, g->two_players ? 1 : 0, g->slot);
    return n > 0 && safefile_write(path, text, (size_t)n);
}

const char* settings_picture_name(int picture) {
    switch (picture) {
        case PICTURE_FIT: return "fill the panel";
        case PICTURE_TV: return "television shape";
        default: return "whole pixels";
    }
}

static bool has_word(const char* text, const char* word) {
    const size_t n = strlen(word);
    for (; *text; text++)
        if (strncasecmp(text, word, n) == 0) return true;
    return false;
}

int settings_region_for_file(int region, const char* file_name) {
    if (region != REGION_AUTO || file_name == NULL) return region;
    static const char* const words[] = {"(PAL)", "[PAL]", "(Europe)", "(E)", "50Hz"};
    for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); i++)
        if (has_word(file_name, words[i])) return REGION_EU;
    return region;
}

const char* settings_region_name(int region) {
    switch (region) {
        case REGION_US: return "America, 60 Hz";
        case REGION_EU: return "Europe, 50 Hz";
        case REGION_JP: return "Japan, 60 Hz";
        default: return "by the game";
    }
}
