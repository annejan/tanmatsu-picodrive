// SPDX-License-Identifier: MIT
// Headless libretro frontend for the PicoDrive scout: runs N frames, counts
// host instructions per frame with perf_event_open (user space only), writes
// screenshots, and can ask the core to skip frames.
//
//   harness [-o key=value]... [-n frames] [-w warmup] [-c per-frame.csv]
//           [-s frame:file.ppm]... [-k draw-one-in-k] [-p frame:mask:len]...
//           [-P period] [-S sysdir] [-q] [-D frame:state] [-L frame:state] rom
//
// -D writes a save state before the given frame; -L loads one and starts
// counting frames at that number, so a callgrind run needs no warm-up.
//
// Core options are libretro variables without the "picodrive_" prefix, for
// example -o sound_rate=22050 -o renderer=fast -o drc=disabled.
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <linux/perf_event.h>
#include <libretro.h>

#define MAXOPT 32
#define MAXSHOT 32
#define MAXPRESS 64

static struct { char key[64]; char val[64]; } opts[MAXOPT];
static int nopts;
static struct { int frame; const char *file; } shots[MAXSHOT];
static int nshots;
static struct { int frame; unsigned mask; int len; } presses[MAXPRESS];
static int npresses;

static const char *sysdir = ".";
static int frame_no, quiet;
static int dump_frame = -1, load_frame = -1;
static const char *dump_file, *load_file;
static int period = 0;            // press Start every `period` frames, 0 = never
static int draw_k = 1;            // draw 1 frame in k
static int want_video = 1;
static retro_audio_buffer_status_callback_t buf_cb;
static long audio_frames, video_frames, video_null;
static unsigned last_w, last_h;
static uint64_t vhash;

static void log_cb(enum retro_log_level level, const char *fmt, ...)
{
	if (quiet && level < RETRO_LOG_ERROR) return;
	va_list ap; va_start(ap, fmt); vfprintf(stderr, fmt, ap); va_end(ap);
}

static enum retro_pixel_format pixfmt = RETRO_PIXEL_FORMAT_RGB565;
static bool env_cb(unsigned cmd, void *data)
{
	switch (cmd & 0xffff) {
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)data)->log = log_cb; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
		// RGB565 is what PicoDrive gives; XRGB8888 for a reference core (BlastEm)
		pixfmt = *(enum retro_pixel_format *)data;
		return pixfmt == RETRO_PIXEL_FORMAT_RGB565 || pixfmt == RETRO_PIXEL_FORMAT_XRGB8888;
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
		*(const char **)data = sysdir; return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable *v = data;
		for (int i = 0; i < nopts; i++)
			if (!strcmp(v->key, opts[i].key) || (!strcmp(v->key + 10, opts[i].key) && !strncmp(v->key, "picodrive_", 10))) {
				v->value = opts[i].val; return true;
			}
		v->value = NULL; return false;
	}
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
		*(bool *)data = false; return true;
	case RETRO_ENVIRONMENT_SET_AUDIO_BUFFER_STATUS_CALLBACK:
		buf_cb = data ? ((struct retro_audio_buffer_status_callback *)data)->callback : NULL;
		return true;
	case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
		*(int *)data = RETRO_AV_ENABLE_AUDIO | (want_video ? RETRO_AV_ENABLE_VIDEO : 0);
		return true;
	case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
		*(unsigned *)data = 0; return true;
	case RETRO_ENVIRONMENT_SET_VARIABLES:
	case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
	case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
	case RETRO_ENVIRONMENT_SET_GEOMETRY:
	case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
	case RETRO_ENVIRONMENT_SET_MINIMUM_AUDIO_LATENCY:
		return true;
	}
	return false;
}

static void write_ppm(const char *file, const uint16_t *p, unsigned w, unsigned h, size_t pitch)
{
	if (pixfmt == RETRO_PIXEL_FORMAT_XRGB8888) {
		FILE *f = fopen(file, "wb");
		if (!f) return;
		fprintf(f, "P6\n%u %u\n255\n", w, h);
		for (unsigned y = 0; y < h; y++) {
			const uint32_t *l = (const uint32_t *)((const uint8_t *)p + y * pitch);
			for (unsigned x = 0; x < w; x++) {
				uint8_t rgb[3] = { l[x] >> 16, l[x] >> 8, l[x] };
				fwrite(rgb, 1, 3, f);
			}
		}
		fclose(f);
		return;
	}
	FILE *f = fopen(file, "wb");
	if (!f) return;
	fprintf(f, "P6\n%u %u\n255\n", w, h);
	for (unsigned y = 0; y < h; y++) {
		const uint16_t *l = (const uint16_t *)((const uint8_t *)p + y * pitch);
		for (unsigned x = 0; x < w; x++) {
			uint8_t rgb[3] = { (l[x] >> 11) << 3, ((l[x] >> 5) & 63) << 2, (l[x] & 31) << 3 };
			fwrite(rgb, 1, 3, f);
		}
	}
	fclose(f);
}

static void video_cb(const void *data, unsigned w, unsigned h, size_t pitch)
{
	if (!data) { video_null++; return; }
	video_frames++; last_w = w; last_h = h;
	for (int i = 0; i < nshots; i++)
		if (shots[i].frame == frame_no) write_ppm(shots[i].file, data, w, h, pitch);
	if (nshots) return;   // hashing is harness cost; only when no screenshot asked
}

static uint64_t hash_frame(const void *data, unsigned w, unsigned h, size_t pitch)
{
	uint64_t x = 1469598103934665603ull;
	for (unsigned y = 0; y < h; y++) {
		const uint16_t *l = (const uint16_t *)((const uint8_t *)data + y * pitch);
		for (unsigned i = 0; i < w; i++) x = (x ^ l[i]) * 1099511628211ull;
	}
	return x;
}

static const void *hash_data; static size_t hash_pitch;
static void video_cb_keep(const void *data, unsigned w, unsigned h, size_t pitch)
{
	video_cb(data, w, h, pitch);
	if (data) { hash_data = data; hash_pitch = pitch; }
}

static void audio_cb(int16_t l, int16_t r) { (void)l; (void)r; audio_frames++; }
static size_t audio_batch_cb(const int16_t *d, size_t n) { (void)d; audio_frames += n; return n; }
static void poll_cb(void) {}

static int16_t input_cb(unsigned port, unsigned dev, unsigned idx, unsigned id)
{
	(void)idx;
	if (port || dev != RETRO_DEVICE_JOYPAD) return 0;
	unsigned mask = 0;
	if (period && frame_no % period < 4) mask |= 1u << RETRO_DEVICE_ID_JOYPAD_START;
	for (int i = 0; i < npresses; i++)
		if (frame_no >= presses[i].frame && frame_no < presses[i].frame + presses[i].len)
			mask |= presses[i].mask;
	if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return mask;
	return (mask >> id) & 1;
}

static int perf_fd = -1;
static void perf_open(void)
{
	struct perf_event_attr a = { 0 };
	a.type = PERF_TYPE_HARDWARE; a.size = sizeof a;
	a.config = PERF_COUNT_HW_INSTRUCTIONS;
	a.exclude_kernel = 1; a.exclude_hv = 1;
	perf_fd = syscall(SYS_perf_event_open, &a, 0, -1, -1, 0);
}
static uint64_t perf_read(void)
{
	uint64_t v = 0;
	if (perf_fd >= 0 && read(perf_fd, &v, sizeof v) != sizeof v) v = 0;
	return v;
}

static int cmp_u64(const void *a, const void *b)
{
	uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
	return x < y ? -1 : x > y;
}

// Markers for callgrind's --toggle-collect and --dump-before.
__attribute__((noinline)) void measured_frame(void) { retro_run(); }
__attribute__((noinline)) void warmup_frame(void) { retro_run(); }

int main(int argc, char **argv)
{
	int frames = 600, warmup = 0, c;
	const char *csv = NULL;
	while ((c = getopt(argc, argv, "o:n:w:c:s:k:p:P:S:qD:L:")) != -1) {
		switch (c) {
		case 'o': { char *eq = strchr(optarg, '=');
			if (!eq || nopts >= MAXOPT) return 2;
			snprintf(opts[nopts].key, 64, "%.*s", (int)(eq - optarg), optarg);
			snprintf(opts[nopts++].val, 64, "%s", eq + 1); break; }
		case 'n': frames = atoi(optarg); break;
		case 'w': warmup = atoi(optarg); break;
		case 'c': csv = optarg; break;
		case 's': { char *col = strchr(optarg, ':');
			if (!col || nshots >= MAXSHOT) return 2;
			shots[nshots].frame = atoi(optarg); shots[nshots++].file = col + 1; break; }
		case 'k': draw_k = atoi(optarg); break;
		case 'p':
			if (npresses < MAXPRESS && sscanf(optarg, "%d:%x:%d", &presses[npresses].frame,
					&presses[npresses].mask, &presses[npresses].len) == 3)
				npresses++;
			break;
		case 'P': period = atoi(optarg); break;
		case 'S': sysdir = optarg; break;
		case 'q': quiet = 1; break;
		case 'D': dump_frame = atoi(optarg); dump_file = strchr(optarg, ':') + 1; break;
		case 'L': load_frame = atoi(optarg); load_file = strchr(optarg, ':') + 1; break;
		default: return 2;
		}
	}
	if (optind >= argc) { fprintf(stderr, "no rom\n"); return 2; }

	retro_set_environment(env_cb);
	retro_set_video_refresh(video_cb_keep);
	retro_set_audio_sample(audio_cb);
	retro_set_audio_sample_batch(audio_batch_cb);
	retro_set_input_poll(poll_cb);
	retro_set_input_state(input_cb);
	retro_init();
	struct retro_game_info gi = { .path = argv[optind] };
	if (!retro_load_game(&gi)) { fprintf(stderr, "load failed\n"); return 1; }
	struct retro_system_av_info av; retro_get_system_av_info(&av);

	uint64_t *ins = calloc(frames, sizeof *ins);
	perf_open();
	long a0 = 0;
	int first = 0;
	if (load_file) {
		size_t n = retro_serialize_size(); void *b = malloc(n);
		FILE *f = fopen(load_file, "rb");
		if (!f || fread(b, 1, n, f) < 1 || !retro_unserialize(b, n)) { fprintf(stderr, "state load failed\n"); return 1; }
		fclose(f); free(b); first = load_frame; warmup += first;
	}
	for (frame_no = first; frame_no < warmup + frames; frame_no++) {
		if (frame_no == dump_frame) {
			size_t n = retro_serialize_size(); void *b = calloc(1, n);
			FILE *f = fopen(dump_file, "wb");
			if (!f || !retro_serialize(b, n) || fwrite(b, 1, n, f) != n) { fprintf(stderr, "state save failed\n"); return 1; }
			fclose(f); free(b);
		}
		int draw = draw_k <= 1 || frame_no % draw_k == 0;
		want_video = draw;
		if (buf_cb) buf_cb(true, draw ? 100 : 0, !draw);
		if (frame_no < warmup) { warmup_frame(); a0 = audio_frames; continue; }
		uint64_t t0 = perf_read();
		measured_frame();
		ins[frame_no - warmup] = perf_read() - t0;
	}
	if (hash_data) vhash = hash_frame(hash_data, last_w, last_h, hash_pitch);

	if (csv) {
		FILE *f = fopen(csv, "w");
		for (int i = 0; i < frames; i++) fprintf(f, "%d,%llu\n", warmup + i, (unsigned long long)ins[i]);
		fclose(f);
	}
	uint64_t sum = 0, *s = malloc(frames * sizeof *s);
	memcpy(s, ins, frames * sizeof *s);
	for (int i = 0; i < frames; i++) sum += s[i];
	qsort(s, frames, sizeof *s, cmp_u64);
	printf("fps %.2f rate %.0f size %ux%u frames %d drawn %ld skipped %ld audio/frame %.1f hash %016llx\n",
	       av.timing.fps, av.timing.sample_rate, last_w, last_h, frames, video_frames, video_null,
	       (double)(audio_frames - a0) / frames, (unsigned long long)vhash);
	if (perf_fd >= 0 && sum)
		printf("Minstr/frame mean %.3f median %.3f p95 %.3f p99 %.3f max %.3f\n",
		       sum / 1e6 / frames, s[frames / 2] / 1e6, s[frames * 95 / 100] / 1e6,
		       s[frames * 99 / 100] / 1e6, s[frames - 1] / 1e6);
	return 0;
}
