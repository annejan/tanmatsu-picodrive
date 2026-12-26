// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The YM2612 on the other core, one frame behind.
//
// The FM chip is a quarter of a Mega Drive frame's work, and nothing in the
// frame waits for its samples. So the emulator's task only writes down what
// the chip was told and when (register writes, and "render n samples" where
// PicoDrive would have rendered), and at the end of the frame hands that
// list over with the frame's other sound (PSG and DAC, which PicoDrive has
// mixed by then). A worker on the other core plays the list on a chip of its
// own (pd_fm1.c), adds the result and passes the frame on to the sound
// output. The emulator is by then busy with the next frame.
//
// The samples are the ones PicoDrive alone would have made: its mixer, which
// filters and limits, is not run by the emulator's task but here, on PSG, DAC
// and FM together as it expects them (pd_core.c holds it back with --wrap).
// The idea is PicoDrive's own for the GP2X's second CPU (platform/gp2x/
// 940ctl.c); this is new code.
//
// Three lists: one being written, one waiting, one being played. The queue
// holds one, so the emulator waits when the worker is two frames behind:
// that is how the sound output still paces the game.

#include "pd_fm.h"

#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#else
#include <pthread.h>
#include <sched.h>
#endif

#define CMDS       8192
#define MAX_FRAMES 1200  // samples in an emulated frame, at most

// A command: bit 31 clear: write, register in bits 8-16, value in 0-7.
// Bit 31 set: render, DAC switch in bit 30, sample count below.
#define CMD_RENDER 0x80000000u
#define CMD_DAC    0x40000000u

typedef struct {
    uint32_t count;
    int      frames;
    uint32_t cmd[CMDS];
    int16_t  pcm[2 * MAX_FRAMES];
} list_t;

static list_t*     lists[3];
static int         writing;  // index of the list the emulator fills
static int32_t*    fm_buffer;
static pd_fm_out_t output;
static pd_fm_mix_t mixer;
static uint32_t (*now)(void);
static volatile uint32_t posted, done;
static volatile uint32_t work_ticks;
static uint32_t          dropped;

static void play(list_t* l) {
    const uint32_t t0  = now != NULL ? now() : 0;
    int            pos = 0;
    for (uint32_t i = 0; i < l->count; i++) {
        const uint32_t c = l->cmd[i];
        if (c & CMD_RENDER) {
            int length = (int)(c & 0xffff);
            if (pos + length > MAX_FRAMES) length = MAX_FRAMES - pos;
            if (length > 0) {
                pd_fm1_render(fm_buffer + 2 * pos, length, (c & CMD_DAC) != 0);
                pos += length;
            }
        } else {
            pd_fm1_write(c >> 8, c & 0xff);
        }
    }
    if (pos < l->frames) {
        memset(fm_buffer + 2 * pos, 0, (size_t)(l->frames - pos) * 2 * sizeof(int32_t));
    }
    mixer(l->pcm, fm_buffer, l->frames);
    if (now != NULL) {
        work_ticks += now() - t0;
    }
    output(l->pcm, l->frames);
}

#ifdef ESP_PLATFORM

static QueueHandle_t queue;

static void worker(void* arg) {
    (void)arg;
    for (;;) {
        int index;
        xQueueReceive(queue, &index, portMAX_DELAY);
        play(lists[index]);
        done++;
    }
}

static bool start_worker(void) {
    queue = xQueueCreate(1, sizeof(int));
    // Core 1, with the sound output and the panel; above the USB tasks,
    // below the panel's and the sound's
    return queue != NULL && xTaskCreatePinnedToCore(worker, "pd-fm", 8192, NULL, 6, NULL, 1) == pdPASS;
}

static void post(int index) {
    xQueueSend(queue, &index, portMAX_DELAY);
}

static void nap(void) {
    vTaskDelay(1);
}

static void* get(size_t size) {
    return heap_caps_calloc(1, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

#else

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  cond = PTHREAD_COND_INITIALIZER;
static int             waiting = -1;  // the list in the queue

static void* worker(void* arg) {
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&lock);
        while (waiting < 0) pthread_cond_wait(&cond, &lock);
        const int index = waiting;
        waiting         = -1;
        pthread_cond_broadcast(&cond);
        pthread_mutex_unlock(&lock);
        play(lists[index]);
        done++;
    }
    return NULL;
}

static bool start_worker(void) {
    pthread_t t;
    return pthread_create(&t, NULL, worker, NULL) == 0;
}

static void post(int index) {
    pthread_mutex_lock(&lock);
    while (waiting >= 0) pthread_cond_wait(&cond, &lock);
    waiting = index;
    pthread_cond_broadcast(&cond);
    pthread_mutex_unlock(&lock);
}

static void nap(void) {
    sched_yield();
}

static void* get(size_t size) {
    return calloc(1, size);
}

#endif

bool pd_fm_start(pd_fm_out_t out, pd_fm_mix_t mix, uint32_t (*clock)(void)) {
    if (lists[0] != NULL) {
        return true;
    }
    output    = out;
    mixer     = mix;
    now       = clock;
    fm_buffer = get(2 * MAX_FRAMES * sizeof(int32_t));
    for (int i = 0; i < 3; i++) {
        lists[i] = get(sizeof(list_t));
    }
    if (fm_buffer == NULL || lists[0] == NULL || lists[1] == NULL || lists[2] == NULL || !start_worker()) {
        lists[0] = NULL;
        return false;
    }
    return true;
}

void pd_fm_write(unsigned addr, unsigned value) {
    list_t* l = lists[writing];
    if (l->count >= CMDS - 2) {
        dropped++;
        return;
    }
    l->cmd[l->count++] = ((addr & 0x1ff) << 8) | (value & 0xff);
}

void pd_fm_render(int length, bool dac_enabled) {
    list_t* l = lists[writing];
    if (length <= 0) {
        return;
    }
    const uint32_t dac = dac_enabled ? CMD_DAC : 0;
    if (l->count > 0) {
        // Add to a render that comes just before, when there is one
        uint32_t* last = &l->cmd[l->count - 1];
        if ((*last & CMD_RENDER) && ((*last & CMD_DAC) == dac || l->count >= CMDS) &&
            (*last & 0xffff) + (uint32_t)length <= 0xffff) {
            *last += (uint32_t)length;
            return;
        }
    }
    if (l->count < CMDS) {
        l->cmd[l->count++] = CMD_RENDER | dac | (uint32_t)length;
    }
}

void pd_fm_submit(const int16_t* samples, int frames) {
    list_t* l = lists[writing];
    if (frames > MAX_FRAMES) frames = MAX_FRAMES;
    memcpy(l->pcm, samples, (size_t)frames * 2 * sizeof(int16_t));
    l->frames         = frames;
    posted++;
    post(writing);
    writing               = (writing + 1) % 3;
    lists[writing]->count = 0;
}

void pd_fm_drain(void) {
    while (lists[0] != NULL && posted != done) {
        nap();
    }
}

void pd_fm_forget(void) {
    if (lists[0] != NULL) {
        lists[writing]->count = 0;
    }
}

uint32_t pd_fm_work_total(void) {
    return work_ticks;
}

uint32_t pd_fm_dropped(void) {
    return dropped;
}
