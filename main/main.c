// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// PicoDrive on the Tanmatsu: Mega Drive, Master System and Game Gear.
//
// Start-up, the leave path and the picture mailbox are those of
// tanmatsu-port-kit's example (examples/minimal/main/main.c, CC0-1.0).
//
// - The start is the list of files, at the game that was chosen last, or
//   at /sd/roms/megadrive, /sd/roms/sms or /sd/roms/gg (rom_dirs[]).
// - The emulator runs on this task (core 0); the panel, the sound and USB
//   are on core 1 (the kit's defaults).
// - The sound paces the game: every emulated frame writes its samples to the
//   ring, which makes the writer wait when it is full enough. A frame is
//   drawn when the ring is not low, and at least one in four.
// - The YM2612 runs on core 1, one frame behind (components/picodrive/port/
//   pd_fm.c): the sound callback then comes from its task.
// - Battery RAM is written by a task of its own, two seconds after the game
//   last changed it, and when the game is left. The same task writes and
//   reads save states, from and to a copy in memory: the game goes on.
// - While no game runs (the list, a load, the menu) a task keeps the sound
//   ring filled with silence.
// - The power button opens the menu, and so do Esc, Home or Select with
//   Start on a pad, and the right mouse button. The menu is the port kit's
//   (tpk_menu) with PicoDrive's rows (main/gamemenu.c). What is chosen there
//   is kept on the card: for all games in settings.txt, for one game in
//   games/<file name>.txt.
// - A game goes on where it was left: when the menu opens, the machine goes
//   to the card as <name>.resume (beside the game: the saver's task), and
//   the next start of that game reads it. Restart, in Options, starts it
//   from its beginning.
// - A test with nobody at the badge: /sd/picodrive/autorun.txt, see
//   read_autorun().

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "badge_hid_host.h"
#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/power.h"
#include "bsp/rtc.h"
#include "bsp/storage.h"
#include "esp_app_desc.h"
#include "esp_cpu.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "gamemenu.h"
#include "input.h"
#include "menu.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "pd_core.h"
#include "safefile.h"
#include "settings.h"
#include "tpk_audio.h"
#include "tpk_audio_ring.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"
#include "tpk_heartbeat.h"
#include "tpk_menu.h"
#include "tpk_sdlog.h"

static char const TAG[] = "picodrive";

#define SD_ROOT "/sd"
// Log, saves, test files. A test build (make TEST=1, slug test.picodrive)
// has a folder of its own, so that the released app's saves stay as they are.
#ifdef PD_TEST
#define DATA_DIR SD_ROOT "/picodrive-test"
#else
#define DATA_DIR SD_ROOT "/picodrive"
#endif
#define SAVE_DIR  DATA_DIR "/saves"
#define GAMES_DIR DATA_DIR "/games"  // each game's own choices
#define SETTINGS  DATA_DIR "/settings.txt"

// Where the list of files begins when no game was chosen yet: the first of
// these that is there. The first name of each system is the one the README
// gives; the others are what ROM collections for other emulators call the
// same folder.
static const char* const rom_dirs[] = {
    SD_ROOT "/roms/megadrive", SD_ROOT "/roms/genesis", SD_ROOT "/roms/md",       SD_ROOT "/roms/sms",
    SD_ROOT "/roms/mastersystem", SD_ROOT "/roms/gg",   SD_ROOT "/roms/gamegear", SD_ROOT "/roms",
};
#define ROM_DIRS  ((int)(sizeof(rom_dirs) / sizeof(rom_dirs[0])))
#define ROM_TYPES "md bin gen smd sms sg gg zip"

#define NAME_LEN 128

#define MAX_SKIP 3  // at least one frame in four is drawn

// ---- Pictures ---------------------------------------------------------------

static uint16_t* game_pics[3];   // PD_PIC_W x PD_PIC_H
static uint16_t* game_shown[3];  // the part of each that was offered to the panel last
static uint16_t* menu_pics[2];   // MENU_W x MENU_H: the start and "Loading"
static uint16_t* page_pics[2];   // TPK_MENU_W x TPK_MENU_H: the menu
static settings_t settings;
static bool       settings_dirty;  // changed since the file was written

// The game that runs
static struct {
    bool            loaded;
    char            base[NAME_LEN];  // the file's name without folders and ending: the name of its saves
    char            file[NAME_LEN];  // and with its ending: the name of where it was left
    char            dir[sizeof(SAVE_DIR) + 16];  // the folder of its saves
    char            own_path[sizeof(GAMES_DIR) + NAME_LEN + 8];
    game_settings_t own;        // its own choices
    bool            own_dirty;  // changed since the file was written
    int             region;     // own.region as it was loaded with
} game;

static uint16_t* free_menu_pic(void) {
    for (;;) {
        for (int i = 0; i < 2; i++) {
            if (!tpk_display_picture_busy(menu_pics[i])) {
                return menu_pics[i];
            }
        }
        vTaskDelay(1);
    }
}

static void show_menu_pic(uint16_t* pic) {
    tpk_display_set_pixel_aspect(1.0f);
    tpk_display_present_async_sized(pic, MENU_W, MENU_H, MENU_W);
}

// A screen with the title and a message
static void show_message(const char* message) {
    uint16_t* pic = free_menu_pic();
    menu_clear(pic);
    menu_text(pic, 2, 1, MENU_BLUE, "PicoDrive");
    menu_text(pic, 2, 4, MENU_WHITE, message);
    show_menu_pic(pic);
}

// The menu's pictures (tpk_menu_config_t). How long the menu draws into one
// is counted, for a test's record.
static struct {
    int64_t  from;
    uint32_t pages, sum_us, longest_us;
} page_time;

static uint16_t* page_picture(void) {
    for (;;) {
        for (int i = 0; i < 2; i++) {
            if (!tpk_display_picture_busy(page_pics[i])) {
                page_time.from = esp_timer_get_time();
                return page_pics[i];
            }
        }
        vTaskDelay(1);
    }
}

static void page_show(const uint16_t* pic) {
    const uint32_t us = (uint32_t)(esp_timer_get_time() - page_time.from);
    page_time.pages++;
    page_time.sum_us += us;
    if (us > page_time.longest_us) page_time.longest_us = us;
    tpk_display_set_pixel_aspect(1.0f);
    tpk_display_present_async_sized(pic, TPK_MENU_W, TPK_MENU_H, TPK_MENU_W);
}

// Offers the game's picture to the panel.
// Whole pixels: the picture with as many lines around it as make the panel's
// 480 lines a whole multiple (240 lines twice for the Mega Drive and the
// Master System, 160 lines three times for the Game Gear). The lines around
// it are black: the core does not draw there, and a change of mode clears the
// pictures (run_game()).
// Fill the panel: as large as fits, pixels square.
// Television shape: as large as fits with the pixels as wide as a television
// showed them: 8:7 for the 256 pixel modes (Master System, Mega Drive H32),
// 32:35 for the Mega Drive's 320 pixel mode. The Game Gear's own screen had
// square pixels: it stays as it is.
static void show_game_pic(int index) {
    uint16_t* pic = game_pics[index];
    int       x, y, w, h;
    pd_core_geometry(&x, &y, &w, &h);
    int   lines  = h;
    float aspect = 1.0f;  // a pixel's height over its width
    if (settings.picture == PICTURE_WHOLE) {
        int n = 800 / w < 480 / h ? 800 / w : 480 / h;
        if (n < 1) n = 1;
        lines = (480 + n - 1) / n;
        if (lines > PD_PIC_H) lines = PD_PIC_H;
        if (lines < h) lines = h;
        y -= (lines - h) / 2;
        if (y < 0) y = 0;
        if (y + lines > PD_PIC_H) y = PD_PIC_H - lines;
    } else if (settings.picture == PICTURE_TV && pd_core_system() != PD_SYSTEM_GG) {
        aspect = w > 256 ? 35.0f / 32.0f : 7.0f / 8.0f;
    }
    game_shown[index] = pic + y * PD_PIC_W + x;
    tpk_display_set_pixel_aspect(aspect);
    tpk_display_present_async_sized(game_shown[index], (size_t)w, (size_t)lines, PD_PIC_W);
}

// ---- Input ------------------------------------------------------------------

static QueueHandle_t input_queue;
static tpk_device_t  menu_by;  // the device that asked for the menu last

static void set_volume(int volume) {
    if (volume < 0) volume = 0;
    if (volume > 100) volume = 100;
    if (volume != settings.volume) {
        settings.volume = volume;
        settings_dirty  = true;
    }
    tpk_audio_set_volume(volume);
}

// Reads what the keys and the pad did (main/input.c). Returns EV_* bits.
static uint32_t pump_input(void) {
    uint32_t          events = 0;
    bsp_input_event_t event;
    while (input_queue != NULL && xQueueReceive(input_queue, &event, 0) == pdTRUE) {
        events |= input_event(&event);
    }
    if (events & (EV_POWER | EV_ESC)) {
        menu_by = TPK_KEYS;
    }
    badge_hid_state_t usb;
    badge_hid_take_state(&usb, true, true);
    const bool     connected = input_pad_present(usb.device_connected, usb.gamepad_seen);
    const uint32_t pad       = input_gamepad(connected, connected && usb.gamepad.valid ? &usb.gamepad : NULL);
    if (pad & EV_MENU) {
        menu_by = TPK_PAD;
    }
    events |= pad;
    // The right mouse button asks for the menu too
    if (usb.mouse_seen && (usb.mouse_pressed & 2)) {
        menu_by  = TPK_MOUSE;
        events  |= EV_MENU;
    }
    if (events & EV_VOL_UP) set_volume(settings.volume + 5);
    if (events & EV_VOL_DOWN) set_volume(settings.volume - 5);
    tpk_crashlog_progress();  // from the event pump, not from the present call
    return events;
}

static void save_settings(void) {
    if (settings_dirty) {
        const bool ok = settings_save(&settings, SETTINGS);
        ESP_LOGI(TAG, "Settings %s", ok ? "written" : "NOT written");
        settings_dirty = !ok;
    }
    if (game.own_dirty) {
        const bool ok = game_settings_save(&game.own, game.own_path);
        ESP_LOGI(TAG, "%s %s", game.own_path, ok ? "written" : "NOT written");
        game.own_dirty = !ok;
    }
}

// ---- Silence ----------------------------------------------------------------

// While no game runs, nothing writes the sound ring, and the codec would hold
// the last sample: a step when the sound comes back. This task then writes
// silence, after a short slope from that last sample to zero. It is the
// ring's only writer while it is on: quiet(false) waits for it to stop.
static struct {
    TaskHandle_t  task;
    volatile bool on, running;
    int16_t       last[2];  // the last frame that went to the ring
} silence;

static void silence_task(void* arg) {
    (void)arg;
    static int16_t chunk[2 * 256];
    for (;;) {
        if (!silence.on) {
            silence.running = false;
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }
        for (int i = 0; i < 256; i++) {
            chunk[2 * i]     = (int16_t)(silence.last[0] * (255 - i) / 256);
            chunk[2 * i + 1] = (int16_t)(silence.last[1] * (255 - i) / 256);
        }
        silence.last[0] = silence.last[1] = 0;
        tpk_audio_ring_write(chunk, 256);
    }
}

static void quiet(bool on) {
    if (silence.task == NULL || on == silence.on) {
        return;
    }
    if (on) {
        pd_core_sound_drain();  // the other core's last frames first
        silence.running = true;
        silence.on      = true;
        xTaskNotifyGive(silence.task);
    } else {
        silence.on = false;
        while (silence.running) {
            vTaskDelay(1);
        }
    }
}

// ---- Leaving ----------------------------------------------------------------

static void leave(void) {
    tpk_crashlog_pause(true);
    ESP_LOGI(TAG, "Leaving");
    save_settings();
    quiet(false);
    tpk_heartbeat_quit();
    tpk_sdlog_flush();
    tpk_audio_stop();
    if (!tpk_display_present_wait_ms(500)) {
        ESP_LOGW(TAG, "The last picture did not finish in 500 ms");
    }
    // With a device in, badge_hid_deinit() refuses and the power stays on: the
    // restart takes it down.
    if (badge_hid_deinit() == ESP_OK) {
        bsp_power_set_usb_host_boost_enabled(false);
    }
    ESP_LOGI(TAG, "To the launcher");
    tpk_sdlog_flush();
    tpk_sdlog_stop();
    bsp_device_restart_to_launcher();
    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}

static esp_err_t mount_sd_card(void) {
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < 3; attempt++) {
        err = bsp_storage_mount(BSP_STORAGE_TYPE_SDCARD, SD_ROOT);
        if (err == ESP_OK) {
            return ESP_OK;
        }
        ESP_LOGW(TAG, "SD mount attempt %d failed: %s", attempt + 1, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    return err;
}

// ---- Numbers ----------------------------------------------------------------

// Counts since the start, in microseconds where it is a time. The emulator's
// task adds, the heartbeat's task reads.
typedef struct {
    uint32_t frames, drawn;
    uint32_t us_drawn, us_skipped;  // inside the emulator, without the wait for the sound ring
    uint32_t us_m68k, us_z80, us_video, us_fm, us_psg;
} counts_t;
static counts_t counts;
static bool     timing_parts;  // the per-part clock is on (costs time itself)

// The cycle counter of the core that asks: each task that uses it stays on
// its core.
static uint32_t cycles_now(void) {
    return esp_cpu_get_cycle_count();
}

// A frame's sound, from the emulator's task or from the YM2612's on core 1.
// The ring makes the writer wait when it is full enough: the game's pace.
static void sound_out(const int16_t* samples, int frames) {
    if (frames > 0) {
        silence.last[0] = samples[2 * frames - 2];
        silence.last[1] = samples[2 * frames - 1];
    }
    tpk_audio_ring_write(samples, (uint32_t)frames);
}

// "12.3" from microseconds and a count
static void per_frame(char* text, size_t size, uint32_t us, uint32_t n) {
    const uint32_t tenths = n != 0 ? (us / n + 50) / 100 : 0;
    snprintf(text, size, "%u.%u", (unsigned)(tenths / 10), (unsigned)(tenths % 10));
}

// The numbers from `from` to `to`, over `secs` seconds, as one line
static void counts_line(char* text, size_t size, const counts_t* from, const counts_t* to, float secs) {
    const uint32_t frames  = to->frames - from->frames;
    const uint32_t drawn   = to->drawn - from->drawn;
    const uint32_t skipped = frames - drawn;
    char           d[12], s[12], m[12], z[12], v[12], f[12], p[12];
    per_frame(d, sizeof(d), to->us_drawn - from->us_drawn, drawn);
    per_frame(s, sizeof(s), to->us_skipped - from->us_skipped, skipped);
    per_frame(m, sizeof(m), to->us_m68k - from->us_m68k, frames);
    per_frame(z, sizeof(z), to->us_z80 - from->us_z80, frames);
    per_frame(v, sizeof(v), to->us_video - from->us_video, frames);
    per_frame(f, sizeof(f), to->us_fm - from->us_fm, frames);
    per_frame(p, sizeof(p), to->us_psg - from->us_psg, frames);
    int n = snprintf(text, size, "%.1f frames/s, %.1f drawn; ms a frame: drawn %s, not drawn %s",
                     secs > 0.0f ? frames / secs : 0.0f, secs > 0.0f ? drawn / secs : 0.0f, d, s);
    if (timing_parts && n > 0 && (size_t)n < size) {
        snprintf(text + n, size - (size_t)n, "; parts: 68000 %s, Z80 %s, video %s, FM %s%s, PSG %s", m, z, v, f,
                 pd_core_fm_on_other_core() ? " (on core 1, not in the frame)" : "", p);
    } else if (pd_core_fm_on_other_core() && n > 0 && (size_t)n < size) {
        snprintf(text + n, size - (size_t)n, "; FM on core 1 %s", f);
    }
}

static void beat_extra(char* text, size_t size) {
    static counts_t last;
    static int64_t  last_us;
    static uint32_t last_shown;
    const int64_t   now  = esp_timer_get_time();
    const counts_t  c    = counts;
    const float     secs = last_us != 0 ? (now - last_us) / 1e6f : 0.0f;
    tpk_display_stats_t shown;
    tpk_display_get_stats(&shown);
    uint32_t underruns, consumed;
    tpk_audio_ring_stats(&underruns, &consumed);
    counts_line(text, size, &last, &c, secs);
    const size_t n = strlen(text);
    snprintf(text + n, size - n, "; %.1f shown; ring %lu, %lu underruns",
             secs > 0.0f ? (shown.presented - last_shown) / secs : 0.0f, (unsigned long)tpk_audio_ring_level(),
             (unsigned long)underruns);
    last       = c;
    last_us    = now;
    last_shown = shown.presented;
}

// ---- Battery RAM and save states -------------------------------------------

// One task writes the battery RAM and writes and reads the state file, each
// from or to a copy in memory, so that the card is never in a frame.
// A game has SLOTS states, <name>.state (slot 1, as version 0.1 had it) and
// <name>.2.state to <name>.4.state, and <name>.resume: where it was left.
enum { STATE_IDLE, STATE_WRITE, STATE_READ, STATE_WRITTEN, STATE_READ_DONE, STATE_FAILED };
#define SLOT_RESUME 0
static struct {
    SemaphoreHandle_t go;
    volatile bool     sram_busy;
    uint8_t*          sram_copy;
    size_t            sram_size;
    char              sram_path[sizeof(SAVE_DIR) + NAME_LEN + 20];
    volatile uint32_t sram_writes;  // files written since the start
    bool              sram_ok;     // the last write worked
    uint32_t          sram_sum;    // sum_of() what it wrote
    int               state;       // STATE_*, through get_state() and set_state()
    uint8_t*          state_copy;  // PD_STATE_MAX bytes
    size_t            state_size;
    char              state_path[sizeof(SAVE_DIR) + NAME_LEN + 32];
    int               state_slot;  // the slot of the last write or read, or SLOT_RESUME
    bool              state_save;  // it was a write
    bool              resume_ok;   // the last write of where the game was left is on the card
    int               state_ms;    // the card's part of the last write or read
} saver;

// ---- A player by script (a test with nobody at the badge) -------------------

// A job's word keys=... is a row of steps with commas between them, done from
// the moment the game runs:
//   800          wait that many milliseconds
//   power esc up down left right enter back home end f1 f2 f3 f4
//                that key: a press and its release 60 ms later, put into the
//                BSP's queue as its own task does
//   down*3000    the key held that long
//   =x           the letter or digit x
//   shot         the panel's picture to shot<job><a, b, ...>.raw
// A job with such a row runs as a player's game does: with the game's own
// choices, its slots and where it was left. What the saver does and how long
// the menu draws goes to the record. There is no gamepad and no mouse in it:
// those come from USB reports, and nothing here can make one.
static struct {
    int          job;    // the job that a script plays in, or 0
    const char*  steps;
    TaskHandle_t task;
    volatile int shot_due;  // a picture is asked for: its number, from 1
    int          shots;
    volatile bool in_menu;
} player;

// The picture that the script asked for, taken by the task that draws. It
// writes to the card: in play the caller makes a pause of it (run_game()).
static void player_shot(void) {
    if (player.shot_due == 0) {
        return;
    }
    char path[64];
    snprintf(path, sizeof(path), DATA_DIR "/shot%d%c.raw", player.job, 'a' + (player.shot_due - 1) % 26);
    const esp_err_t dumped = tpk_display_dump(path, false);
    tpk_heartbeat_note("job %d picture %s: %s", player.job, path, esp_err_to_name(dumped));
    player.shot_due = 0;
}

static void player_press(const char* name, int hold_ms) {
    static const struct {
        const char*                name;
        bsp_input_navigation_key_t key;
    } keys[] = {
        {"esc", BSP_INPUT_NAVIGATION_KEY_ESC},     {"up", BSP_INPUT_NAVIGATION_KEY_UP},
        {"down", BSP_INPUT_NAVIGATION_KEY_DOWN},   {"left", BSP_INPUT_NAVIGATION_KEY_LEFT},
        {"right", BSP_INPUT_NAVIGATION_KEY_RIGHT}, {"enter", BSP_INPUT_NAVIGATION_KEY_RETURN},
        {"back", BSP_INPUT_NAVIGATION_KEY_BACKSPACE}, {"home", BSP_INPUT_NAVIGATION_KEY_HOME},
        {"end", BSP_INPUT_NAVIGATION_KEY_END},     {"f1", BSP_INPUT_NAVIGATION_KEY_F1},
        {"f2", BSP_INPUT_NAVIGATION_KEY_F2},       {"f3", BSP_INPUT_NAVIGATION_KEY_F3},
        {"f4", BSP_INPUT_NAVIGATION_KEY_F4},
    };
    bsp_input_event_t event = {0};
    if (strcmp(name, "power") == 0) {
        event.type             = INPUT_EVENT_TYPE_ACTION;
        event.args_action.type = BSP_INPUT_ACTION_TYPE_POWER_BUTTON;
    } else if (name[0] == '=') {
        event.type                  = INPUT_EVENT_TYPE_KEYBOARD;
        event.args_keyboard.ascii   = name[1];
        event.args_keyboard.utf8[0] = name[1];
        bsp_input_inject_event(&event);
        return;
    } else {
        event.type = INPUT_EVENT_TYPE_NAVIGATION;
        for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
            if (strcmp(name, keys[i].name) == 0) event.args_navigation.key = keys[i].key;
        }
        if (event.args_navigation.key == BSP_INPUT_NAVIGATION_KEY_NONE) {
            tpk_heartbeat_note("job %d: no key \"%s\"", player.job, name);
            return;
        }
    }
    for (int down = 1; down >= 0; down--) {
        if (event.type == INPUT_EVENT_TYPE_ACTION) {
            event.args_action.state = down;
        } else {
            event.args_navigation.state = down;
        }
        bsp_input_inject_event(&event);
        if (down) vTaskDelay(pdMS_TO_TICKS(hold_ms));
    }
}

static void player_task(void* arg) {
    (void)arg;
    for (const char* c = player.steps; *c != '\0';) {
        char         word[24];
        const size_t n = strcspn(c, ",");
        snprintf(word, sizeof(word), "%.*s", (int)(n < sizeof(word) - 1 ? n : sizeof(word) - 1), c);
        c          += n + (c[n] == ',');
        char* star  = strchr(word, '*');
        if (star != NULL) *star = '\0';
        if (word[0] >= '0' && word[0] <= '9') {
            vTaskDelay(pdMS_TO_TICKS(atoi(word)));
        } else if (strcmp(word, "shot") == 0) {
            vTaskDelay(pdMS_TO_TICKS(150));  // what the step before did is on the panel by then
            player.shot_due = ++player.shots;
            while (player.shot_due != 0) {
                vTaskDelay(pdMS_TO_TICKS(10));
            }
        } else {
            player_press(word, star != NULL ? atoi(star + 1) : 60);
            vTaskDelay(pdMS_TO_TICKS(60));
        }
    }
    // A script that ends inside the menu would hold the test for ever
    for (int i = 0; i < 5 && player.in_menu; i++) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        if (player.in_menu) player_press("power", 60);
    }
    vTaskSuspend(NULL);  // run_game() removes it
}

static void player_start(int job, const char* steps) {
    player.job   = job;
    player.steps = steps;
    player.shots = player.shot_due = 0;
    xTaskCreatePinnedToCore(player_task, "player", 4096, NULL, 2, &player.task, 0);
}

static void player_stop(void) {
    if (player.task != NULL) {
        vTaskDelete(player.task);
        player.task = NULL;
    }
    player.shot_due = 0;  // player.job stays for the record until the game is unloaded
}

// A folder with this many empty files, for the list: a job's word many=500
static void make_many(int count) {
    const int64_t t0   = esp_timer_get_time();
    int           made = 0;
    mkdir(DATA_DIR "/many", 0777);
    for (int i = 0; i < count && i < 1000; i++) {
        char        path[96];
        struct stat st;
        snprintf(path, sizeof(path), DATA_DIR "/many/%c%s %03d.md", 'A' + i * 7 % 26, i % 3 ? "ame" : "ALLEY", i);
        if (stat(path, &st) != 0) {
            FILE* f = fopen(path, "w");
            if (f != NULL) {
                fclose(f);
                made++;
            }
        }
        tpk_crashlog_progress();
    }
    tpk_heartbeat_note("many: %d of %d files made in %d ms", made, count, (int)((esp_timer_get_time() - t0) / 1000));
}

// ... and takes them away again when the jobs are done: the test leaves no
// folder of its own in the player's file list
static void clear_many(void) {
    const int64_t t0   = esp_timer_get_time();
    int           gone = 0;
    DIR*          dir  = opendir(DATA_DIR "/many");
    if (dir == NULL) {
        return;
    }
    // (taking files out of a folder that is being read can skip some: at
    // the end, look again from the start, until none is left)
    for (;;) {
        char           path[96 + 256];
        struct dirent* entry = readdir(dir);
        if (entry == NULL) {
            rewinddir(dir);
            entry = readdir(dir);
            if (entry == NULL) break;
        }
        snprintf(path, sizeof(path), DATA_DIR "/many/%s", entry->d_name);
        if (unlink(path) != 0) break;
        gone++;
        tpk_crashlog_progress();
    }
    closedir(dir);
    const bool empty = rmdir(DATA_DIR "/many") == 0;
    tpk_heartbeat_note("many: %d files taken away in %d ms, the folder is %s", gone,
                       (int)((esp_timer_get_time() - t0) / 1000), empty ? "gone" : "still there");
}

// The bytes summed, to tell one battery RAM from another in a test record
static uint32_t sum_of(const uint8_t* data, size_t size) {
    uint32_t sum = 0;
    for (size_t i = 0; i < size; i++) {
        sum = sum * 31 + data[i];
    }
    return sum;
}

// The state's step is the hand-over between the two tasks: what belongs to
// it (the copy, its size, the time) is written before the step is.
static int get_state(void) {
    return __atomic_load_n(&saver.state, __ATOMIC_SEQ_CST);
}

static void set_state(int state) {
    __atomic_store_n(&saver.state, state, __ATOMIC_SEQ_CST);
}

static void saver_task(void* arg) {
    (void)arg;
    for (;;) {
        xSemaphoreTake(saver.go, portMAX_DELAY);
        if (saver.sram_busy) {
            saver.sram_ok = safefile_write(saver.sram_path, saver.sram_copy, saver.sram_size);
            ESP_LOGI(TAG, "Battery RAM %s: %s", saver.sram_path, saver.sram_ok ? "written" : "NOT written");
            saver.sram_sum  = sum_of(saver.sram_copy, saver.sram_size);
            saver.sram_writes++;
            saver.sram_busy = false;
        }
        const int     op = get_state();
        const int64_t t0 = esp_timer_get_time();
        if (op == STATE_WRITE) {
            const bool ok  = safefile_write(saver.state_path, saver.state_copy, saver.state_size);
            saver.state_ms = (int)((esp_timer_get_time() - t0) / 1000);
            set_state(ok ? STATE_WRITTEN : STATE_FAILED);
        } else if (op == STATE_READ) {
            const long got   = safefile_read(saver.state_path, saver.state_copy, PD_STATE_MAX);
            saver.state_size = got > 0 ? (size_t)got : 0;
            saver.state_ms   = (int)((esp_timer_get_time() - t0) / 1000);
            set_state(got > 0 ? STATE_READ_DONE : STATE_FAILED);
        }
    }
}

// Hands the battery RAM to the saver. `wait`: return when it is on the card.
static void save_sram(bool wait) {
    size_t         size;
    const uint8_t* data = pd_core_sram(&size);
    if (data == NULL || saver.sram_copy == NULL) {
        return;
    }
    while (saver.sram_busy) {
        if (!wait) {
            return;  // the next round takes it
        }
        vTaskDelay(1);
    }
    if (size > 0x20000) size = 0x20000;
    // A game that never wrote leaves it empty: no file for that
    bool used = false;
    for (size_t i = 0; i < size && !used; i++) {
        used = data[i] != 0;
    }
    if (!used) {
        return;
    }
    memcpy(saver.sram_copy, data, size);
    saver.sram_size = size;
    saver.sram_busy = true;
    xSemaphoreGive(saver.go);
    while (wait && saver.sram_busy) {
        vTaskDelay(1);
    }
}

// Returns the bytes read, or -1 without a file
static long load_sram(void) {
    size_t   size;
    uint8_t* data = pd_core_sram(&size);
    if (data == NULL) {
        return -1;
    }
    const long got = safefile_read(saver.sram_path, data, size);
    pd_core_sram_changed();  // the load is not a change
    if (got >= 0) {
        ESP_LOGI(TAG, "Battery RAM %s: %ld bytes read", saver.sram_path, got);
    }
    return got;
}

static void slot_path(char* path, size_t size, int slot) {
    if (slot == SLOT_RESUME) {
        // By the whole file name: a state is of one ROM, and this one is
        // read without the player asking. ("Game.md" and "Game.zip" share
        // their battery RAM and their slots, as they did in 0.1.)
        snprintf(path, size, "%s/%s.resume", game.dir, game.file);
    } else if (slot == 1) {
        snprintf(path, size, "%s/%s.state", game.dir, game.base);
    } else {
        snprintf(path, size, "%s/%s.%d.state", game.dir, game.base, slot);
    }
}

// Starts a state save (a copy now, the card later) or a state load (the card
// now, the game changes when the file is in memory: take_state()). False
// when the one before has not finished, or the copy failed.
static bool start_state(bool save, int slot) {
    if (saver.state_copy == NULL || get_state() != STATE_IDLE) {
        return false;
    }
    if (save) {
        saver.state_size = pd_core_state_to_memory(saver.state_copy, PD_STATE_MAX);
        if (saver.state_size == 0) {
            return false;
        }
    }
    slot_path(saver.state_path, sizeof(saver.state_path), slot);
    saver.state_slot = slot;
    saver.state_save = save;
    if (save && slot == SLOT_RESUME) {
        saver.resume_ok = false;
    }
    set_state(save ? STATE_WRITE : STATE_READ);
    xSemaphoreGive(saver.go);
    return true;
}

// Puts a state into the game. One that fails half-way leaves the game
// half-changed: so the game as it is now is kept, to go back to.
static bool state_into_game(const uint8_t* data, size_t size) {
    saver.resume_ok        = false;  // the game is somewhere else than the card has it
    uint8_t*     back      = heap_caps_malloc(PD_STATE_MAX, MALLOC_CAP_SPIRAM);
    const size_t back_size = back != NULL ? pd_core_state_to_memory(back, PD_STATE_MAX) : 0;
    const bool   ok        = pd_core_state_from_memory(data, size);
    if (!ok && back_size != 0) {
        pd_core_state_from_memory(back, back_size);
    }
    free(back);
    return ok;
}

// What the saver finished since the last call. A state that was read goes
// into the game here.
typedef enum { TOOK_NOTHING, TOOK_SAVED, TOOK_NOT_SAVED, TOOK_LOADED, TOOK_NO_FILE, TOOK_NO_LOAD } took_t;
static took_t take_state(void) {
    const int state = get_state();
    took_t    took  = TOOK_NOTHING;
    if (state == STATE_WRITTEN) {
        took = TOOK_SAVED;
        if (saver.state_slot == SLOT_RESUME) {
            saver.resume_ok = true;
        }
    } else if (state == STATE_READ_DONE) {
        took = state_into_game(saver.state_copy, saver.state_size) ? TOOK_LOADED : TOOK_NO_LOAD;
    } else if (state == STATE_FAILED) {
        took = saver.state_save ? TOOK_NOT_SAVED : TOOK_NO_FILE;
    }
    if (took != TOOK_NOTHING) {
        if (saver.state_slot == SLOT_RESUME) {
            // Holding the power button leaves about half a second for this
            ESP_LOGI(TAG, "Where the game is: %s, %u bytes, %d ms on the card",
                     took == TOOK_SAVED ? "written" : "NOT written", (unsigned)saver.state_size, saver.state_ms);
        }
        if (player.job != 0) {
            static const char* const names[] = {"",       "written",         "NOT written", "read into the game",
                                                "no file", "does NOT load"};
            tpk_heartbeat_note("job %d %s%.0d: %s, %u bytes, %d ms on the card", player.job,
                               saver.state_slot == SLOT_RESUME ? "where the game is" : "slot ",
                               saver.state_slot, names[took], (unsigned)saver.state_size, saver.state_ms);
        }
        set_state(STATE_IDLE);
    }
    return took;
}

// The line for the player; NULL for what needs none (where the game was
// left goes to the card without a word)
static const char* took_line(took_t took, char* text, size_t size) {
    if (took == TOOK_NOTHING || saver.state_slot == SLOT_RESUME) {
        return NULL;
    }
    switch (took) {
        case TOOK_SAVED: snprintf(text, size, "Saved in slot %d", saver.state_slot); break;
        case TOOK_LOADED: snprintf(text, size, "Loaded slot %d", saver.state_slot); break;
        case TOOK_NO_FILE: snprintf(text, size, "Slot %d is empty", saver.state_slot); break;
        case TOOK_NOT_SAVED: snprintf(text, size, "Not saved: the card did not take it"); break;
        default: snprintf(text, size, "Slot %d does not load", saver.state_slot); break;
    }
    return text;
}

// Waits until the saver has done what it was given. Returns what that was.
static took_t wait_for_saver(void) {
    while (get_state() == STATE_WRITE || get_state() == STATE_READ) {
        tpk_crashlog_progress();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return take_state();
}

// ---- The menu's work (gamemenu_host_t) -------------------------------------

// A day and a time as a slot's row shows it. False: the clock was not set
// then, so the time means nothing.
static bool when_text(time_t t, char* text, size_t size) {
    static const char* const months[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                           "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    struct tm                tm;
    if (t < 1735689600 || localtime_r(&t, &tm) == NULL) {  // before 2025
        return false;
    }
    snprintf(text, size, "%d %s %02d:%02d", tm.tm_mday, months[tm.tm_mon % 12], tm.tm_hour, tm.tm_min);
    return true;
}

static bool menu_slot(int slot, char* text, size_t size) {
    char   path[sizeof(saver.state_path)];
    time_t when;
    slot_path(path, sizeof(path), slot);
    if (!safefile_when(path, &when)) {
        return false;
    }
    if (!when_text(when, text, size)) {
        snprintf(text, size, "saved");
    }
    return true;
}

static const char* menu_save(int slot) {
    // Where the game was left may be on its way to the card. Nothing else
    // can be: what F2 or F3 began was waited for when the menu opened.
    wait_for_saver();
    if (!start_state(true, slot)) {
        return "Not saved: no memory for it";
    }
    return wait_for_saver() == TOOK_SAVED ? NULL : "Not saved: the card did not take it";
}

static const char* menu_load(int slot) {
    wait_for_saver();
    if (!start_state(false, slot)) {
        return "Not loaded: no memory for it";
    }
    switch (wait_for_saver()) {
        case TOOK_LOADED: return NULL;
        case TOOK_NO_FILE: return "This slot is empty";
        default: return "This state does not load";
    }
}

static void menu_changed(bool own) {
    if (own) {
        game.own_dirty = true;
    } else {
        settings_dirty = true;
    }
    if (own && game.loaded && game.own.region != game.region) {
        // The game runs on as the machine it was loaded as, and starts the
        // next time as another: where it is now is nothing to go on from
        // then. It goes from the card now, not when the game is left: the
        // power may be gone before that.
        char path[sizeof(saver.state_path)];
        wait_for_saver();
        slot_path(path, sizeof(path), SLOT_RESUME);
        safefile_remove(path);
        saver.resume_ok = false;
    }
    tpk_audio_set_volume(settings.volume);
    if (game.loaded) {
        pd_core_six_buttons(game.own.six_buttons && pd_core_system() == PD_SYSTEM_MD);
        pd_core_fast_renderer(settings.fast);
        input_two_players(game.own.two_players);
    }
}

static void menu_idle(void) {
    tpk_crashlog_progress();  // the menu waits for the player: that is no stall
    player_shot();
}

static tpk_menu_config_t menu_config = {
    .machine = "",
    .picture = page_picture,
    .show    = page_show,
    .volume  = gamemenu_volume_key,
    .idle    = menu_idle,
    .root    = SD_ROOT,
    // (no accent and no mark: the common blue of all emulators)
};

// ---- A test with nobody at the badge ----------------------------------------

// /sd/picodrive/autorun.txt, removed when it is read:
//   run
//   set picture=2 volume=40
//   /sd/picodrive/test/some.sms
//   20 pad=300:80:4,600:10:4 skip=1 fit six parts
//   /sd/picodrive/test/other.md
//   30
// Each ROM runs for that many seconds, then the picture on the panel goes to
// /sd/picodrive/shot<n>.raw and a line with the numbers to record.txt.
// pad=frame:mask:frames presses pad bits (hex, PD_*) from a frame on;
// skip=n draws one frame in n+1, whatever the sound ring says (skip=999:
// none); fit fills the panel and tv is the television shape; six is the
// six-button pad; parts times the 68000, Z80, video and sound by themselves;
// fm0 keeps the YM2612 on the emulator's core; fast is the fast renderer;
// region=n is the machine (1 America, 2 Europe, 3 Japan); state saves a
// state at half the time and loads it at three quarters; menu opens the menu
// at a third of the time, for two seconds, and writes its picture to
// shot<n>m.raw; keys=... is a player by script (player_task()); many=500
// makes a folder with that many empty files for the list.
// A "set" line changes settings as the menu does (the names of
// settings.txt): they are written to the card and stay.
#define MAX_JOBS 6
#define MAX_PADS 16
typedef struct {
    char path[200];
    int  seconds;
    int  skip;  // -1: by the sound ring
    int  region;
    bool fit, tv, six, parts, fm0, fast, state, menu;
    char keys[700];  // a player by script (player_task())
    int  many;       // make this many files for the list first
    int  pads;
    struct {
        uint32_t frame, mask, len;
    } pad[MAX_PADS];
} job_t;
static job_t* jobs;
static int    job_count;
static bool   autorun;  // there was a test file, with or without ROMs

static void read_autorun(void) {
    FILE* f = fopen(DATA_DIR "/autorun.txt", "r");
    if (f == NULL) {
        return;
    }
    jobs = heap_caps_calloc(MAX_JOBS, sizeof(job_t), MALLOC_CAP_SPIRAM);
    static char line[900];  // a player's script is long
    bool        run = false;
    while (jobs != NULL && fgets(line, sizeof(line), f) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        if (!run) {
            run = strcmp(line, "run") == 0;
            if (!run) break;
            autorun = true;
            continue;
        }
        if (strncmp(line, "set ", 4) == 0) {
            for (char* word = strtok(line + 4, " "); word != NULL; word = strtok(NULL, " ")) {
                char* eq = strchr(word, '=');
                if (eq == NULL) continue;
                *eq             = '\0';
                const int value = atoi(eq + 1);
                if (strcmp(word, "picture") == 0 && value >= 0 && value < PICTURE_MODES) settings.picture = value;
                if (strcmp(word, "volume") == 0 && value >= 0 && value <= 100) settings.volume = value;
                if (strcmp(word, "region") == 0 && value >= 0 && value < REGION_MODES) settings.region = value;
                if (strcmp(word, "six_buttons") == 0) settings.six_buttons = value != 0;
                if (strcmp(word, "two_players") == 0) settings.two_players = value != 0;
                if (strcmp(word, "fast") == 0) settings.fast = value != 0;
                settings_dirty = true;
            }
            continue;
        }
        if (line[0] == '/') {
            if (job_count == MAX_JOBS) break;
            job_t* j = &jobs[job_count++];
            snprintf(j->path, sizeof(j->path), "%.199s", line);
            j->seconds = 20;
            j->skip    = -1;
            continue;
        }
        if (job_count == 0) continue;
        job_t* j = &jobs[job_count - 1];
        for (char* word = strtok(line, " "); word != NULL; word = strtok(NULL, " ")) {
            if (word[0] >= '0' && word[0] <= '9') {
                j->seconds = atoi(word);
            } else if (strncmp(word, "skip=", 5) == 0) {
                j->skip = atoi(word + 5);
            } else if (strncmp(word, "region=", 7) == 0) {
                j->region = atoi(word + 7);
            } else if (strcmp(word, "fit") == 0) {
                j->fit = true;
            } else if (strcmp(word, "tv") == 0) {
                j->tv = true;
            } else if (strcmp(word, "six") == 0) {
                j->six = true;
            } else if (strcmp(word, "parts") == 0) {
                j->parts = true;
            } else if (strcmp(word, "fm0") == 0) {
                j->fm0 = true;
            } else if (strcmp(word, "fast") == 0) {
                j->fast = true;
            } else if (strcmp(word, "state") == 0) {
                j->state = true;
            } else if (strcmp(word, "menu") == 0) {
                j->menu = true;
            } else if (strncmp(word, "keys=", 5) == 0) {
                snprintf(j->keys, sizeof(j->keys), "%s", word + 5);
            } else if (strncmp(word, "many=", 5) == 0) {
                j->many = atoi(word + 5);
            } else if (strncmp(word, "pad=", 4) == 0) {
                const char* p = word + 4;
                while (*p != '\0' && j->pads < MAX_PADS) {
                    unsigned frame = 0, mask = 0, len = 0;
                    int      used = 0;
                    if (sscanf(p, "%u:%x:%u%n", &frame, &mask, &len, &used) < 3) break;
                    j->pad[j->pads].frame = frame;
                    j->pad[j->pads].mask  = mask;
                    j->pad[j->pads].len   = len;
                    j->pads++;
                    p += used;
                    if (*p == ',') p++;
                }
            }
        }
    }
    fclose(f);
    remove(DATA_DIR "/autorun.txt");
    ESP_LOGI(TAG, "AUTORUN %d ROM(s)", job_count);
}

// ---- The game ---------------------------------------------------------------

enum {
    GAME_TO_LIST,      // it did not load, or its test is over
    GAME_TO_LAUNCHER,  // Leave
    GAME_OTHER,        // another file was chosen: it is in `path`
    GAME_RESTART,      // this one again, from its beginning
};

static const char* system_name(void) {
    switch (pd_core_system()) {
        case PD_SYSTEM_MD: return "Mega Drive";
        case PD_SYSTEM_SMS: return "Master System";
        case PD_SYSTEM_GG: return "Game Gear";
        default: return "?";
    }
}

// The file name without folders and ending, for the save files
static void base_name(char* out, size_t size, const char* path) {
    const char* slash = strrchr(path, '/');
    snprintf(out, size, "%s", slash != NULL ? slash + 1 : path);
    char* dot = strrchr(out, '.');
    if (dot != NULL && dot != out) {
        *dot = '\0';
    }
}

// Runs a ROM until the player leaves it, or for a job's seconds. `path` is
// in and out: another game that the player chose in the menu comes back in
// it (GAME_OTHER). `fresh`: from its beginning, not from where it was left.
static int run_game(char* path, size_t path_size, const job_t* job, int job_number, bool fresh) {
    const char* file_name = strrchr(path, '/');
    file_name             = file_name != NULL ? file_name + 1 : path;
    base_name(game.base, sizeof(game.base), path);
    snprintf(game.file, sizeof(game.file), "%s", file_name);
    const char* const base = game.base;
    // A job with a script runs as a player's game does
    const bool as_player = job == NULL || job->keys[0] != '\0';
    char              text[NAME_LEN + 40];
    snprintf(text, sizeof(text), "Loading\n%.44s", base);
    show_message(text);
    ESP_LOGI(TAG, "Loading %s", path);
    tpk_sdlog_flush();

    // The game's own choices: its file, or what settings.txt has for all
    // games. A job has its own, for as long as it runs.
    const settings_t kept       = settings;
    const bool       kept_dirty = settings_dirty;
    if (job != NULL) {
        settings.picture     = job->tv ? PICTURE_TV : job->fit ? PICTURE_FIT : PICTURE_WHOLE;
        settings.six_buttons = job->six;
        settings.fast        = job->fast;
        settings.region      = job->region;
    }
    snprintf(game.own_path, sizeof(game.own_path), GAMES_DIR "/%.*s.txt", NAME_LEN - 1, file_name);
    const bool own_found = game_settings_load(&game.own, &settings, as_player ? game.own_path : "");
    game.own_dirty       = false;
    game.region          = game.own.region;
    pd_core_fast_renderer(settings.fast);
    pd_core_region(settings_region_for_file(game.own.region, file_name));
    pd_core_fm_other_core(job == NULL || !job->fm0);
    const int64_t load_start = esp_timer_get_time();
    const char*   error      = pd_core_load(path);
    if (error != NULL) {
        ESP_LOGE(TAG, "%s: %s", path, error);
        settings       = kept;
        settings_dirty = kept_dirty;
        if (job != NULL) {
            tpk_heartbeat_note("job %d %s: NOT loaded: %s", job_number, base, error);
            return GAME_TO_LIST;
        }
        tpk_sdlog_flush();
        menu_config.machine = "";
        gamemenu_not_loaded(base, error);
        return GAME_TO_LIST;
    }
    game.loaded = true;
    const bool mega_drive = pd_core_system() == PD_SYSTEM_MD;
    pd_core_six_buttons(game.own.six_buttons && mega_drive);
    input_two_players(game.own.two_players);
    menu_config.machine = system_name();
    gamemenu_keys(mega_drive, &menu_config.keys, &menu_config.key_count);
    timing_parts = job != NULL && job->parts;
    pd_core_time_parts(timing_parts);
    // A folder for each system: the same name on two of them is two games
    snprintf(game.dir, sizeof(game.dir), SAVE_DIR "/%s",
             mega_drive ? "megadrive" : pd_core_system() == PD_SYSTEM_SMS ? "sms" : "gg");
    mkdir(game.dir, 0777);
    snprintf(saver.sram_path, sizeof(saver.sram_path), "%s/%s.srm", game.dir, base);
    const long sram_read = load_sram();
    if (job != NULL) {
        size_t         size;
        const uint8_t* data = pd_core_sram(&size);
        if (data == NULL) {
            tpk_heartbeat_note("job %d battery RAM: the cartridge has none", job_number);
        } else {
            tpk_heartbeat_note("job %d battery RAM: %ld bytes read from the card (-1: no file), %u in the cartridge, "
                               "first bytes %u %u, sum %08lx",
                               job_number, sram_read, (unsigned)size, (unsigned)data[0], (unsigned)data[1],
                               (unsigned long)sum_of(data, size));
        }
    }
    // Where the game was left. The battery RAM is not part of a state: what
    // the card has of it stays.
    bool resumed = false;
    char resume_path[sizeof(saver.state_path)];
    slot_path(resume_path, sizeof(resume_path), SLOT_RESUME);
    saver.resume_ok = false;
    if (as_player && fresh) {
        safefile_remove(resume_path);
    } else if (as_player && saver.state_copy != NULL) {
        const long got = safefile_read(resume_path, saver.state_copy, PD_STATE_MAX);
        if (got > 0) {
            resumed = state_into_game(saver.state_copy, (size_t)got);
            ESP_LOGI(TAG, "Where it was left, %ld bytes: %s", got, resumed ? "the game goes on there" : "does NOT load");
            if (job != NULL) {
                tpk_heartbeat_note("job %d where it was left, %ld bytes: %s", job_number, got,
                                   resumed ? "the game goes on there" : "does NOT load");
            }
            if (!resumed) {
                safefile_remove(resume_path);
                pd_core_reset();
            }
        }
    }
    ESP_LOGI(TAG, "Own choices %s: region %d, six buttons %d, two players %d, slot %d",
             own_found ? "read" : "not on the card", game.own.region, game.own.six_buttons, game.own.two_players,
             game.own.slot);
    uint32_t fps_num, fps_den;
    pd_core_fps(&fps_num, &fps_den);
    const int load_ms = (int)((esp_timer_get_time() - load_start) / 1000);
    ESP_LOGI(TAG, "%s, %s, %u frames a second, loaded in %d ms; PSRAM %u free, internal %u free", system_name(),
             pd_core_pal() ? "PAL" : "NTSC", (unsigned)(fps_num / fps_den), load_ms,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    tpk_sdlog_flush();

    const uint32_t cycles_per_us = esp_rom_get_cpu_ticks_per_us();
    const counts_t at_start      = counts;
    const int64_t  start_us      = esp_timer_get_time();
    int64_t        paused_us     = 0;  // in the menu
    uint32_t       frame         = 0;
    int            skipped       = 0;  // frames in a row that were not drawn
    int            clear         = 3;  // pictures still to clear before they are drawn into
    int            last_geometry[4] = {0, 0, 0, 0};
    int            sram_frames   = 0;  // frames since the game last wrote its battery RAM; 0: nothing to save
    int            result        = GAME_TO_LIST;
    const char*    toast         = NULL;  // a line over the picture
    int            toast_frames  = 0;
    char           toast_text[48];
    uint32_t       resume_frame  = UINT32_MAX;  // the frame that went to the card as where the game was left
    int            state_step    = 0;  // of a job's state test
    int64_t        state_t0      = 0;
    int            state_ms      = 0;
    bool           state_ok      = false;
    uint32_t       sram_noted    = saver.sram_writes;
    bool           menu_done     = false;
    uint32_t       worst_us      = 0;  // the longest drawn frame
    uint32_t       over_budget   = 0;  // drawn frames that took longer than a frame lasts
    const uint32_t budget_us     = 1000000u * fps_den / fps_num;
    // A button that chose the game in the list is still down: it is not for
    // the game (the pad's bottom button is B).
    input_reset();
    pump_input();
    uint32_t ignore[2] = {input_pad(0), input_pad(1)};
    uint32_t underruns_before, consumed;
    tpk_audio_ring_stats(&underruns_before, &consumed);
    if (resumed) {
        toast        = "Where you left off";  // 20 letters fit the Game Gear's picture
        toast_frames = 120;
    }

    gamemenu_host_t host = {
        .game       = base,
        .mega_drive = mega_drive,
        .all        = &settings,
        .own        = &game.own,
        .path       = path,
        .path_size  = path_size,
        .types      = ROM_TYPES,
        .slot       = menu_slot,
        .save       = menu_save,
        .load       = menu_load,
        .changed    = menu_changed,
    };

    if (job != NULL && job->keys[0] != '\0') {
        player_start(job_number, job->keys);
    }
    quiet(false);
    for (;;) {
        if (player.shot_due != 0) {
            // A test's picture goes to the card from this task (the picture
            // must not change under the write): 0.2 to 0.6 s in which the
            // game stands still. So it is a pause as the menu is one:
            // silence in the ring meanwhile, and the time is not the game's.
            // Without that the ring ran dry at every picture in play, and
            // those were all the "underruns in play" of the badge runs of
            // 2026-12-28 (8 to 33 a picture, by its size and the card).
            const int64_t t0 = esp_timer_get_time();
            quiet(true);
            player_shot();
            quiet(false);
            paused_us += esp_timer_get_time() - t0;
        }
        const uint32_t ev        = pump_input();
        bool           open_menu = as_player && (ev & (EV_POWER | EV_ESC | EV_MENU)) != 0;
        if (!as_player && (ev & EV_POWER)) {
            result = GAME_TO_LAUNCHER;  // a test with somebody at the badge after all
            break;
        }
        if (as_player) {
            if (ev & (EV_F2 | EV_F3)) {
                const bool save = (ev & EV_F2) != 0;
                if (!start_state(save, game.own.slot)) {
                    toast        = "The card is busy";
                    toast_frames = 90;
                }
            }
            if (ev & EV_F4) {
                settings.picture = (settings.picture + 1) % PICTURE_MODES;
                settings_dirty   = true;
                clear            = 3;
                snprintf(toast_text, sizeof(toast_text), "Picture: %s", settings_picture_name(settings.picture));
                toast        = toast_text;
                toast_frames = 90;
            }
            if (ev & (EV_VOL_UP | EV_VOL_DOWN)) {
                snprintf(toast_text, sizeof(toast_text), "Volume %d", settings.volume);
                toast        = toast_text;
                toast_frames = 60;
            }
        }
        const int64_t run_us = esp_timer_get_time() - start_us - paused_us;
        char          dump[64];
        dump[0] = '\0';
        if (job != NULL && job->menu && !menu_done && run_us > (int64_t)job->seconds * 333333) {
            snprintf(dump, sizeof(dump), DATA_DIR "/shot%dm.raw", job_number);
            open_menu = true;
            menu_done = true;
        }
        if (open_menu) {
            // The game stands still while the menu shows
            const int64_t t0 = esp_timer_get_time();
            quiet(true);
            input_reset();  // the machine lets go of every key
            gamemenu_did_t did = GAMEMENU_BACK;
            if (dump[0] != '\0') {
                // Nobody is at the badge: the menu for two seconds, and its picture
                gamemenu_show(&host);
                vTaskDelay(pdMS_TO_TICKS(2000));
                tpk_display_dump(dump, false);
            } else {
                // Holding the power button cuts the power half a second
                // later: the battery RAM and where the game is go to the
                // card now, beside the menu.
                while (saver.sram_busy) {
                    vTaskDelay(1);  // the write of two seconds after a change: this one must not be lost behind it
                }
                if (sram_frames != 0 || pd_core_sram_changed()) {
                    save_sram(false);
                    sram_frames = 0;
                }
                // What F2 or F3 began just before is finished first: the
                // saver does one state at a time, and a state that F3 read
                // belongs in the game before where the game is goes out
                const char* line = took_line(wait_for_saver(), toast_text, sizeof(toast_text));
                if (line != NULL) {
                    toast        = line;
                    toast_frames = 90;
                }
                if (game.own.region == game.region && start_state(true, SLOT_RESUME)) {
                    resume_frame = frame;
                }
                memset(&page_time, 0, sizeof(page_time));
                tpk_menu_device(menu_by);
                player.in_menu = true;
                did            = gamemenu_run(&host);
                player.in_menu = false;
                save_settings();
                if (job != NULL && page_time.pages != 0) {
                    tpk_heartbeat_note("job %d menu: %u pictures drawn, %u us each, the longest %u us", job_number,
                                       (unsigned)page_time.pages, (unsigned)(page_time.sum_us / page_time.pages),
                                       (unsigned)page_time.longest_us);
                }
            }
            paused_us += esp_timer_get_time() - t0;
            if (did == GAMEMENU_LEAVE) {
                result = GAME_TO_LAUNCHER;
                break;
            }
            if (did == GAMEMENU_OTHER) {
                result = GAME_OTHER;
                break;
            }
            if (did == GAMEMENU_RESTART) {
                result = GAME_RESTART;
                break;
            }
            if (host.toast[0] != '\0') {
                toast        = host.toast;
                toast_frames = 90;
            }
            // A button that closed the menu is still down: its press is not
            // for the game, and not for the menu again.
            pump_input();
            ignore[0] = input_pad(0);
            ignore[1] = input_pad(1);
            clear     = 3;
            quiet(false);
            continue;
        }

        if (job != NULL && job->state) {
            // A state to the card and back, with the time each takes
            if ((state_step == 0 && run_us > (int64_t)job->seconds * 500000) ||
                (state_step == 2 && run_us > (int64_t)job->seconds * 750000)) {
                // No note here: the record is on the card too, and its write
                // would wait for the saver's, with the game.
                state_t0 = esp_timer_get_time();
                state_ok = start_state(state_step == 0, 1);
                state_ms = (int)((esp_timer_get_time() - state_t0) / 1000);
                state_step++;
            }
        }
        {
            const int64_t t0   = esp_timer_get_time();
            const char*   done = took_line(take_state(), toast_text, sizeof(toast_text));
            if (done != NULL) {
                toast        = done;
                toast_frames = 90;
                ESP_LOGI(TAG, "%s (%d ms on the card)", done, saver.state_ms);
                if (job != NULL) {
                    tpk_heartbeat_note("job %d: %s (%u bytes): %d ms in the game's frame at the start (%s) and %d ms "
                                       "at the end, %d ms on the card beside the game, %d ms in all",
                                       job_number, done, (unsigned)saver.state_size, state_ms,
                                       state_ok ? "started" : "NOT started", (int)((esp_timer_get_time() - t0) / 1000),
                                       saver.state_ms, (int)((esp_timer_get_time() - state_t0) / 1000));
                    state_step++;
                }
            }
        }

        for (int p = 0; p < 2; p++) {
            const uint32_t down = input_pad(p);
            ignore[p]          &= down;
            uint32_t pad        = down & ~ignore[p];
            if (job != NULL) {
                pad = 0;
                for (int i = 0; p == 0 && i < job->pads; i++) {
                    if (frame >= job->pad[i].frame && frame < job->pad[i].frame + job->pad[i].len) {
                        pad |= job->pad[i].mask;
                    }
                }
            }
            pd_core_set_pad(p, pad);
        }

        // Draw this frame? Not when the sound is behind, but at least one in
        // MAX_SKIP + 1, and only into a picture the panel does not hold.
        bool draw = !tpk_audio_ring_low() || skipped >= MAX_SKIP;
        if (job != NULL && job->skip >= 0) {
            draw = skipped >= job->skip;
        }
        int index = -1;
        if (draw) {
            for (int i = 0; i < 3 && index < 0; i++) {
                const int candidate = (int)((frame + (uint32_t)i) % 3);
                if (game_shown[candidate] == NULL || !tpk_display_picture_busy(game_shown[candidate])) {
                    index = candidate;
                }
            }
        }
        if (index >= 0 && clear > 0) {
            // After a change of mode: the lines around the picture are black
            memset(game_pics[index], 0, PD_PIC_W * PD_PIC_H * sizeof(uint16_t));
        }

        pd_core_frame(index >= 0 ? game_pics[index] : NULL);
        const uint32_t us = pd_core_frame_time() / cycles_per_us;

        if (index >= 0) {
            int g[4];
            pd_core_geometry(&g[0], &g[1], &g[2], &g[3]);
            if (toast_frames > 0 && toast != NULL) {
                menu_text_px(game_pics[index] + g[1] * PD_PIC_W + g[0], PD_PIC_W, g[2], g[3], 8, g[3] - 16, MENU_YELLOW,
                             toast);
            }
            if (memcmp(g, last_geometry, sizeof(g)) != 0) {
                ESP_LOGI(TAG, "Picture %dx%d at %d,%d", g[2], g[3], g[0], g[1]);
                memcpy(last_geometry, g, sizeof(g));
                clear = 3;  // this one too: it was drawn with the old mode's lines around it
            } else {
                if (clear > 0) clear--;
                show_game_pic(index);
            }
            counts.drawn++;
            counts.us_drawn += us;
            skipped          = 0;
            if (us > worst_us) worst_us = us;
            if (us > budget_us) over_budget++;
        } else {
            counts.us_skipped += us;
            skipped++;
        }
        if (toast_frames > 0) toast_frames--;
        counts.frames++;
        frame++;
        {
            pd_core_times_t t;
            pd_core_take_times(&t);
            counts.us_m68k  += (uint32_t)(t.m68k / cycles_per_us);
            counts.us_z80   += (uint32_t)(t.z80 / cycles_per_us);
            counts.us_video += (uint32_t)(t.video / cycles_per_us);
            counts.us_fm    += (uint32_t)(t.fm / cycles_per_us);
            counts.us_psg   += (uint32_t)(t.psg / cycles_per_us);
        }
        tpk_heartbeat_frame();

        // Battery RAM: two seconds after the last write, by the saver's task
        if ((frame & 15) == 0) {
            if (pd_core_sram_changed()) {
                sram_frames = 16;
            } else if (sram_frames != 0) {
                sram_frames += 16;
                if (sram_frames > 120 && !saver.sram_busy) {
                    save_sram(false);
                    sram_frames = 0;
                }
            }
        }

        if (job != NULL && saver.sram_writes != sram_noted && !saver.sram_busy) {
            sram_noted = saver.sram_writes;
            tpk_heartbeat_note("job %d battery RAM %s in play, beside the game: sum %08lx", job_number,
                               saver.sram_ok ? "written" : "NOT written", (unsigned long)saver.sram_sum);
        }
        if (job != NULL && run_us > (int64_t)job->seconds * 1000000) {
            break;
        }
    }
    quiet(true);

    // The numbers of this run, and for a job the picture
    const counts_t at_end = counts;
    const float    secs   = (esp_timer_get_time() - start_us - paused_us) / 1e6f;
    char           line[280];
    counts_line(line, sizeof(line), &at_start, &at_end, secs);
    uint32_t underruns;
    tpk_audio_ring_stats(&underruns, &consumed);
    ESP_LOGI(TAG, "%s (%s): %u frames in %.1f s: %s; %lu underruns in play", base, system_name(),
             (unsigned)(at_end.frames - at_start.frames), secs, line, (unsigned long)(underruns - underruns_before));
    if (job != NULL) {
        char shot[64];
        snprintf(shot, sizeof(shot), DATA_DIR "/shot%d.raw", job_number);
        const esp_err_t dumped = tpk_display_dump(shot, false);
        tpk_heartbeat_note("job %d %s (%s %s, picture %s%s%s, loaded in %d ms): %u frames in %.1f s: %s", job_number,
                           base, system_name(), pd_core_pal() ? "50 Hz" : "60 Hz",
                           settings_picture_name(settings.picture), job->fast ? ", fast renderer" : "",
                           job->skip >= 0 ? ", fixed skip" : "", load_ms, (unsigned)(at_end.frames - at_start.frames),
                           secs, line);
        tpk_heartbeat_note("job %d: longest drawn frame %u.%u ms, %u of %u drawn frames over %u.%u ms; "
                           "%lu underruns in play; %s: %s",
                           job_number, (unsigned)(worst_us / 1000), (unsigned)(worst_us % 1000 / 100),
                           (unsigned)over_budget, (unsigned)(at_end.drawn - at_start.drawn),
                           (unsigned)(budget_us / 1000), (unsigned)(budget_us % 1000 / 100),
                           (unsigned long)(underruns - underruns_before), shot, esp_err_to_name(dumped));
    }
    player_stop();
    wait_for_saver();  // a state on its way to the card
    if (as_player) {
        // Where the game was left: on the card since the menu opened, if the
        // card took it then. A game that restarts, or whose region changed
        // (another machine than this state is of), starts from its beginning.
        char resume_path[sizeof(saver.state_path)];
        slot_path(resume_path, sizeof(resume_path), SLOT_RESUME);
        if (result == GAME_RESTART || game.own.region != game.region) {
            safefile_remove(resume_path);
        } else if (!(saver.resume_ok && resume_frame == frame)) {
            const bool ok = start_state(true, SLOT_RESUME) && wait_for_saver() == TOOK_SAVED;
            ESP_LOGI(TAG, "Where it was left: %s", ok ? "written" : "NOT written");
        }
    }
    while (saver.sram_busy) {
        vTaskDelay(1);  // a battery save on its way: the next game changes the saver's paths
    }
    if (sram_frames != 0 || pd_core_sram_changed()) {
        save_sram(true);
        if (job != NULL) {
            size_t         size;
            const uint8_t* data = pd_core_sram(&size);
            tpk_heartbeat_note("job %d battery RAM %s: first bytes %u %u, sum %08lx", job_number,
                               saver.sram_ok ? "written" : "NOT written", data != NULL ? (unsigned)data[0] : 0,
                               data != NULL ? (unsigned)data[1] : 0,
                               (unsigned long)(data != NULL ? sum_of(data, size) : 0));
        }
    }
    tpk_display_present_wait_ms(500);  // the panel may hold a picture of the game
    pd_core_unload();
    game.loaded         = false;
    menu_config.machine = "";
    for (int i = 0; i < 3; i++) {
        game_shown[i] = NULL;
    }
    if (job != NULL) {
        settings       = kept;
        settings_dirty = kept_dirty;
    }
    save_settings();
    tpk_sdlog_flush();
    player.job = 0;
    return result;
}

// ---- The start --------------------------------------------------------------

// The BSP reads every key and the power button in one task with priority 0:
// in a game that leaves a core no time, it would not run and no key would
// arrive. The volume-down key comes by way of the timer task (priority 1).
// Both go above the emulator, the drawing and the sound.
static void raise_key_tasks(void) {
    char name[configMAX_TASK_NAME_LEN];  // FreeRTOS cuts the name to this
    strlcpy(name, "Tanmatsu coprocessor interrupt task", sizeof(name));
    TaskHandle_t reader = xTaskGetHandle(name);
    if (reader != NULL) {
        vTaskPrioritySet(reader, 7);
    }
    ESP_LOGI(TAG, "Keyboard task: %s", reader != NULL ? "raised" : "NOT FOUND");
    vTaskPrioritySet(xTimerGetTimerDaemonTaskHandle(), 7);
}

// The clock, for the day and time on a slot's row: the system's time from the
// badge's clock, in the time zone that the launcher keeps.
static void set_clock(void) {
    char         zone[64] = "";
    nvs_handle_t nvs;
    if (nvs_open("system", NVS_READONLY, &nvs) == ESP_OK) {
        size_t size = sizeof(zone);
        if (nvs_get_str(nvs, "tz", zone, &size) != ESP_OK) {
            zone[0] = '\0';
        }
        nvs_close(nvs);
    }
    if (zone[0] != '\0') {
        setenv("TZ", zone, 1);
        tzset();
    }
    const esp_err_t res = bsp_rtc_update_time();
    char            now[24];
    ESP_LOGI(TAG, "Clock: %s (%s), time zone %s", when_text(time(NULL), now, sizeof(now)) ? now : "not set",
             esp_err_to_name(res), zone[0] != '\0' ? zone : "not set: UTC");
}

// Where the list of files begins: the file that was chosen last, else the
// first folder of ROMs that is there. False: there is none of those.
static bool start_path(char* path, size_t size) {
    struct stat st;
    if (settings.game[0] != '\0' && stat(settings.game, &st) == 0) {
        snprintf(path, size, "%s", settings.game);
        return true;
    }
    for (int i = 0; i < ROM_DIRS; i++) {
        if (stat(rom_dirs[i], &st) == 0 && S_ISDIR(st.st_mode)) {
            snprintf(path, size, "%s", rom_dirs[i]);
            return true;
        }
    }
    snprintf(path, size, "%s", SD_ROOT);
    return false;
}

void app_main(void) {
    const bool crashed = tpk_crashlog_pending();
#if !CONFIG_TPK_CRASHLOG
    if (tpk_crashlog_previous_reset_crashed()) {
        bsp_device_restart_to_launcher();
    }
#endif

    esp_err_t res = nvs_flash_init();
    if (res == ESP_ERR_NVS_NO_FREE_PAGES || res == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    const bsp_configuration_t bsp_configuration = {
        .display =
            {
                .requested_color_format = BSP_DISPLAY_COLOR_FORMAT_16_565RGB,
                .num_fbs                = 2,  // the PPA draws into one while the other is on screen
            },
    };
    res = bsp_device_initialize(&bsp_configuration);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize the BSP: %s", esp_err_to_name(res));
        return;
    }

    const bool have_card = mount_sd_card() == ESP_OK;
    if (have_card) {
        mkdir(DATA_DIR, 0777);
        mkdir(SAVE_DIR, 0777);
        mkdir(GAMES_DIR, 0777);
        tpk_sdlog_start(DATA_DIR "/log.txt", DATA_DIR "/log.old.txt");
    }
    esp_log_level_set("BADGE_HID_HOST", ESP_LOG_WARN);

    const esp_app_desc_t* app = esp_app_get_description();
    char                  elf[17];
    esp_app_get_elf_sha256(elf, sizeof(elf));
    ESP_LOGI(TAG, "PicoDrive for the Tanmatsu %s, ELF %s", app->version, elf);

    // After a crash or a stall the report goes to a file too: a release has
    // no log. Without a card it only goes to the log.
    tpk_crashlog_report_file(DATA_DIR "/crash.txt");
    tpk_crashlog_report_stall();
    tpk_sdlog_flush();
    if (crashed) {
        if (have_card) {
            tpk_heartbeat_note_crash(DATA_DIR "/record.txt");
        }
        tpk_sdlog_stop();
        bsp_device_restart_to_launcher();
        return;
    }
    tpk_crashlog_watch();
    settings_defaults(&settings);
    bool settings_found = false;
    if (have_card) {
        settings_found = settings_load(&settings, SETTINGS);
        read_autorun();
    }
    tpk_heartbeat_watch_stack(xTaskGetCurrentTaskHandle());
    tpk_heartbeat_set_extra(beat_extra);
    tpk_heartbeat_start(5);
    if (autorun) {
        tpk_heartbeat_start(2);
        if (!tpk_heartbeat_record(DATA_DIR "/record.txt")) {
            ESP_LOGW(TAG, "No test record");
        }
        tpk_heartbeat_note("ELF %s; settings %s: picture=%d volume=%d region=%d six_buttons=%d two_players=%d fast=%d%s",
                           elf, settings_found ? "read from the card" : "not on the card, defaults", settings.picture,
                           settings.volume, settings.region, settings.six_buttons, settings.two_players, settings.fast,
                           settings_dirty ? " (after the test's set line)" : "");
    }

    bsp_input_get_queue(&input_queue);
    raise_key_tasks();
    set_clock();

    // Pictures
    for (int i = 0; i < 3; i++) {
        game_pics[i] = tpk_display_alloc_buffer(PD_PIC_W, PD_PIC_H);
    }
    for (int i = 0; i < 2; i++) {
        menu_pics[i] = tpk_display_alloc_buffer(MENU_W, MENU_H);
        page_pics[i] = tpk_display_alloc_buffer(TPK_MENU_W, TPK_MENU_H);
    }
    if (game_pics[0] == NULL || game_pics[1] == NULL || game_pics[2] == NULL || menu_pics[0] == NULL ||
        menu_pics[1] == NULL || page_pics[0] == NULL || page_pics[1] == NULL) {
        ESP_LOGE(TAG, "No memory for the pictures");
        leave();
    }
    gamemenu_keys(true, &menu_config.keys, &menu_config.key_count);
    tpk_menu_init(&menu_config);
    if (tpk_display_init(MENU_W, MENU_H) != ESP_OK) {
        ESP_LOGE(TAG, "The display did not start");
        leave();
    }
    show_message("Starting");

    // Sound: start before the first frame, measure, then run the chips at
    // that rate. From here the ring has silence whenever no game runs.
    if (tpk_audio_ring_start() != ESP_OK) {
        ESP_LOGE(TAG, "The sound did not start");
        leave();
    }
    tpk_audio_set_volume(settings.volume);
    const uint32_t rate = tpk_audio_ring_measure_rate();
    ESP_LOGI(TAG, "Sound at %u Hz", (unsigned)rate);
    xTaskCreatePinnedToCore(silence_task, "silence", 3072, NULL, 2, &silence.task, 1);
    quiet(true);

    // USB
    if (bsp_power_set_usb_host_boost_enabled(true) == ESP_OK && badge_hid_init(input_queue) != ESP_OK) {
        ESP_LOGW(TAG, "No USB host");
        bsp_power_set_usb_host_boost_enabled(false);
    }

    if (!have_card) {
        ESP_LOGW(TAG, "There is no SD card");
        gamemenu_no_card();
        leave();
    }
    save_settings();  // a test's set line

    // The saver: below the emulator, on the other core
    saver.go         = xSemaphoreCreateBinary();
    saver.sram_copy  = heap_caps_malloc(0x20000, MALLOC_CAP_SPIRAM);
    saver.state_copy = heap_caps_malloc(PD_STATE_MAX, MALLOC_CAP_SPIRAM);
    if (saver.go == NULL || saver.sram_copy == NULL || saver.state_copy == NULL ||
        xTaskCreatePinnedToCore(saver_task, "saver", 4096, NULL, 1, NULL, 1) != pdPASS) {
        ESP_LOGE(TAG, "No memory for the saver");
        leave();
    }

    pd_core_set_clock(cycles_now);
    pd_core_init((int)rate, sound_out);
    // A large ROM from a slow card is no stall: a sign of life at each 256 KB
    pd_core_on_load(tpk_crashlog_progress);
    ESP_LOGI(TAG, "Core ready; PSRAM %u free, internal %u free", (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    tpk_sdlog_flush();

    if (autorun) {
        for (int i = 0; i < job_count; i++) {
            if (jobs[i].many > 0) {
                make_many(jobs[i].many);
            }
            // A job is a game from its beginning; one with a script goes on
            // where the game was left, as a player's does
            if (run_game(jobs[i].path, sizeof(jobs[i].path), &jobs[i], i + 1, jobs[i].keys[0] == '\0') ==
                GAME_TO_LAUNCHER) {
                break;
            }
        }
        for (int i = 0; i < job_count; i++) {
            if (jobs[i].many > 0) {
                clear_many();
                break;
            }
        }
        ESP_LOGI(TAG, "AUTORUN done");
        leave();
    }

    // The list of files, a game, and the list again when the game did not
    // load. The player leaves by the menu's last row.
    static char path[SETTINGS_PATH_LEN];
    if (!start_path(path, sizeof(path))) {
        ESP_LOGW(TAG, "No folder with ROMs");
        gamemenu_no_games();
    }
    gamemenu_host_t host = {
        .all       = &settings,
        .own       = &game.own,
        .path      = path,
        .path_size = sizeof(path),
        .types     = ROM_TYPES,
        .changed   = menu_changed,
    };
    int result = GAME_TO_LIST;
    for (;;) {
        if (result == GAME_TO_LIST) {
            const gamemenu_did_t did = gamemenu_start(&host);
            save_settings();
            if (did == GAMEMENU_LEAVE) {
                leave();
            }
        }
        if (strcmp(settings.game, path) != 0 && strlen(path) < sizeof(settings.game)) {
            strcpy(settings.game, path);  // the list begins here the next time
            settings_dirty = true;
        }
        result = run_game(path, sizeof(path), NULL, 0, result == GAME_RESTART);
        if (result == GAME_TO_LAUNCHER) {
            leave();
        }
    }
}
