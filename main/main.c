// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// PicoDrive on the Tanmatsu: Mega Drive, Master System and Game Gear.
//
// Start-up, the leave path and the picture mailbox are those of
// tanmatsu-port-kit's example (examples/minimal/main/main.c, CC0-1.0).
//
// - A list of the ROMs in /sd/roms/megadrive, /sd/roms/sms and /sd/roms/gg
//   (and the other names in rom_dirs[]).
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
// - Esc, or Mode and Start together on a pad, opens the menu (pause_menu()).
//   What is chosen there is kept in /sd/picodrive/settings.txt.
// - A test with nobody at the badge: /sd/picodrive/autorun.txt, see
//   read_autorun().

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "badge_hid_host.h"
#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/power.h"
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
#include "input.h"
#include "menu.h"
#include "nvs_flash.h"
#include "pd_core.h"
#include "safefile.h"
#include "settings.h"
#include "tpk_audio.h"
#include "tpk_audio_ring.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"
#include "tpk_heartbeat.h"
#include "tpk_sdlog.h"

static char const TAG[] = "picodrive";

#define SD_ROOT  "/sd"
#define DATA_DIR SD_ROOT "/picodrive"  // log, saves, test files
#define SAVE_DIR DATA_DIR "/saves"
#define SETTINGS DATA_DIR "/settings.txt"

// Where the ROMs are, and what the list calls them. The first name of each
// system is the one the README gives; the others are what ROM collections
// for other emulators call the same folder.
#define MD_ENDINGS  {".md", ".bin", ".gen", ".smd", ".zip", NULL}
#define SMS_ENDINGS {".sms", ".sg", ".zip", NULL}
#define GG_ENDINGS  {".gg", ".zip", NULL}
static const struct {
    const char* dir;
    const char* tag;
    const char* endings[6];
} rom_dirs[] = {
    {SD_ROOT "/roms/megadrive", "MD ", MD_ENDINGS},     {SD_ROOT "/roms/genesis", "MD ", MD_ENDINGS},
    {SD_ROOT "/roms/md", "MD ", MD_ENDINGS},            {SD_ROOT "/roms/sms", "SMS", SMS_ENDINGS},
    {SD_ROOT "/roms/mastersystem", "SMS", SMS_ENDINGS}, {SD_ROOT "/roms/gg", "GG ", GG_ENDINGS},
    {SD_ROOT "/roms/gamegear", "GG ", GG_ENDINGS},
};
#define ROM_DIRS ((int)(sizeof(rom_dirs) / sizeof(rom_dirs[0])))

#define NAME_LEN 128
#define MAX_ROMS 1000
typedef struct {
    uint8_t dir;
    char    name[NAME_LEN];
} rom_t;

#define MAX_SKIP 3  // at least one frame in four is drawn

// ---- Pictures ---------------------------------------------------------------

static uint16_t* game_pics[3];   // PD_PIC_W x PD_PIC_H
static uint16_t* game_shown[3];  // the part of each that was offered to the panel last
static uint16_t* menu_pics[2];   // MENU_W x MENU_H
static settings_t settings;
static bool       settings_dirty;  // changed since the file was written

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

// A screen with the title, a message and a footer
static void show_message(const char* message, const char* footer) {
    uint16_t* pic = free_menu_pic();
    menu_clear(pic);
    menu_text(pic, 2, 1, MENU_BLUE, "PicoDrive");
    menu_text(pic, 2, 4, MENU_WHITE, message);
    menu_text(pic, 2, MENU_ROWS - 2, MENU_GREY, footer);
    show_menu_pic(pic);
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
    badge_hid_state_t usb;
    badge_hid_take_state(&usb, false, true);
    const bool connected = input_pad_present(usb.device_connected, usb.gamepad_seen);
    events |= input_gamepad(connected, connected && usb.gamepad.valid ? &usb.gamepad : NULL);
    events |= input_repeat((uint32_t)(esp_timer_get_time() / 1000));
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

// Shows a message until a key is pressed. A key that was down when the
// message came is released about now: that is not an answer.
static void wait_message(const char* message, const char* footer) {
    ESP_LOGW(TAG, "%s", message);
    tpk_sdlog_flush();
    show_message(message, footer);
    vTaskDelay(pdMS_TO_TICKS(500));
    pump_input();
    for (;;) {
        const uint32_t ev = pump_input();
        if (ev & EV_LAUNCHER) {
            leave();
        }
        if (ev & (EV_ANY_KEY | EV_ESC | EV_ENTER)) {
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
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
enum { STATE_IDLE, STATE_WRITE, STATE_READ, STATE_WRITTEN, STATE_READ_DONE, STATE_FAILED };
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
    char              state_path[sizeof(SAVE_DIR) + NAME_LEN + 20];
    int               state_ms;  // the card's part of the last write or read
} saver;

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

// Starts a state save (a copy now, the card later) or a state load (the card
// now, the game changes when the file is in memory: take_state()). False
// when the one before has not finished, or the copy failed.
static bool start_state(bool save) {
    if (saver.state_copy == NULL || get_state() != STATE_IDLE) {
        return false;
    }
    if (save) {
        saver.state_size = pd_core_state_to_memory(saver.state_copy, PD_STATE_MAX);
        if (saver.state_size == 0) {
            return false;
        }
    }
    set_state(save ? STATE_WRITE : STATE_READ);
    xSemaphoreGive(saver.go);
    return true;
}

// What the saver finished since the last call: NULL for nothing, else a line
// for the player. A state that was read goes into the game here.
static const char* take_state(void) {
    const int state = get_state();
    if (state == STATE_WRITTEN) {
        set_state(STATE_IDLE);
        return "State saved";
    }
    if (state == STATE_READ_DONE) {
        // A state that fails half-way leaves the game half-changed: keep
        // the game as it is now, to go back to.
        uint8_t*     back      = heap_caps_malloc(PD_STATE_MAX, MALLOC_CAP_SPIRAM);
        const size_t back_size = back != NULL ? pd_core_state_to_memory(back, PD_STATE_MAX) : 0;
        const bool   ok        = pd_core_state_from_memory(saver.state_copy, saver.state_size);
        if (!ok && back_size != 0) {
            pd_core_state_from_memory(back, back_size);
        }
        free(back);
        set_state(STATE_IDLE);
        return ok ? "State loaded" : "This state does not load";
    }
    if (state == STATE_FAILED) {
        set_state(STATE_IDLE);
        return "No saved state";
    }
    return NULL;
}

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
// shot<n>m.raw.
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
    char line[400];
    bool run = false;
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

enum { GAME_TO_LIST, GAME_TO_LAUNCHER };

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

// ---- The menu in a game -----------------------------------------------------

enum { MENU_RESUME, MENU_QUIT, MENU_LAUNCHER };
enum {
    ITEM_RESUME,
    ITEM_SAVE,
    ITEM_LOAD,
    ITEM_RESET,
    ITEM_PICTURE,
    ITEM_PAD,
    ITEM_PLAYERS,
    ITEM_REGION,
    ITEM_RENDERER,
    ITEM_QUIT,
    ITEMS
};

static void item_text(char* text, size_t size, int item) {
    switch (item) {
        case ITEM_RESUME: snprintf(text, size, "Back to the game"); break;
        case ITEM_SAVE: snprintf(text, size, "Save state"); break;
        case ITEM_LOAD: snprintf(text, size, "Load state"); break;
        case ITEM_RESET: snprintf(text, size, "Reset the game"); break;
        case ITEM_PICTURE: snprintf(text, size, "Picture   %s", settings_picture_name(settings.picture)); break;
        case ITEM_PAD: snprintf(text, size, "Pad       %s", settings.six_buttons ? "six buttons" : "three buttons"); break;
        case ITEM_PLAYERS:
            snprintf(text, size, "Players   %s",
                     settings.two_players ? "USB pad is 1, keys are 2" : "keys and USB pad are 1");
            break;
        case ITEM_REGION: snprintf(text, size, "Machine   %s", settings_region_name(settings.region)); break;
        case ITEM_RENDERER: snprintf(text, size, "Drawing   %s", settings.fast ? "fast, with faults" : "accurate"); break;
        case ITEM_QUIT: snprintf(text, size, "Stop the game"); break;
        default: text[0] = '\0'; break;
    }
}

// The game stands still while this shows. Returns MENU_*; *toast is a line
// to show over the game after it, or NULL. `dump`: nobody is at the badge:
// show the menu for two seconds, write its picture to that file and go back.
static int pause_menu(const char* base, const char** toast, const char* dump) {
    int items[ITEMS];
    int count = 0;
    for (int i = 0; i < ITEMS; i++) {
        if ((i == ITEM_PAD || i == ITEM_RENDERER) && pd_core_system() != PD_SYSTEM_MD) {
            continue;
        }
        items[count++] = i;
    }
    quiet(true);
    *toast             = NULL;
    const char*   note = "";
    int           at   = 0;
    bool          draw = true;
    int           wait = STATE_IDLE;  // the state action this menu waits for
    const int64_t t0   = esp_timer_get_time();
    pump_input();
    for (;;) {
        if (draw) {
            uint16_t* pic = free_menu_pic();
            menu_clear(pic);
            menu_text(pic, 2, 1, MENU_BLUE, "PicoDrive");
            char line[MENU_COLS + 1];
            snprintf(line, sizeof(line), "%s, %s", system_name(), pd_core_pal() ? "50 Hz" : "60 Hz");
            menu_text(pic, MENU_COLS - 2 - (int)strlen(line), 1, MENU_GREY, line);
            snprintf(line, sizeof(line), "%.46s", base);
            menu_text(pic, 2, 3, MENU_WHITE, line);
            for (int i = 0; i < count; i++) {
                const int row = 6 + i + (items[i] >= ITEM_PICTURE ? 1 : 0) + (items[i] == ITEM_QUIT ? 1 : 0);
                if (i == at) {
                    menu_bar(pic, row, 0x0010);
                }
                item_text(line, sizeof(line), items[i]);
                menu_text(pic, 4, row, i == at ? MENU_WHITE : MENU_GREY, line);
            }
            snprintf(line, sizeof(line), "Volume    %d  (the volume keys)", settings.volume);
            menu_text(pic, 4, 20, MENU_GREY, line);
            menu_text(pic, 2, 22, MENU_YELLOW, note);
            menu_text(pic, 2, MENU_ROWS - 4, MENU_GREY,
                      "Up Down: choose   Enter: do or change\n"
                      "Esc: back to the game\n"
                      "Pad: Start or B = Enter, A = back");
            show_menu_pic(pic);
            draw = false;
        }
        if (dump != NULL) {
            if (esp_timer_get_time() - t0 > 2000000) {
                tpk_display_dump(dump, false);
                break;
            }
            pump_input();
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        const uint32_t ev = pump_input();
        if (ev & EV_LAUNCHER) {
            save_settings();
            return MENU_LAUNCHER;
        }
        if (wait != STATE_IDLE) {
            // The card is busy with the state: nothing else until it is done
            const char* done = take_state();
            if (done != NULL) {
                if (wait == STATE_READ) {
                    *toast = done;
                    break;
                }
                note = done;
                wait = STATE_IDLE;
                draw = true;
            }
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if (ev & (EV_ESC | EV_MENU | EV_BACK)) {
            break;
        }
        if (ev & (EV_VOL_UP | EV_VOL_DOWN)) {
            draw = true;
        }
        if (ev & EV_UP) {
            at   = (at + count - 1) % count;
            note = "";
            draw = true;
        }
        if (ev & EV_DOWN) {
            at   = (at + 1) % count;
            note = "";
            draw = true;
        }
        const int  item   = items[at];
        const bool choice = item >= ITEM_PICTURE && item <= ITEM_RENDERER;
        if ((ev & EV_ENTER) || (choice && (ev & (EV_LEFT | EV_RIGHT)))) {
            const int step = (ev & EV_LEFT) ? -1 : 1;
            draw           = true;
            note           = "";
            switch (item) {
                case ITEM_RESUME: goto resume;
                case ITEM_SAVE:
                case ITEM_LOAD:
                    take_state();  // one that F2 or F3 started just before the menu
                    if (start_state(item == ITEM_SAVE)) {
                        wait = item == ITEM_SAVE ? STATE_WRITE : STATE_READ;
                        note = item == ITEM_SAVE ? "Saving" : "Loading";
                    } else {
                        note = "The card is busy";
                    }
                    break;
                case ITEM_RESET:
                    ESP_LOGI(TAG, "Reset");
                    pd_core_reset();
                    goto resume;
                case ITEM_PICTURE:
                    settings.picture = (settings.picture + PICTURE_MODES + step) % PICTURE_MODES;
                    settings_dirty   = true;
                    break;
                case ITEM_PAD:
                    settings.six_buttons = !settings.six_buttons;
                    settings_dirty       = true;
                    pd_core_six_buttons(settings.six_buttons);
                    break;
                case ITEM_PLAYERS:
                    settings.two_players = !settings.two_players;
                    settings_dirty       = true;
                    input_two_players(settings.two_players);
                    break;
                case ITEM_REGION:
                    settings.region = (settings.region + REGION_MODES + step) % REGION_MODES;
                    settings_dirty  = true;
                    note            = "The machine changes when a game is started.";
                    break;
                case ITEM_RENDERER:
                    settings.fast  = !settings.fast;
                    settings_dirty = true;
                    pd_core_fast_renderer(settings.fast);
                    break;
                case ITEM_QUIT:
                    save_settings();
                    return MENU_QUIT;
                default: break;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
resume:
    save_settings();
    return MENU_RESUME;
}

// Runs a ROM until the player leaves it, or for a job's seconds.
static int run_game(const char* path, const job_t* job, int job_number) {
    char base[NAME_LEN];
    base_name(base, sizeof(base), path);
    char text[NAME_LEN + 40];
    snprintf(text, sizeof(text), "Loading\n%.44s", base);
    show_message(text, "");
    ESP_LOGI(TAG, "Loading %s", path);
    tpk_sdlog_flush();

    // A job has its own settings, for as long as it runs
    const settings_t kept       = settings;
    const bool       kept_dirty = settings_dirty;
    if (job != NULL) {
        settings.picture     = job->tv ? PICTURE_TV : job->fit ? PICTURE_FIT : PICTURE_WHOLE;
        settings.six_buttons = job->six;
        settings.fast        = job->fast;
        settings.region      = job->region;
    }
    pd_core_fast_renderer(settings.fast);
    const char* file_name = strrchr(path, '/');
    pd_core_region(settings_region_for_file(settings.region, file_name ? file_name + 1 : path));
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
        wait_message(error, "Press a key");
        return GAME_TO_LIST;
    }
    pd_core_six_buttons(settings.six_buttons && pd_core_system() == PD_SYSTEM_MD);
    timing_parts = job != NULL && job->parts;
    pd_core_time_parts(timing_parts);
    // A folder for each system: the same name on two of them is two games
    const char* const sys_dir = pd_core_system() == PD_SYSTEM_MD    ? "megadrive"
                                : pd_core_system() == PD_SYSTEM_SMS ? "sms"
                                                                    : "gg";
    snprintf(saver.sram_path, sizeof(saver.sram_path), SAVE_DIR "/%s", sys_dir);
    mkdir(saver.sram_path, 0777);
    snprintf(saver.sram_path, sizeof(saver.sram_path), SAVE_DIR "/%s/%s.srm", sys_dir, base);
    snprintf(saver.state_path, sizeof(saver.state_path), SAVE_DIR "/%s/%s.state", sys_dir, base);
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
    char           toast_text[40];
    int            state_step    = 0;  // of a job's state test
    int64_t        state_t0      = 0;
    int            state_ms      = 0;
    bool           state_ok      = false;
    uint32_t       sram_noted    = saver.sram_writes;
    bool           menu_done     = false;
    uint32_t       worst_us      = 0;  // the longest drawn frame
    uint32_t       over_budget   = 0;  // drawn frames that took longer than a frame lasts
    const uint32_t budget_us     = 1000000u * fps_den / fps_num;
    // A key that started the game (Enter is Start) is not for the game
    uint32_t ignore[2] = {input_pad(0), input_pad(1)};
    uint32_t underruns_before, consumed;
    tpk_audio_ring_stats(&underruns_before, &consumed);

    quiet(false);
    for (;;) {
        const uint32_t ev        = pump_input();
        bool           open_menu = job == NULL && (ev & (EV_ESC | EV_MENU)) != 0;
        if (ev & EV_LAUNCHER) {
            result = GAME_TO_LAUNCHER;
            break;
        }
        if (job == NULL) {
            if (ev & (EV_F2 | EV_F3)) {
                const bool save = (ev & EV_F2) != 0;
                if (!start_state(save)) {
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
            const int64_t t0     = esp_timer_get_time();
            const char*   after  = NULL;
            const int     choice = pause_menu(base, &after, dump[0] != '\0' ? dump : NULL);
            paused_us           += esp_timer_get_time() - t0;
            if (choice == MENU_LAUNCHER) {
                result = GAME_TO_LAUNCHER;
                break;
            }
            if (choice == MENU_QUIT) {
                break;
            }
            if (after != NULL) {
                toast        = after;
                toast_frames = 90;
            }
            clear     = 3;
            ignore[0] = input_pad(0);
            ignore[1] = input_pad(1);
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
                state_ok = start_state(state_step == 0);
                state_ms = (int)((esp_timer_get_time() - state_t0) / 1000);
                state_step++;
            }
        }
        {
            const int64_t t0   = esp_timer_get_time();
            const char*   done = take_state();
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
    while (get_state() == STATE_WRITE || get_state() == STATE_READ) {
        vTaskDelay(1);  // a state on its way to the card
    }
    set_state(STATE_IDLE);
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
    for (int i = 0; i < 3; i++) {
        game_shown[i] = NULL;
    }
    if (job != NULL) {
        settings       = kept;
        settings_dirty = kept_dirty;
    }
    save_settings();
    tpk_sdlog_flush();
    return result;
}

// ---- The list ---------------------------------------------------------------

static bool has_ending(const char* name, const char* ending) {
    const size_t n = strlen(name), e = strlen(ending);
    return n > e && strcasecmp(name + n - e, ending) == 0;
}

static int by_name(const void* a, const void* b) {
    const rom_t* x = a;
    const rom_t* y = b;
    const int    c = strcasecmp(x->name, y->name);
    return c != 0 ? c : (int)x->dir - (int)y->dir;
}

static int find_roms(rom_t* roms) {
    int count = 0;
    for (int d = 0; d < ROM_DIRS; d++) {
        DIR* dir = opendir(rom_dirs[d].dir);
        if (dir == NULL) {
            continue;
        }
        struct dirent* entry;
        while ((entry = readdir(dir)) != NULL && count < MAX_ROMS) {
            if (entry->d_name[0] == '.' || strlen(entry->d_name) >= NAME_LEN) {
                continue;
            }
            for (int e = 0; rom_dirs[d].endings[e] != NULL; e++) {
                if (has_ending(entry->d_name, rom_dirs[d].endings[e])) {
                    roms[count].dir = (uint8_t)d;
                    snprintf(roms[count].name, NAME_LEN, "%s", entry->d_name);
                    count++;
                    break;
                }
            }
        }
        closedir(dir);
        tpk_crashlog_progress();
    }
    qsort(roms, (size_t)count, sizeof(rom_t), by_name);
    return count;
}

#define LIST_ROWS 20

static void draw_list(const rom_t* roms, int count, int selected) {
    uint16_t* pic = free_menu_pic();
    menu_clear(pic);
    menu_text(pic, 2, 1, MENU_BLUE, "PicoDrive");
    char line[MENU_COLS + 1];
    snprintf(line, sizeof(line), "%d of %d", selected + 1, count);
    menu_text(pic, MENU_COLS - 2 - (int)strlen(line), 1, MENU_GREY, line);
    int first = selected - LIST_ROWS / 2;
    if (first > count - LIST_ROWS) first = count - LIST_ROWS;
    if (first < 0) first = 0;
    for (int i = first; i < count && i < first + LIST_ROWS; i++) {
        const int row = 3 + i - first;
        if (i == selected) {
            menu_bar(pic, row, 0x0010);
        }
        snprintf(line, sizeof(line), "%s %.42s", rom_dirs[roms[i].dir].tag, roms[i].name);
        menu_text(pic, 2, row, i == selected ? MENU_WHITE : MENU_GREY, line);
    }
    menu_text(pic, 2, MENU_ROWS - 6, MENU_GREY,
              "Up Down: choose  Left Right: page  Enter: play\n"
              "In a game: arrows, A S D = A B C (S D = 1 2),\n"
              "Q W E = X Y Z, Enter = Start, Tab = Mode\n"
              "Esc: menu  F2 save  F3 load  F4 picture size\n"
              "USB pad: hold Mode, press Start for the menu");
    show_menu_pic(pic);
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
        tpk_sdlog_start(DATA_DIR "/log.txt", DATA_DIR "/log.old.txt");
    }
    esp_log_level_set("BADGE_HID_HOST", ESP_LOG_WARN);

    const esp_app_desc_t* app = esp_app_get_description();
    char                  elf[17];
    esp_app_get_elf_sha256(elf, sizeof(elf));
    ESP_LOGI(TAG, "PicoDrive for the Tanmatsu %s, ELF %s", app->version, elf);

    tpk_crashlog_report();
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
    input_two_players(settings.two_players);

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

    // Pictures
    for (int i = 0; i < 3; i++) {
        game_pics[i] = tpk_display_alloc_buffer(PD_PIC_W, PD_PIC_H);
    }
    for (int i = 0; i < 2; i++) {
        menu_pics[i] = tpk_display_alloc_buffer(MENU_W, MENU_H);
    }
    if (game_pics[0] == NULL || game_pics[1] == NULL || game_pics[2] == NULL || menu_pics[0] == NULL ||
        menu_pics[1] == NULL) {
        ESP_LOGE(TAG, "No memory for the pictures");
        leave();
    }
    if (tpk_display_init(MENU_W, MENU_H) != ESP_OK) {
        ESP_LOGE(TAG, "The display did not start");
        leave();
    }
    show_message("Starting", "");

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
        wait_message("There is no SD card.\n\n"
                     "The games are read from the card.\n"
                     "Put your own ROM files in:\n\n"
                     "/roms/megadrive   Mega Drive, Genesis\n"
                     "/roms/sms         Master System\n"
                     "/roms/gg          Game Gear",
                     "Press a key to return to the launcher");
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
    ESP_LOGI(TAG, "Core ready; PSRAM %u free, internal %u free", (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    tpk_sdlog_flush();

    if (autorun) {
        for (int i = 0; i < job_count; i++) {
            if (run_game(jobs[i].path, &jobs[i], i + 1) == GAME_TO_LAUNCHER) {
                break;
            }
        }
        ESP_LOGI(TAG, "AUTORUN done");
        leave();
    }

    rom_t* roms = heap_caps_calloc(MAX_ROMS, sizeof(rom_t), MALLOC_CAP_SPIRAM);
    if (roms == NULL) {
        ESP_LOGE(TAG, "No memory for the list");
        leave();
    }
    const int count = find_roms(roms);
    ESP_LOGI(TAG, "%d ROM(s)", count);
    if (count == 0) {
        wait_message("No games found on the SD card.\n\n"
                     "Put your own ROM files in these folders:\n\n"
                     "/roms/megadrive   .md .bin .gen .smd\n"
                     "/roms/sms         .sms .sg\n"
                     "/roms/gg          .gg\n\n"
                     "A .zip with one ROM in it works too.\n\n"
                     "Also read: /roms/genesis, /roms/md,\n"
                     "/roms/mastersystem and /roms/gamegear.\n\n"
                     "The emulator comes without games.",
                     "Press a key to return to the launcher");
        leave();
    }

    int  selected = 0;
    bool redraw   = true;
    for (;;) {
        if (redraw) {
            draw_list(roms, count, selected);
            redraw = false;
        }
        const uint32_t ev = pump_input();
        if (ev & (EV_LAUNCHER | EV_ESC)) {
            leave();
        }
        int move = 0;
        if (ev & EV_UP) move -= 1;
        if (ev & EV_DOWN) move += 1;
        if (ev & EV_LEFT) move -= LIST_ROWS;
        if (ev & EV_RIGHT) move += LIST_ROWS;
        if (move != 0) {
            selected += move;
            if (selected < 0) selected = 0;
            if (selected > count - 1) selected = count - 1;
            redraw = true;
        }
        if (ev & EV_ENTER) {
            char path[64 + NAME_LEN];
            snprintf(path, sizeof(path), "%s/%s", rom_dirs[roms[selected].dir].dir, roms[selected].name);
            if (run_game(path, NULL, 0) == GAME_TO_LAUNCHER) {
                leave();
            }
            pump_input();  // the Esc that left the game is not for the list
            redraw = true;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
