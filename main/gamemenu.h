// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// PicoDrive's menu: its rows and what they do. The pages, the look and the
// input are the port kit's (tpk_menu); the work is the app's, through the
// functions of gamemenu_host_t. Nothing in here touches the hardware, so
// tools/host/test_menu.c plays these same pages on the PC.
//
// The menu:  Back to the game, Save, Load, Options, Other game, Leave.
// Options:   Volume, Picture, (Pad), Players, Region, (Drawing), Keys,
//            Restart. Pad and Drawing are the Mega Drive's.
// With no game (the start): the list of files, and behind it Back to the
// list, Options (Volume, Picture, Keys), Leave.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "menu_mark.h"
#include "settings.h"
#include "tpk_menu.h"

// The Mega Drive's own touch in the common look, for tpk_menu_config_t: the
// gold of the letters on its black case, and three buttons in a slanting row
// (menu_mark.h). This is the one line to change: 0 is the common blue with
// no mark.
#define GAMEMENU_TOUCH 1

#if GAMEMENU_TOUCH
#define GAMEMENU_ACCENT 0xD6BC5A
#define GAMEMENU_MARK   menu_mark
#else
#define GAMEMENU_ACCENT 0
#define GAMEMENU_MARK   NULL
#endif

typedef enum {
    GAMEMENU_BACK,     // to the game, or to the list when no game runs
    GAMEMENU_OTHER,    // another file is chosen: it is in host->path
    GAMEMENU_RESTART,  // the game from its beginning
    GAMEMENU_LEAVE,    // to the launcher
} gamemenu_did_t;

typedef struct {
    const char*      game;        // the game's name, the page's title. NULL: no game runs
    bool             mega_drive;  // the rows Pad and Drawing
    settings_t*      all;         // volume, picture, drawing
    game_settings_t* own;         // the game's own: pad, players, region, slot
    char*            path;        // the game's file, or where the list begins; the chosen file comes back in it
    size_t           path_size;
    const char*      types;      // the endings for the list of files, "md bin zip"
    char             toast[48];  // out: a line to show over the game, "" for none

    // When a slot was saved, "27 Dec 14:32". False: it holds nothing.
    bool (*slot)(int slot, char* text, size_t size);
    // Saves to a slot, or loads from one, and returns when that is done.
    // NULL: it worked. Else why not, for the bottom line: a text that stays.
    const char* (*save)(int slot);
    const char* (*load)(int slot);
    // An option changed: do it. `own`: one of the game's own. The app writes
    // its files when the menu closes.
    void (*changed)(bool own);
} gamemenu_host_t;

// The menu in a game. Returns what to do next.
gamemenu_did_t gamemenu_run(gamemenu_host_t* host);

// The start, with no game: the list of files, with the menu behind it.
// Returns GAMEMENU_OTHER (a file is chosen) or GAMEMENU_LEAVE.
gamemenu_did_t gamemenu_start(gamemenu_host_t* host);

// Draws the menu's first page and returns: for a picture of it with nobody
// at the badge.
void gamemenu_show(gamemenu_host_t* host);

// The page with the keys, for tpk_menu_config_t
void gamemenu_keys(bool mega_drive, const tpk_key_row_t** keys, int* count);

// For tpk_menu_config_t.volume: the volume keys while the menu shows
void gamemenu_volume_key(int step);

// Errors, each a page with one row "Back". True: the player closed the menu
// with the power button.
bool gamemenu_no_card(void);
bool gamemenu_no_games(void);
bool gamemenu_not_loaded(const char* name, const char* why);
