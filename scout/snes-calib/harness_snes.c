// SPDX-License-Identifier: MIT
// Host harness for the SNES core that tanmatsu-snes runs on the badge
// (Retro_Metro's snes9x), with the same start-up sequence as its snes_port.c.
// It counts host instructions per frame, so that the two emulators can be
// compared on the same PC: the SNES one has measured times on the badge.
//   harness_snes rom frames warmup [shot.ppm] [draw-one-in-k]
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <linux/perf_event.h>
#include "snes9x.h"
#include "memmap.h"
#include "apu.h"
#include "gfx.h"
#include "ppu.h"
#include "soundux.h"
#include "cpuexec.h"
#include "display.h"
#include "port_alloc.h"

#define RATE 32000
#define FB_W 512
#define FB_H 480
#define PITCH (FB_W * 2)
#define ZPITCH FB_W

void *port_alloc_sram(size_t n) { return malloc(n); }
void *port_alloc_psram(size_t n) { return malloc(n); }
void port_alloc_free(void *p) { free(p); }

static uint8_t *screen, *zb;
bool S9xInitDisplay(void)
{
	screen = calloc(1, PITCH * (FB_H * 2 + 2)); zb = calloc(1, ZPITCH * (FB_H * 2 + 2));
	GFX.Pitch = PITCH; GFX.ZPitch = ZPITCH;
	GFX.Screen = screen + PITCH; GFX.SubScreen = GFX.Screen + PITCH * FB_H;
	GFX.ZBuffer = zb + ZPITCH; GFX.SubZBuffer = GFX.ZBuffer + ZPITCH * FB_H;
	return true;
}
void S9xDeinitDisplay(void) {}
static uint32_t pad;
uint32_t S9xReadJoypad(int32_t port) { return port == 0 ? (pad | 0x80000000u) : 0; }
bool S9xReadMousePosition(int32_t w, int32_t *x, int32_t *y, uint32_t *b) { return false; }
bool S9xReadSuperScopePosition(int32_t *x, int32_t *y, uint32_t *b) { return false; }

bool JustifierOffscreen(void) { return true; }
void JustifierButtons(uint32_t *b) { (void)b; }

static uint64_t perf_read(int fd) { uint64_t v = 0; if (read(fd, &v, 8) != 8) v = 0; return v; }
__attribute__((noinline)) void measured_frame(int16_t *mix)
{
	S9xMainLoop();
	S9xMixSamples(mix, (RATE / 60) * 2);
}
static int cmp(const void *a, const void *b) { uint64_t x = *(uint64_t *)a, y = *(uint64_t *)b; return x < y ? -1 : x > y; }

int main(int argc, char **argv)
{
	if (argc < 4) return 2;
	int frames = atoi(argv[2]), warm = atoi(argv[3]), k = argc > 5 ? atoi(argv[5]) : 1;
	FILE *f = fopen(argv[1], "rb"); if (!f) return 1;
	fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
	uint8_t *rom = calloc(1, 8 * 1024 * 1024);
	if (fread(rom, 1, n, f) != (size_t)n) return 1;
	fclose(f);

	memset(&Settings, 0, sizeof Settings);
	Settings.CyclesPercentage = 100;
	Settings.H_Max = SNES_CYCLES_PER_SCANLINE;
	Settings.HBlankStart = (256 * Settings.H_Max) / SNES_HCOUNTER_MAX;
	Settings.FrameTimePAL = 20000; Settings.FrameTimeNTSC = 16667;
	Settings.ControllerOption = SNES_JOYPAD;
	Settings.SoundPlaybackRate = RATE; Settings.SoundInputRate = RATE;
	Settings.SoundBufferSize = 1024;
	Settings.APUEnabled = true; Settings.Shutdown = true;
	if (!S9xInitAPU() || !S9xInitMemory() || !S9xInitSound(0, 0)) return 1;
	S9xSetPlaybackRate(RATE);
	Memory.ROM = rom; Memory.ROM_AllocSize = n; Memory.ROM_Offset = 0; Memory.ROMReadOnly = false;
	if (!LoadROM(NULL)) { fprintf(stderr, "not a ROM\n"); return 1; }
	S9xReset();
	if (!S9xInitDisplay() || !S9xInitGFX()) return 1;

	struct perf_event_attr a = { 0 };
	a.type = PERF_TYPE_HARDWARE; a.size = sizeof a; a.config = PERF_COUNT_HW_INSTRUCTIONS;
	a.exclude_kernel = 1; a.exclude_hv = 1;
	int fd = syscall(SYS_perf_event_open, &a, 0, -1, -1, 0);
	static int16_t mix[4096];
	uint64_t *ins = calloc(frames, 8), sum = 0;
	for (int i = 0; i < warm + frames; i++) {
		if (!getenv("NOPAD")) pad = (i % 300 < 4) ? SNES_START_MASK : (i % 300 >= 150 && i % 300 < 154) ? SNES_A_MASK : 0;
		IPPU.RenderThisFrame = (i % k) == 0;
		uint64_t t0 = perf_read(fd);
		measured_frame(mix);
		if (i >= warm) { ins[i - warm] = perf_read(fd) - t0; sum += ins[i - warm]; }
	}
	if (argc > 4 && argv[4][0] != '-') {
		int w = IPPU.RenderedScreenWidth, h = IPPU.RenderedScreenHeight;
		FILE *o = fopen(argv[4], "wb"); fprintf(o, "P6\n%d %d\n255\n", w, h);
		for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
			uint16_t p = ((uint16_t *)(GFX.Screen + y * GFX.RealPitch))[x];
			uint8_t rgb[3] = { (p >> 11) << 3, ((p >> 5) & 63) << 2, (p & 31) << 3 };
			fwrite(rgb, 1, 3, o);
		}
		fclose(o);
	}
	qsort(ins, frames, 8, cmp);
	printf("%s: Minstr/frame mean %.3f median %.3f p95 %.3f max %.3f (%dx%d, %s)\n", argv[1], sum / 1e6 / frames,
	       ins[frames / 2] / 1e6, ins[frames * 95 / 100] / 1e6, ins[frames - 1] / 1e6,
	       IPPU.RenderedScreenWidth, IPPU.RenderedScreenHeight, Settings.PAL ? "PAL" : "NTSC");
	return 0;
}
