// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Host test of main/input.c, main/settings.c and main/safefile.c with the
// badge's own event structures (bsp/input.h, badge_hid_drivers.h).
//   test_input <scratch folder>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "input.h"
#include "pd_core.h"
#include "safefile.h"
#include "settings.h"

static int failed;
#define CHECK(what)                                               \
    do {                                                          \
        if (!(what)) {                                            \
            printf("FAILED line %d: %s\n", __LINE__, #what);      \
            failed++;                                             \
        }                                                         \
    } while (0)

static uint32_t key(uint32_t scancode, bool down) {
    bsp_input_event_t e = {.type = INPUT_EVENT_TYPE_SCANCODE};
    e.args_scancode.scancode = scancode | (down ? 0 : BSP_INPUT_SCANCODE_RELEASE_MODIFIER);
    return input_event(&e);
}

static uint32_t nav(bsp_input_navigation_key_t k, bool down) {
    bsp_input_event_t e = {.type = INPUT_EVENT_TYPE_NAVIGATION};
    e.args_navigation.key   = k;
    e.args_navigation.state = down;
    return input_event(&e);
}

static gamepad_report_t neutral(void) {
    gamepad_report_t r;
    memset(&r, 0, sizeof(r));
    r.lx = r.ly = r.rx = r.ry = 128;
    r.valid                   = true;
    return r;
}

static void test_keys(void) {
    input_reset();
    input_two_players(false);
    input_gamepad(false, NULL);
    // Every key of the pad, alone
    static const struct {
        uint32_t code, bit;
    } keys[] = {
        {BSP_INPUT_SCANCODE_ESCAPED_GREY_UP, PD_UP},     {BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN, PD_DOWN},
        {BSP_INPUT_SCANCODE_ESCAPED_GREY_LEFT, PD_LEFT}, {BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT, PD_RIGHT},
        {BSP_INPUT_SCANCODE_A, PD_A},                    {BSP_INPUT_SCANCODE_S, PD_B},
        {BSP_INPUT_SCANCODE_D, PD_C},                    {BSP_INPUT_SCANCODE_Q, PD_X},
        {BSP_INPUT_SCANCODE_W, PD_Y},                    {BSP_INPUT_SCANCODE_E, PD_Z},
        {BSP_INPUT_SCANCODE_ENTER, PD_START},            {BSP_INPUT_SCANCODE_TAB, PD_MODE},
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        CHECK(key(keys[i].code, true) == 0);  // a key of the pad is no event
        CHECK(input_pad(0) == keys[i].bit);
        CHECK(input_pad(1) == 0);
        key(keys[i].code, false);
        CHECK(input_pad(0) == 0);
    }
    // Three at once, released in another order
    key(BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT, true);
    key(BSP_INPUT_SCANCODE_S, true);
    nav(BSP_INPUT_NAVIGATION_KEY_SPACE_M, true);
    CHECK(input_pad(0) == (PD_RIGHT | PD_B | PD_C));
    key(BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT, false);
    CHECK(input_pad(0) == (PD_B | PD_C));
    nav(BSP_INPUT_NAVIGATION_KEY_SPACE_M, false);
    key(BSP_INPUT_SCANCODE_S, false);
    CHECK(input_pad(0) == 0);
    // The left space bar is B as well: one of the two up leaves B down
    nav(BSP_INPUT_NAVIGATION_KEY_SPACE_L, true);
    key(BSP_INPUT_SCANCODE_S, true);
    key(BSP_INPUT_SCANCODE_S, false);
    CHECK(input_pad(0) == PD_B);
    nav(BSP_INPUT_NAVIGATION_KEY_SPACE_L, false);
    CHECK(input_pad(0) == 0);
    // The app's own keys come once, on the press
    CHECK(nav(BSP_INPUT_NAVIGATION_KEY_ESC, true) == EV_ESC);
    CHECK(nav(BSP_INPUT_NAVIGATION_KEY_ESC, false) == 0);
    CHECK(nav(BSP_INPUT_NAVIGATION_KEY_RETURN, true) == 0);  // the menu's, and the menu reads the keys itself
    CHECK(nav(BSP_INPUT_NAVIGATION_KEY_DOWN, true) == 0);
    CHECK(nav(BSP_INPUT_NAVIGATION_KEY_F2, true) == EV_F2);
    CHECK(nav(BSP_INPUT_NAVIGATION_KEY_F2, false) == 0);
    CHECK(nav(BSP_INPUT_NAVIGATION_KEY_F3, true) == EV_F3);
    CHECK(nav(BSP_INPUT_NAVIGATION_KEY_F4, true) == EV_F4);
    CHECK(nav(BSP_INPUT_NAVIGATION_KEY_VOLUME_UP, true) == EV_VOL_UP);
    CHECK(nav(BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN, true) == EV_VOL_DOWN);
    // The power button: the menu, on the press only
    bsp_input_event_t power = {.type = INPUT_EVENT_TYPE_ACTION};
    power.args_action.type  = BSP_INPUT_ACTION_TYPE_POWER_BUTTON;
    power.args_action.state = true;
    CHECK(input_event(&power) == EV_POWER);
    power.args_action.state = false;
    CHECK(input_event(&power) == 0);
}

static void test_pad(void) {
    input_reset();
    input_two_players(false);
    gamepad_report_t r = neutral();
    CHECK(input_gamepad(true, &r) == 0);
    CHECK(input_pad_connected());
    // Each button by its place
    r.buttons.x = 1;
    CHECK(input_gamepad(true, &r) == 0);
    CHECK(input_pad(0) == PD_A);
    r.buttons.x = 0;
    r.buttons.a = 1;
    CHECK(input_gamepad(true, &r) == 0);
    CHECK(input_pad(0) == PD_B);
    r.buttons.a = 0;
    r.buttons.b = 1;
    input_gamepad(true, &r);
    CHECK(input_pad(0) == PD_C);
    r.buttons.b  = 0;
    r.buttons.l1 = 1;
    r.buttons.y  = 1;
    r.buttons.r1 = 1;
    input_gamepad(true, &r);
    CHECK(input_pad(0) == (PD_X | PD_Y | PD_Z));
    r = neutral();
    // The d-pad and the stick
    r.buttons.up = 1;
    CHECK(input_gamepad(true, &r) == 0);
    CHECK(input_pad(0) == PD_UP);
    r    = neutral();
    r.lx = 255;
    r.ly = 255;
    CHECK(input_gamepad(true, &r) == 0);
    CHECK(input_pad(0) == (PD_DOWN | PD_RIGHT));
    r.lx = 150;  // inside the dead zone
    r.ly = 110;
    input_gamepad(true, &r);
    CHECK(input_pad(0) == 0);
    // A report that is not the pad's own keeps what was down
    r                = neutral();
    r.buttons.start  = 1;
    CHECK(input_gamepad(true, &r) == 0);
    CHECK(input_gamepad(true, NULL) == 0);
    CHECK(input_pad(0) == PD_START);
    // Mode and Start together: the menu, and the game does not see them
    r.buttons.select = 1;
    CHECK(input_gamepad(true, &r) == EV_MENU);
    CHECK(input_gamepad(true, &r) == 0);  // once
    CHECK(input_pad(0) == 0);
    // The menu opens, and the machine lets go of every key. Home is still
    // down when the menu closes: the first look after it is not a new press
    // for the menu, and the game sees nothing until the buttons come up.
    input_reset();
    CHECK(input_gamepad(true, &r) == EV_MENU);  // main.c throws this first look away
    CHECK(input_gamepad(true, &r) == 0);
    CHECK(input_pad(0) == 0);
    r = neutral();
    input_gamepad(true, &r);
    r.buttons.home = 1;
    CHECK(input_gamepad(true, &r) == EV_MENU);
    // Pulled out with a button down: nothing stays down
    r                = neutral();
    r.buttons.a      = 1;
    input_gamepad(true, &r);
    input_gamepad(false, NULL);
    CHECK(input_pad(0) == 0);
    CHECK(!input_pad_connected());
}

static void test_two_players(void) {
    input_reset();
    input_two_players(true);
    input_gamepad(false, NULL);
    key(BSP_INPUT_SCANCODE_S, true);
    CHECK(input_pad(0) == PD_B);  // no pad in: the keys are player 1
    CHECK(input_pad(1) == 0);
    gamepad_report_t r = neutral();
    r.buttons.b        = 1;
    input_gamepad(true, &r);
    CHECK(input_pad(0) == PD_C);  // the pad
    CHECK(input_pad(1) == PD_B);  // the keys
    input_two_players(false);
    CHECK(input_pad(0) == (PD_B | PD_C));
    CHECK(input_pad(1) == 0);
    key(BSP_INPUT_SCANCODE_S, false);
}

static void test_files(const char* dir) {
    char path[300], tmp[310], fresh[310];
    snprintf(path, sizeof(path), "%s/save.srm", dir);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    snprintf(fresh, sizeof(fresh), "%s.new", path);
    remove(path);
    remove(tmp);
    remove(fresh);
    // The power went during the very first write: a part of a ".new" and
    // nothing else. There is no save.
    FILE* f = fopen(fresh, "wb");
    fwrite("fi", 1, 2, f);
    fclose(f);
    char buf[64];
    CHECK(safefile_read(path, buf, sizeof(buf)) == -1);
    CHECK(safefile_write(path, "first", 5));
    CHECK(safefile_read(path, buf, sizeof(buf)) == 5 && memcmp(buf, "first", 5) == 0);
    CHECK(access(tmp, F_OK) != 0);
    CHECK(safefile_write(path, "second!", 7));
    CHECK(safefile_read(path, buf, sizeof(buf)) == 7 && memcmp(buf, "second!", 7) == 0);
    CHECK(access(fresh, F_OK) != 0);
    // The power went while the new file was written: a part of a ".new"
    // beside the old file. The old one is read.
    f = fopen(fresh, "wb");
    fwrite("thi", 1, 3, f);
    fclose(f);
    CHECK(safefile_read(path, buf, sizeof(buf)) == 7 && memcmp(buf, "second!", 7) == 0);
    // ... and the next write replaces both
    CHECK(safefile_write(path, "third", 5));
    CHECK(safefile_read(path, buf, sizeof(buf)) == 5 && memcmp(buf, "third", 5) == 0);
    // The power went between the remove and the rename: only a finished
    // ".tmp". It is read, and becomes the file.
    rename(path, tmp);
    CHECK(safefile_read(path, buf, sizeof(buf)) == 5 && memcmp(buf, "third", 5) == 0);
    CHECK(access(path, F_OK) == 0 && access(tmp, F_OK) != 0);
    // A folder that is not there
    CHECK(!safefile_write("/nonexistent-folder/x", "a", 1));

    // Settings: defaults without a file, every value back after a save
    snprintf(path, sizeof(path), "%s/settings.txt", dir);
    remove(path);
    settings_t s, t;
    // A mouse and a pad are in and the mouse is unplugged: the kit then says
    // "no device", and the pad must go on
    CHECK(input_pad_present(false, true));
    CHECK(input_pad_present(true, true));
    CHECK(!input_pad_present(true, false));
    CHECK(!input_pad_present(false, false));
    CHECK(settings_region_for_file(REGION_AUTO, "Lambo (PAL).sms") == REGION_EU);
    CHECK(settings_region_for_file(REGION_AUTO, "demo [pal].sms") == REGION_EU);
    CHECK(settings_region_for_file(REGION_AUTO, "Game (Europe).gg") == REGION_EU);
    CHECK(settings_region_for_file(REGION_AUTO, "The Spiral 50hz.bin") == REGION_EU);
    CHECK(settings_region_for_file(REGION_AUTO, "Game (E) [!].md") == REGION_EU);
    CHECK(settings_region_for_file(REGION_AUTO, "Palace (USA).md") == REGION_AUTO);
    CHECK(settings_region_for_file(REGION_AUTO, "Europe.sms") == REGION_AUTO);
    CHECK(settings_region_for_file(REGION_JP, "Lambo (PAL).sms") == REGION_JP);
    CHECK(!settings_load(&s, path));
    CHECK(s.picture == PICTURE_WHOLE && s.volume == 60 && s.region == REGION_AUTO && s.six_buttons && !s.two_players &&
          !s.fast && s.game[0] == '\0');
    s = (settings_t){.picture = PICTURE_TV, .volume = 35, .region = REGION_EU, .six_buttons = false,
                     .two_players = true, .fast = true, .game = "/sd/roms/megadrive/A game = (Europe).md"};
    CHECK(settings_save(&s, path));
    CHECK(settings_load(&t, path));
    CHECK(t.picture == PICTURE_TV && t.volume == 35 && t.region == REGION_EU && !t.six_buttons && t.two_players &&
          t.fast && strcmp(t.game, s.game) == 0);
    // The longest path that fits, and one that does not: that one is not kept
    memset(s.game, 'x', sizeof(s.game) - 1);
    s.game[0]                  = '/';
    s.game[sizeof(s.game) - 1] = '\0';
    CHECK(settings_save(&s, path));
    CHECK(settings_load(&t, path) && strcmp(t.game, s.game) == 0 && t.fast);
    f = fopen(path, "wb");
    fprintf(f, "volume=20\ngame=%s%s\nfast=1\n", s.game, "y");
    fclose(f);
    CHECK(settings_load(&t, path) && t.game[0] == '\0' && t.volume == 20 && t.fast);

    // A game's own choices: without a file, what the settings have for all
    // games; every value back after a save; a slot out of range is slot 1
    snprintf(path, sizeof(path), "%s/A game.md.txt", dir);
    remove(path);
    game_settings_t g, h;
    s = (settings_t){.region = REGION_JP, .six_buttons = true, .two_players = true};
    CHECK(!game_settings_load(&g, &s, path));
    CHECK(g.region == REGION_JP && g.six_buttons && g.two_players && g.slot == 1);
    g = (game_settings_t){.region = REGION_EU, .six_buttons = false, .two_players = false, .slot = 4};
    CHECK(game_settings_save(&g, path));
    CHECK(game_settings_load(&h, &s, path));
    CHECK(h.region == REGION_EU && !h.six_buttons && !h.two_players && h.slot == 4);
    f = fopen(path, "wb");
    fputs("slot=9\nregion=7\nsix_buttons=0\n", f);
    fclose(f);
    CHECK(game_settings_load(&h, &s, path));
    CHECK(h.region == REGION_JP && !h.six_buttons && h.two_players && h.slot == 1);

    // When a file was written, also one whose write stopped before its last
    // step; and a file taken away with what a write left
    snprintf(path, sizeof(path), "%s/slot.state", dir);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    snprintf(fresh, sizeof(fresh), "%s.new", path);
    time_t when = 0;
    safefile_remove(path);
    CHECK(!safefile_when(path, &when));
    CHECK(safefile_write(path, "state", 5));
    CHECK(safefile_when(path, &when) && when > 1735689600);
    rename(path, tmp);
    when = 0;
    CHECK(safefile_when(path, &when) && when > 1735689600);
    f = fopen(fresh, "wb");
    fclose(f);
    safefile_remove(path);
    CHECK(access(path, F_OK) != 0 && access(tmp, F_OK) != 0 && access(fresh, F_OK) != 0);
    CHECK(!safefile_when(path, &when));
    // A file with values out of range and a name from another version
    f = fopen(path, "wb");
    fputs("picture=9\r\nvolume=250\nnewer_thing=3\nregion=2\ngarbage\n", f);
    fclose(f);
    CHECK(settings_load(&t, path));
    CHECK(t.picture == PICTURE_WHOLE && t.volume == 60 && t.region == REGION_EU && t.six_buttons);
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    test_keys();
    test_pad();
    test_two_players();
    test_files(argv[1]);
    printf(failed == 0 ? "input, settings and files: ok\n" : "input, settings and files: %d FAILED\n", failed);
    return failed != 0;
}
