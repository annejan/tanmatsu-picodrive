// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// PicoDrive's menu (main/gamemenu.c) on the PC, through the badge's own
// input structures: the port kit's scripted badge (tpk_menu/test/script.h)
// plays every page three times, by the keys only, by a gamepad only and by a
// mouse only, and each must do the same things. The app's work (saving,
// loading, options) is a stand-in that writes down what it was asked.
//   test_menu <scratch folder> [folder for pictures]
#include <sys/stat.h>
#include <unistd.h>
#include "gamemenu.h"
#include "script.h"
#include "tpk_menu_draw.h"

static int failed;
#define CHECK(what)                                                           \
    do {                                                                      \
        if (!(what)) {                                                        \
            printf("FAILED %s, line %d: %s\n", script_test, __LINE__, #what); \
            failed++;                                                         \
        }                                                                     \
    } while (0)

// ---- The app's side ------------------------------------------------------------

static char card[200];  // the folder that stands for the SD card
static char did_log[600];
static void did(const char* format, int number) {
    const size_t n = strlen(did_log);
    snprintf(did_log + n, sizeof(did_log) - n, format, number);
}

static settings_t      all;
static game_settings_t own;
static char            path[SETTINGS_PATH_LEN];
static bool            slot_used[SLOTS + 1];
static bool            save_fails;

static bool app_slot(int slot, char* text, size_t size) {
    static const char* const when[SLOTS + 1] = {"", "27 Dec 14:32", "28 Dec 09:10", "26 Dec 21:05", "28 Dec 09:10"};
    snprintf(text, size, "%s", when[slot]);
    return slot_used[slot];
}

static const char* app_save(int slot) {
    did("save %d; ", slot);
    if (save_fails) {
        return "Not saved: the card did not take it";
    }
    slot_used[slot] = true;
    return NULL;
}

static const char* app_load(int slot) {
    did("load %d; ", slot);
    return NULL;
}

static void app_changed(bool own_choice) {
    did(own_choice ? "own%.0d; " : "all%.0d; ", 0);
}

static gamemenu_host_t host = {
    .all       = &all,
    .own       = &own,
    .path      = path,
    .path_size = sizeof(path),
    .types     = "md bin gen smd sms sg gg zip",
    .slot      = app_slot,
    .save      = app_save,
    .load      = app_load,
    .changed   = app_changed,
};

static tpk_menu_config_t config = {
    .machine = "Mega Drive",
    .picture = script_picture,
    .show    = script_show,
    .volume  = gamemenu_volume_key,
    .accent  = GAMEMENU_ACCENT,  // as the app has them
    .mark    = GAMEMENU_MARK,
};

// ---- The card ------------------------------------------------------------------

static const char* const md_games[] = {
    "Air Garden.md", "Bramble Run (Europe).md", "Copper Canyon.md", "Glass Harbour.md", "Moss.md", "Night Ferry.zip"};

static void make_card(const char* scratch) {
    char name[600];
    snprintf(card, sizeof(card), "%s/sd", scratch);
    snprintf(name, sizeof(name), "rm -rf '%s'", card);
    if (system(name) != 0) exit(1);
    static const char* const folders[] = {"", "/roms", "/roms/megadrive", "/roms/sms", "/roms/gg", "/picodrive"};
    for (size_t i = 0; i < sizeof(folders) / sizeof(folders[0]); i++) {
        snprintf(name, sizeof(name), "%s%s", card, folders[i]);
        mkdir(name, 0777);
    }
    for (size_t i = 0; i < sizeof(md_games) / sizeof(md_games[0]); i++) {
        snprintf(name, sizeof(name), "%s/roms/megadrive/%s", card, md_games[i]);
        fclose(fopen(name, "w"));
    }
    snprintf(name, sizeof(name), "%s/roms/sms/Lambo.sms", card);
    fclose(fopen(name, "w"));
    snprintf(name, sizeof(name), "%s/roms/megadrive/notes.txt", card);  // not a game: not in the list
    fclose(fopen(name, "w"));
    config.root = card;
}

// ---- The same things by each device ----------------------------------------------

typedef enum {
    BY_KEYS,
    BY_PAD,
    BY_MOUSE
} by_t;
static const char* const by_name[] = {"keys", "pad", "mouse"};
static by_t              by;
static tpk_page_t        now;  // the page the player is on, as far as the place of its rows goes: for the mouse
static tpk_row_t         now_rows[16];
static int               now_row;  // the chosen row, for the keys and the pad
static char              now_text[16];

// The player is on a page with `count` rows, of which those in `values` (a
// bit each) have a value to change; `lines` of text over the rows of a
// question or an error (0: none); `row`: the row that is chosen.
static void on(int count, unsigned values, bool dense, int lines, int row) {
    memset(now_rows, 0, sizeof(now_rows));
    for (int i = 0; i < count; i++) {
        now_rows[i].label = "";
        if (values >> i & 1) {
            now_rows[i].value  = "";
            now_rows[i].change = true;
        }
    }
    now_text[0] = '\0';
    for (int i = 1; i < lines; i++) strcat(now_text, "\n");
    if (lines > 0) strcat(now_text, ".");
    now = (tpk_page_t){.rows = now_rows, .count = count, .dense = dense};
    if (lines > 0) {
        now.head = "?";
        now.text = now_text;
    }
    now_row = row;
}
static void on_menu(void) {
    on(6, 0x06, false, 0, 0);
}
static void on_options(void) {
    on(8, 0x3F, false, 0, 0);
}
static void on_files(int count, int row) {
    on(count, 0, true, 0, row);
}

// Moves the pointer onto a part of a row
static void mouse_row(int row, tpk_part_t part) {
    for (int y = 0; y < TPK_MENU_H; y += 2) {
        for (int x = 30; x < TPK_MENU_W - 30; x += 6) {
            tpk_part_t got;
            if (tpk_menu_row_at(&now, x, y, &got) == row && got == part) {
                mouse_to(x + 2, y + 6);
                return;
            }
        }
    }
    printf("FAILED %s: row %d is not on the page\n", script_test, row);
    exit(1);
}

// Goes to a row of the page, from the row the player is on
static void go(int row) {
    if (by == BY_MOUSE) mouse_row(row, TPK_PART_ROW);
    for (; now_row < row; now_row++) {
        if (by == BY_KEYS) key(BSP_INPUT_NAVIGATION_KEY_DOWN);
        if (by == BY_PAD) pad("d");
    }
    for (; now_row > row; now_row--) {
        if (by == BY_KEYS) key(BSP_INPUT_NAVIGATION_KEY_UP);
        if (by == BY_PAD) pad("u");
    }
    now_row = row;
}
static void choose(void) {
    if (by == BY_KEYS) key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    if (by == BY_PAD) pad("a");  // the bottom button
    if (by == BY_MOUSE) {
        mouse_row(now_row, TPK_PART_ROW);  // not on its value: a click there changes it
        click(1);
    }
}
static void back(void) {
    if (by == BY_KEYS) key(BSP_INPUT_NAVIGATION_KEY_ESC);
    if (by == BY_PAD) pad("b");  // the right button
    if (by == BY_MOUSE) click(2);
}
// Back to the game from any page: the power button, the pad's Home. A mouse
// has no such button: it goes back a page, `pages` times.
static void close_menu(int pages) {
    if (by == BY_KEYS) power();
    if (by == BY_PAD) pad("h");
    for (int i = 0; by == BY_MOUSE && i < pages; i++) click(2);
}
// Left or right on the row the player is on
static void change(int step) {
    if (by == BY_KEYS) key(step < 0 ? BSP_INPUT_NAVIGATION_KEY_LEFT : BSP_INPUT_NAVIGATION_KEY_RIGHT);
    if (by == BY_PAD) pad(step < 0 ? "l" : "r");
    if (by == BY_MOUSE) {
        mouse_row(now_row, step < 0 ? TPK_PART_LESS : TPK_PART_MORE);
        click(1);
    }
}
static void shot_by(const char* name) {
    char full[48];
    snprintf(full, sizeof(full), "%s-%s", name, by_name[by]);
    shot(full);
}

static void expect(const char* log) {
    if (strcmp(did_log, log) != 0) {
        printf("FAILED %s:\n  did:    %s\n  expect: %s\n", script_test, did_log, log);
        failed++;
    }
}

// A game runs and the menu opens
static void begin(const char* test, bool mega_drive) {
    static char name[80];
    snprintf(name, sizeof(name), "%s by %s", test, by_name[by]);
    host.game       = mega_drive ? "Copper Canyon" : "Lambo";
    host.mega_drive = mega_drive;
    config.machine  = mega_drive ? "Mega Drive" : "Master System";
    gamemenu_keys(mega_drive, &config.keys, &config.key_count);
    tpk_menu_init(&config);  // no list stands anywhere
    script_begin(name);
    wait_ms(30);  // the menu opens: the player needs a moment
    tpk_menu_device(by == BY_KEYS ? TPK_KEYS : by == BY_PAD ? TPK_PAD : TPK_MOUSE);
    settings_defaults(&all);
    own = (game_settings_t){.region = REGION_AUTO, .six_buttons = false, .two_players = false, .slot = 1};
    snprintf(path, sizeof(path), "%s/roms/%s", card, mega_drive ? "megadrive/Copper Canyon.md" : "sms/Lambo.sms");
    memset(slot_used, 0, sizeof(slot_used));
    slot_used[1] = slot_used[3] = true;
    save_fails                  = false;
    did_log[0]                  = '\0';
    on_menu();
}

static void every_page(void) {
    // Back to the game: the first row is chosen
    begin("back to the game", true);
    if (by == BY_MOUSE) go(0);
    shot_by("menu");
    choose();
    CHECK(gamemenu_run(&host) == GAMEMENU_BACK);
    expect("");
    CHECK(host.toast[0] == '\0');

    // The power button, the pad's Home and the right mouse button close it
    begin("closes", true);
    close_menu(1);
    CHECK(gamemenu_run(&host) == GAMEMENU_BACK);
    // ... and so does the way back
    begin("back closes", true);
    back();
    CHECK(gamemenu_run(&host) == GAMEMENU_BACK);

    // Save in slot 3: two to the right on the row. The menu closes, with a
    // line for over the game.
    begin("save in slot 3", true);
    go(1);
    shot_by("menu-save");
    change(1);
    shot_by("menu-save-empty");  // slot 2 holds nothing
    change(1);
    choose();
    CHECK(gamemenu_run(&host) == GAMEMENU_BACK);
    expect("own; own; save 3; ");
    CHECK(own.slot == 3 && strcmp(host.toast, "Saved in slot 3") == 0);

    // A save that fails: the menu stays and says why
    begin("a save that fails", true);
    save_fails = true;
    go(1);
    choose();
    shot_by("menu-not-saved");
    back();
    CHECK(gamemenu_run(&host) == GAMEMENU_BACK);
    expect("save 1; ");
    CHECK(host.toast[0] == '\0');

    // Load: slot 4 is empty (one to the left, round the end) and the menu
    // says so; slot 3 loads
    begin("load", true);
    slot_used[2] = true;  // so that a step the wrong way would load
    go(2);
    change(-1);
    choose();
    shot_by("menu-load-empty");
    change(-1);
    choose();
    CHECK(gamemenu_run(&host) == GAMEMENU_BACK);
    expect("own; own; load 3; ");
    CHECK(own.slot == 3 && strcmp(host.toast, "Loaded slot 3") == 0);

    // Options: every value once, then Leave
    begin("options", true);
    go(3);
    choose();
    on_options();
    if (by == BY_MOUSE) go(0);
    shot_by("options");
    change(1);   // volume 65
    change(-1);  // 60
    change(-1);  // 55
    go(1);
    change(-1);  // picture: round the end, television shape
    go(2);
    change(1);  // pad: six buttons
    go(3);
    change(1);  // players: two
    shot_by("options-players");
    go(4);
    change(1);
    change(1);  // region: Europe
    shot_by("options-region");
    go(5);
    change(1);  // drawing: fast
    shot_by("options-drawing");
    back();
    on_menu();
    now_row = 3;
    go(5);
    choose();
    CHECK(gamemenu_run(&host) == GAMEMENU_LEAVE);
    expect("all; all; all; all; own; own; own; own; all; ");
    CHECK(all.volume == 55 && all.picture == PICTURE_TV && all.fast);
    CHECK(own.six_buttons && own.two_players && own.region == REGION_EU);

    // Enter, the pad's bottom button or a click on a value's row is its next value
    begin("choose changes", true);
    go(3);
    choose();
    on_options();
    go(1);
    choose();
    go(3);
    choose();
    close_menu(2);
    CHECK(gamemenu_run(&host) == GAMEMENU_BACK);
    expect("all; own; ");
    CHECK(all.picture == PICTURE_FIT && own.two_players);

    // The keys, and back from them; then Restart: first no, then yes
    begin("keys and restart", true);
    go(3);
    choose();
    on_options();
    go(6);
    choose();
    shot_by("keys");
    back();
    go(7);
    choose();
    on(2, 0, false, 2, 0);
    wait_ms(600);
    if (by == BY_MOUSE) go(0);
    shot_by("restart");
    choose();  // "No" is chosen
    on_options();
    now_row = 7;
    if (by == BY_MOUSE) go(7);
    choose();
    on(2, 0, false, 2, 0);
    wait_ms(600);
    go(1);
    choose();
    CHECK(gamemenu_run(&host) == GAMEMENU_RESTART);
    expect("");

    // Other game: the list stands at the game that runs (row 3: ".." is
    // row 0). The next one is chosen.
    begin("other game", true);
    go(4);
    choose();
    on_files(7, 3);
    if (by == BY_MOUSE) go(3);
    shot_by("files");
    go(4);
    choose();
    CHECK(gamemenu_run(&host) == GAMEMENU_OTHER);
    CHECK(strcmp(path + strlen(card), "/roms/megadrive/Glass Harbour.md") == 0);

    // The game that runs, chosen again, goes on. Back from the list is the
    // menu again; the power button in the list is the game.
    begin("the same game", true);
    go(4);
    choose();
    on_files(7, 3);
    choose();
    CHECK(gamemenu_run(&host) == GAMEMENU_BACK);
    CHECK(strcmp(path + strlen(card), "/roms/megadrive/Copper Canyon.md") == 0);
    begin("back from the list", true);
    go(4);
    choose();
    on_files(7, 3);
    back();
    on_menu();
    now_row = 4;
    go(5);
    choose();
    CHECK(gamemenu_run(&host) == GAMEMENU_LEAVE);
    begin("the list closes", true);
    go(4);
    choose();
    close_menu(2);
    CHECK(gamemenu_run(&host) == GAMEMENU_BACK);

    // A Master System game: no Pad and no Drawing, and its own keys
    begin("master system", false);
    go(3);
    choose();
    on(6, 0x0F, false, 0, 0);
    if (by == BY_MOUSE) go(0);
    shot_by("options-sms");
    go(2);
    change(1);  // players
    go(4);
    choose();
    shot_by("keys-sms");
    back();
    close_menu(2);
    CHECK(gamemenu_run(&host) == GAMEMENU_BACK);
    expect("own; ");
    CHECK(own.two_players && !own.six_buttons && !all.fast);

    // The start, with no game: the list. Back is the menu with Options and
    // Leave; its first row is the list again, where it stood. A file there
    // is the game.
    begin("the start", true);
    host.game      = NULL;
    config.machine = "";
    snprintf(path, sizeof(path), "%s/roms/megadrive", card);
    on_files(7, 0);
    go(2);
    back();
    on(3, 0, false, 0, 0);
    if (by == BY_MOUSE) go(0);
    shot_by("start-menu");
    go(1);
    choose();
    on(3, 0x03, false, 0, 0);
    if (by == BY_MOUSE) go(0);
    shot_by("start-options");
    change(1);
    back();
    on(3, 0, false, 0, 1);
    go(0);
    choose();
    on_files(7, 2);
    if (by == BY_MOUSE) go(2);
    shot_by("start-files");
    choose();
    CHECK(gamemenu_start(&host) == GAMEMENU_OTHER);
    expect("all; ");
    CHECK(all.volume == 65);
    CHECK(strcmp(path + strlen(card), "/roms/megadrive/Bramble Run (Europe).md") == 0);

    // ... and Leave is the last row there too: Up from the first row
    begin("leave from the start", true);
    host.game      = NULL;
    config.machine = "";
    snprintf(path, sizeof(path), "%s/roms/megadrive", card);
    close_menu(1);
    on(3, 0, false, 0, 0);
    if (by == BY_MOUSE) {
        go(2);
    } else {
        if (by == BY_KEYS) key(BSP_INPUT_NAVIGATION_KEY_UP);
        if (by == BY_PAD) pad("u");
        now_row = 2;
    }
    choose();
    CHECK(gamemenu_start(&host) == GAMEMENU_LEAVE);

    // The errors: one row, "Back"
    begin("no card", true);
    config.machine = "";
    on(1, 0, false, 4, 0);
    wait_ms(600);
    if (by == BY_MOUSE) go(0);
    shot_by("error-no-card");
    choose();
    CHECK(!gamemenu_no_card());
    begin("no games", true);
    config.machine = "";
    on(1, 0, false, 5, 0);
    wait_ms(600);
    if (by == BY_MOUSE) go(0);
    shot_by("error-no-games");
    choose();
    CHECK(!gamemenu_no_games());
    begin("not loaded", true);
    config.machine = "";
    on(1, 0, false, 1, 0);
    wait_ms(600);
    if (by == BY_MOUSE) go(0);
    shot_by("error-not-loaded");
    choose();
    CHECK(!gamemenu_not_loaded("Night Ferry", "The file is not a ROM of a system that this app plays."));
}

// What only the keys do
static void test_keys(void) {
    by = BY_KEYS;
    // The volume keys change the volume on every page, and the Volume row
    // shows it at once
    begin("volume keys", true);
    key(BSP_INPUT_NAVIGATION_KEY_VOLUME_UP);
    go(3);
    choose();
    key(BSP_INPUT_NAVIGATION_KEY_VOLUME_UP);
    key(BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN);
    key(BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN);
    key(BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN);
    shot("options-volume-key");
    fn_esc();
    CHECK(gamemenu_run(&host) == GAMEMENU_BACK);
    expect("all; all; all; all; all; ");
    CHECK(all.volume == 55);
    // F1 is the page with the keys, from the menu too
    begin("F1", true);
    key(BSP_INPUT_NAVIGATION_KEY_F1);
    key(BSP_INPUT_NAVIGATION_KEY_ESC);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    CHECK(gamemenu_run(&host) == GAMEMENU_BACK);
    // The picture of the menu for a test with nobody at the badge: it does
    // not wait for a player
    const int shown_before = script_shows;
    gamemenu_show(&host);
    CHECK(script_shows == shown_before + 1);
    script_save("menu-shown");
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    script_shots = argc > 2 ? argv[2] : NULL;
    make_card(argv[1]);
    for (by = BY_KEYS; by <= BY_MOUSE; by++) {
        every_page();
    }
    test_keys();
    script_begin("end");
    if (failed != 0) {
        printf("%d check(s) FAILED\n", failed);
        return 1;
    }
    printf("PicoDrive's menu: every page by keys, by pad and by mouse: ok (%d pictures drawn)\n", script_shows);
    return 0;
}
