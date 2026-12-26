# PicoDrive on the Tanmatsu: scout

2026-12-25. PC only. No port was made and nothing touched the badge. Every number below says whether it
was measured (on the PC) or is an estimate for the badge.

## Verdict

| System | Verdict | Why |
|---|---|---|
| Mega Drive / Genesis | **Go, with these cuts** | A frame of a game costs 3.3 million host instructions with everything on, a skipped frame without sound 1.0 million (measured). Cuts: FM and PSG on core 1, sound at 32 kHz, frame skip by cost. Estimate: game logic and sound at full speed, 30 to 60 pictures a second drawn in an ordinary game. |
| Master System / Game Gear | **Go** | 1.0 million instructions a frame (measured): 6 to 10 ms estimated, on one core, every frame drawn. |
| Sega CD / Mega-CD | **Go with these cuts, after the Mega Drive works** | A plain menu costs 2.0 million (measured), like a cartridge game. The BIOS logo, with the scaling chip at work, costs 5.5 million: estimated at or below full speed even with no frame drawn. Cuts: the Mega Drive cuts, CD music decoded on core 1, the disc read by its own task, and scenes that use the scaling chip run slow. No game was measured: there is no free one. |
| 32X | **No-go now** | The C interpreters for the two SH2 cost 16 million instructions a frame in a menu that does nothing (measured): 90 to 160 ms estimated. PicoDrive's SH2 recompiler has a RISC-V back end and it compiles for RV32 (measured), but upstream names RV64 only and nobody ran it on RV32. That is a project of its own. |

The whole core for all four systems is 0.9 MB of RV32 code and 1.25 MB of static memory (measured, trial
link). Memory is not a limit for any of them.

**The one number this scout could not get is how many milliseconds the P4 needs for a million host
instructions of this code.** The estimates use 5.6 ms (central) and 10 ms (pessimistic); the sources are in
"From host instructions to the P4". The first day of the port measures it.

## Which PicoDrive

- **irixxxx/picodrive**, commit `ea492ccd` (2026-12-22). It is the maintained tree: `notaz/picodrive` HEAD
  (`91a378c5`, 2026-11-22) is an ancestor of it, 30 commits behind, and 104 commits went in during 2026.
  The RISC-V emitter is irixxxx's own (file header).
- Licence: PicoDrive's own (`COPYING`): redistribution free of charge only, and modified versions must
  come with the complete source. Not a GPL licence and not compatible with one. CZ80: "freely distributed
  and used for any non commercial project" with credit (`cpu/cz80/readme.txt`). FAME/C has no licence text
  in its file; it descends from C68K by the same author as CZ80. The YM2612 core is from MAME's `fm.c`.

### The C cores it falls back to

`platform/common/common.mak` sets `use_fame = 1`, `use_cz80 = 1` and every `asm_*` to 0 for a build that is
not ARM. So without assembly PicoDrive uses:

| Part | ARM build | Plain C build | RISC-V |
|---|---|---|---|
| 68000 | Cyclone (ARM assembly) | **FAME/C** (`cpu/fame`), Musashi as an option (`use_musashi=1`) | C only |
| Z80 | DrZ80 (ARM assembly) | **CZ80** (`cpu/cz80`) | C only |
| Line renderer, memory handlers, mixer, YM2612 | `*_arm.S` | `pico/draw.c`, `memory.c`, `sound/mix.c`, `sound/ym2612.c` | C only |
| SH2 (32X) | recompiler, ARM back end | interpreter `cpu/sh2/mame`, or the recompiler `cpu/sh2/compiler.c` | recompiler back end `cpu/drc/emit_riscv.c` |
| SVP (Virtua Racing) | recompiler, ARM only | interpreter `pico/carthw/svp/ssp16.c` | C only |

FAME/C against Musashi, same scene, same picture (measured): the 68000 and its bus handlers cost 0.59
million instructions a frame with FAME and 1.06 million with Musashi. FAME it is.

The RISC-V support is one thing only: the code emitter of the SH2 recompiler. `README.md` says "RISC-V
(RV64IM)". The file has `#if __riscv_xlen == 64` switches with a 32-bit branch (`PTR_SCALE 2`, no `ADDW`),
and `cpu/sh2/compiler.c` with `-DDRC_SH2` compiles with the badge's compiler for
`rv32imafc_zicsr_zifencei` to 69 KB of code (measured). Whether its output runs on RV32 is not known. It
does not emit compressed instructions, which is fine on the P4. It publishes code with
`__builtin___clear_cache`, which the port must replace by the P4 recipe (`choosing.md`, "A JIT on the
P4").

### Against Genesis Plus GX

Built from `libretro/Genesis-Plus-GX` `5d0164b`, same harness, same scenes (measured):

| Scene | PicoDrive | Genesis Plus GX |
|---|---|---|
| 240p Test Suite menu | 2.15 M | 3.45 M |
| Project MD, in play | 3.27 M | 4.9 M |
| Overdrive 2, heaviest part (not the same picture in both) | 7.65 M | 7.2 M |
| Sega CD BIOS logo | 5.54 M | 6.44 M |
| Master System test suite | 1.04 M | 0.96 M |
| Static memory of the libretro build, x86-64 | 5.8 MB (4 MB of it the recompiler's cache) | 36.8 MB `.bss` and 6.5 MB `.data` |

- Accuracy: Genesis Plus GX is the reference for accuracy (its VDP and FM cores pass more test ROMs); it
  has no 32X. This is from general knowledge of the two projects, not tested here.
- Speed: PicoDrive needs two thirds of the instructions in an ordinary game. It also has the parts made
  for weak machines: three renderers, idle-loop detection for the 68000, FM at the output rate, hooks for
  FM on a second CPU.
- Licence: the same text, word for word (`LICENSE.txt` against `COPYING`): no sale, source with modified
  versions.
- Memory: Genesis Plus GX's 43 MB of static data would need work before it fits; PicoDrive fits as it is.

PicoDrive is the right core for this badge.

## How it was measured

- Build: `Makefile.libretro`, plain C (`use_sh2drc=0 use_svpdrc=0`; `-DEMU_F68K -D_USE_CZ80`), upstream's
  `-O3` with LTO, plus `-g`. One core: `taskset -c 10 make -j1`, 39 s. Host: Ryzen AI 7 PRO 350, gcc 16.2.1,
  x86-64.
- `scout/harness.c`: a headless libretro frontend. It runs N frames, counts **host instructions per frame**
  with `perf_event_open` (user space only), writes screenshots, writes and loads save states, scripts the
  pad, and can ask the core to skip frames. Every scene was checked by its screenshot.
- Split per part: `valgrind --tool=callgrind --toggle-collect=measured_frame`, started from a save state
  just before the window, then `scout/cgsplit.py`, which sums the exclusive cost of each function by its
  source file. With LTO a function that was inlined counts for the file of its caller. The callgrind totals
  match the counter of the CPU to three digits.
- Options: sound 44100 Hz stereo, renderer "accurate", FM filter off: the libretro defaults. Picture
  320x224, RGB565.
- ROMs, all from their authors' own pages, none in git (`roms/` is ignored):

| ROM | Source | Used as |
|---|---|---|
| Project MD (Sik, 2012), 768 KB | `sikthehedgehog/projectmd`, `bin/projmd-20120429.bin` | a platform game in play: two scrolling planes, sprites, FM music from the Z80 (Echo) |
| Overdrive (Titan, 2013), 3.9 MB | scene.org, by way of pouet 61724 | a demo with raster effects, PAL |
| Overdrive 2 (Titan, 2017), 8.4 MB | scene.org, by way of pouet 69648 | the heaviest thing found; also the largest ROM |
| 240p Test Suite 1.32, Mega Drive and Sega CD | artemiourbina.itch.io | a still menu; the only free Sega CD disc found |
| 240p Test Suite 32X 1.0 (Dasutin) | GitHub release | 32X |
| SMS Test Suite 0.38 (sverx) | GitHub release | Master System |
| Sega CD BIOS (US 2.00) | the owner's own BIOS file, not in the repository | needed to start the Sega CD |

No commercial ROM was used, so **no commercial game was measured**. Project MD is a real game but a
light one; the Titan demos are far heavier than games in their effects and lighter in sprites. An
ordinary commercial game lies between the two.

## Instructions per frame (measured, PC)

Whole runs, every frame drawn, 44100 Hz:

| ROM | Frames | Mean | Median | 95% | Maximum |
|---|---|---|---|---|---|
| 240p Test Suite menu (60 Hz) | 1,800 | 2.14 M | 2.15 M | 2.22 M | 2.22 M |
| Project MD, title and play (60 Hz) | 3,400 | 3.14 M | 3.18 M | 3.35 M | 4.11 M |
| Miniplanets (60 Hz) | 6,000 | 2.78 M | 2.88 M | 3.10 M | 3.15 M |
| Overdrive, all of it (50 Hz) | 24,000 | 3.27 M | 3.44 M | 4.84 M | 6.77 M |
| Overdrive 2, all of it (50 Hz) | 30,000 | 4.53 M | 4.23 M | 7.26 M | 8.50 M |

The split, for a light and two heavy windows of 300 frames (millions of instructions a frame):

| Part | Project MD in play (light) | Overdrive, frames 14400+ (heavy) | Overdrive 2, frames 13650+ (heaviest) |
|---|---|---|---|
| Video: `draw.c`, with the conversion to RGB565 | 1.26 | 2.78 | 4.96 |
| YM2612 FM | 0.84 | 1.03 | 1.23 |
| PSG | 0.11 | 0.11 | 0.11 |
| Mixing, DAC | 0.05 | 0.07 | 0.08 |
| 68000 (FAME/C) | 0.46 | 0.46 | 0.45 |
| Z80 (CZ80) | 0.21 | 0.23 | 0.30 |
| VDP port, FIFO, DMA | 0.18 | 0.73 | 0.21 |
| Bus and memory handlers | 0.13 | 0.24 | 0.24 |
| Frame loop | 0.04 | 0.07 | 0.09 |
| **Total** | **3.27** | **5.72** | **7.65** |
| The same frame, not drawn (frame skip) | 2.02 | 2.94 | 2.75 |
| Not drawn, and without FM, PSG and mixing | 1.02 | 1.73 | 1.33 |

- The 68000 is cheap: 0.46 million a frame, about 14% of a game frame. PicoDrive finds idle loops and
  skips them (`OP_idle_detector_bcc8` is in the profile).
- Sound is a quarter of a game frame, and video is the part that grows: 1.3 million in a game, up to 5
  million in a demo that changes the VDP on every line.
- The "fast" renderer draws the whole frame in one pass: Overdrive 2's heaviest part falls from 7.65 to
  4.24 million, Project MD from 3.27 to 2.69. It cannot show changes in the middle of a frame.

### Sound rate (measured, Project MD in play)

PicoDrive runs the FM core at the output rate, so its cost follows the rate.

| Rate | FM | PSG | Mixing | Whole frame |
|---|---|---|---|---|
| 53267 Hz ("native") | 0.98 M | 0.14 M | 0.06 M | 3.45 M |
| 44100 Hz | 0.84 M | 0.11 M | 0.05 M | 3.27 M |
| 32000 Hz | 0.65 M | 0.08 M | 0.04 M | 3.04 M |
| 22050 Hz | 0.49 M | 0.06 M | 0.03 M | 2.84 M |
| 16000 Hz | 0.39 M | 0.04 M | 0.02 M | 2.73 M |
| 44100 Hz with the FM filter (FM at 53 kHz, then a FIR) | 0.99 M | 0.11 M | 0.15 M | 3.52 M |

FM at 44100 Hz costs 1,140 instructions a sample in Project MD and 1,390 in Overdrive 2. Going from
44100 to 22050 Hz saves 0.43 million a frame, 13% of a game frame. The badge's codec is asked for 32000 Hz
in the SNES port (and gives 31900 to 34100, `audio.md`): 32000 Hz is the natural choice and saves 0.23
million against 44100.

### The other systems (measured)

| Scene | Total | The parts that matter |
|---|---|---|
| Master System test suite menu, 256x192 | 1.04 M | video 0.72, Z80 0.19, PSG 0.09 |
| Sega CD, BIOS logo (the scaling chip at work, FM music) | 5.54 M | video 1.51, CD graphics chip 1.45, FM 0.85, both 68000 0.71, CD bus 0.21 |
| Sega CD, 240p suite menu (the second 68000 idle) | 2.02 M | video 0.91, both 68000 0.53, CD bus 0.15 |
| 32X 240p suite menu, SH2 interpreters | 15.98 M | SH2 10.94, 32X bus and PWM 3.56, Mega Drive video 0.72, 32X video 0.57 |
| 32X, the same menu with the recompiler (x86-64 back end, a second build) | 2.78 M | generated code 1.09, video 1.29 |

The 32X menu is two SH2 that wait in a loop. A 32X game makes them work, so the recompiler's 1.09 million
is a floor and nothing more.

## From host instructions to the P4 (estimate)

The skill and the sibling ports give three rates; none was measured for this code.

| Source | Rate | ms for 1 M host instructions |
|---|---|---|
| The ceiling: 360 MHz, 1 instruction a cycle, RV32 needing no more instructions than x86-64 | 360 M/s | 2.8 |
| `choosing.md`, "A JIT on the P4": 0.55 to 1.0 instructions a cycle with the code in PSRAM; the Descent 3 and Dungeon Keeper II scouts used 200 to 360 M/s | 200 to 360 M/s | 2.8 to 5.0 |
| `diagnostics.md`: GTA 3 on the badge, 0.65 instructions a cycle in the pixel loops and 0.34 in the physics (measured there) | 122 to 234 M RV32 instructions a second | 4.3 to 8.2, before RV32's extra instructions |
| tanmatsu-amiga NOTES.md: esp32ami costs 2.21 to 2.97 M instructions a frame on the PC, and on the badge its core was 25 to 83% busy at 50 frames a second (debug build) | about 180 M/s at the busy end | **5.6** |
| tanmatsu-amiga NOTES.md: "about 2M Ir/frame is the estimated line for 50 fps" for uae4all with Musashi (an estimate there too) | 100 M/s | **10** |

The estimates below use **5.6 ms (central)** and **10 ms (pessimistic)** for a million instructions. The
esp32ami pair is the nearest thing to this code: a 68000 interpreter and a chip set in C, measured on both
sides.

What the SNES port adds: it measured times on the badge (Mario Kart race 15.5 to 17.2 ms a frame, Super
Mario World 16.1 ms, Donkey Kong Country 7.4 to 14.6 ms; tanmatsu-snes NOTES.md, builds 1, 2 and 5), but
not the host instructions of those scenes, and its ROMs are not free. To make the link later, this scout
built the same SNES core on the PC (`scout/snes-calib/harness_snes.c`, Retro_Metro `43a5041`) and ran the
free 240p Test Suite for the SNES: **1.81 M instructions a frame drawn, 0.22 M not drawn** (measured). The
same suite on PicoDrive costs 2.15 M. One run of that ROM in the SNES app on the badge gives the ratio
(first week, day 1). The two emulators cost the same order on the PC, and the SNES one runs its games at
full speed on the badge: that speaks for the central figure or better, but it is not a measurement.

### One frame against 16.7 ms (60 Hz; 20 ms for PAL)

| Case | Host instructions | Central, 5.6 ms/M | Pessimistic, 10 ms/M |
|---|---|---|---|
| Project MD, all on core 0, 44100 Hz, drawn | 3.27 M | 18 ms | 33 ms |
| Project MD, FM, PSG and mixing on core 1, drawn | 2.27 M | **13 ms** | 23 ms |
| the same, not drawn | 1.02 M | 6 ms | **10 ms** |
| Overdrive (PAL), sound on core 1, drawn | 4.51 M | 25 ms | 45 ms |
| the same, not drawn | 1.73 M | 10 ms | 17 ms |
| Overdrive 2 (PAL), sound on core 1, "fast" renderer, drawn | 2.84 M | 16 ms | 28 ms |
| Core 1: FM, PSG and mixing at 32000 Hz | 0.77 to 1.1 M | 4 to 6 ms | 8 to 11 ms |
| Master System, all on core 0, drawn | 1.04 M | 6 ms | 10 ms |
| Sega CD BIOS logo, sound on core 1, drawn | 4.6 M | 26 ms | 46 ms |
| the same, not drawn | 3.1 M | 17 ms | 31 ms |
| 32X menu, SH2 interpreters | 16 M | 90 ms | 160 ms |

Reading it:

- **Mega Drive.** With the sound on core 1 a game frame that is not drawn fits the 16.7 ms in both cases
  (6 and 10 ms), so the game and its sound run at full speed. Drawn frames: all 60 in the central case
  (13 ms); in the pessimistic case a drawn frame costs 12.5 ms more than a skipped one, so about half of
  them: 30 pictures a second. The Titan demos, with raster effects on every line, come to 23 to 33 of
  their 50 pictures a second in the central case and 5 to 7 in the pessimistic one, or use the "fast"
  renderer.
- **Core 1** also scales the picture to the panel (the SNES and Amiga ports do that there with the PPA, 6
  to 9 ms a picture in the Amiga's log). FM at 32000 Hz plus 30 to 60 pictures fits in the central case
  and is full in the pessimistic one. Then the rate goes to 22050 Hz (0.57 M for FM, PSG and mixing in Project MD).
- **Sega CD.** A scene like the BIOS logo does not hold full speed in either case: a frame that is not
  drawn takes 17 ms (central) or 31 ms (pessimistic) of the 16.7. Scenes without the scaling chip cost
  what a cartridge game costs.
- **32X** with the interpreters is 5 to 10 times over.

## What can run on the second core

1. **FM, PSG and mixing: the code for it is half there.** PicoDrive ran the YM2612 on the second CPU of
   the GP2X. The hooks are still in the core behind `#ifdef __GP2X__`: `POPT_EXT_FM`,
   `YM2612Write_940(a, d, scanline)` in `pico/memory.c:1493-1575`, `YM2612Init_940`,
   `YM2612PicoStateLoad2_940`, and the implementation in `platform/gp2x/940ctl.c`. The CPU side keeps the
   register file and runs the two timers itself (`ym2612_sync_timers`), so status reads do not wait for
   the other core; the writes go to the other core with a scanline stamp. The DAC channel
   (`PsndDoDAC`, 0.4% of a frame) stays on core 0 with its cycle-exact timing. This takes 1.0 to 1.4
   million instructions a frame off core 0, a third of a game frame.
2. **The picture to the panel**: scaling 320x224 to 640x448 and the flip, as in the sibling ports.
   PicoDrive can also give 8-bit pixels and a palette (`PDF_8BIT`), which moves the RGB565 conversion
   (`FinalizeLine555`, 0.3 million a frame) to core 1 if the scaler takes a palette.
3. **Sega CD**: MP3 or Ogg decoding of CD music, and the disc reads through a ring, as the Amiga port does
   for the CD32 (tanmatsu-amiga NOTES.md, "Streaming from the SD card").
4. **Not without deep changes**: the line renderer (it reads the VDP memory while the 68000 changes it),
   the second 68000 of the Sega CD and the second SH2 (both are stepped in small slices against the main
   CPU).

The SNES port measured that work on core 1 makes core 0 about 8% slower through the shared PSRAM
(`choosing.md`). The table above does not include that.

## Memory (measured on the PC; RV32 sizes from the trial link)

| What | Size |
|---|---|
| Static, RV32 trial link: `.bss` | 1.25 MB |
| of that: FAME jump table 256 KB (65,536 pointers), Z80 flag tables 2 x 128 KB, FM tables 208 + 128 KB, `PicoMem` (68000 RAM, VRAM, Z80 RAM) 136 KB, fast renderer's buffer 82 KB | |
| Static, `.data` | 36 KB |
| Heap (`malloc`) at the peak, any system | 0.2 MB |
| Picture buffer | 0.15 MB |
| ROM, in RAM whole, rounded up | 1 MB for Project MD (768 KB), 8 MB for Overdrive 2 (8.4 MB file); 4 MB for the largest ordinary cartridges |
| Sega CD: program RAM, word RAM, PCM RAM, backup RAM | 1.13 MB, plus 0.5 MB for the BIOS; the disc stays on the card |
| 32X: SDRAM, frame buffers | 0.6 MB, plus the ROM |
| The SH2 recompiler, if ever: code cache | 4 MB (`DRC_TCACHE_SIZE`), plus block tables |

A Mega Drive game needs about 1.7 MB plus its ROM: 6 MB with a 4 MB ROM, 10 MB with Overdrive 2. The
badge has about 25 MB. The question is not how much but **where**: the hot data (jump table, flag tables,
FM tables, the machine's RAM) is about 1.0 MB, the internal RAM is about 500 KB, and the L2 cache is 256
KB. The SNES port puts its hot set in internal RAM first (`port_alloc_sram`); PicoDrive's tables are
static arrays, so the port places them with section attributes or a linker fragment.

## Code size as RV32 (measured)

`scout/rv32-objects.sh` ran every compile line of the host build again with `riscv32-esp-elf-gcc` 15.2.0
(`-march=rv32imafc_zicsr_zifencei -mabi=ilp32f`): 122 of 123 files compile, in 30 s on one core. The one
that fails is libretro-common's `memmap.c`, which the badge does not need.

| | `-O2` | `-Os` |
|---|---|---|
| Sum of all objects, text | 1,034 KB | 920 KB |
| Trial link, `--gc-sections` from the libretro entry points, no C library: text and constants | **906 KB** | 808 KB |
| of the objects at `-O2`: FAME/C 286 KB, `pico/` 129 KB, Tremor 97 KB, libchdr with zstd and LZMA 195 KB, 32X 48 KB, sound 45 KB, zlib 43 KB, Sega CD 43 KB, CZ80 28 KB | | |

That is all four systems with CHD, MP3, Ogg and zip. ESP-IDF, the C library, the BSP and the port add
about 0.9 MB (the RollerCoaster Tycoon app without its engine is 0.89 MB, the whole SNES app 1.0 MB): about
**1.8 MB of the 3.2 MB**. Estimate for the sum, measured for the parts.

## Frame skip the emulator offers

- The core: `PicoIn.skipFrame`. 1 runs the frame with sound and without drawing, 2 also without sound
  (`pico/pico.h:138`, `platform/common/emu.c:1807`).
- Upstream's own frontend (`platform/common/emu.c:1764-1812`): a fixed skip of 0 to N, or automatic: skip
  when the frame is late, up to `max_skip`, and drop the debt after three frames.
- The libretro frontend: off, "auto" (skip when the frontend says the sound buffer will run dry), or
  "manual" (skip below a fill of 15 to 60%), at most 60 frames in a row.
- Measured: a skipped frame costs 2.02 M in place of 3.27 M (Project MD) and 2.75 M in place of 7.65 M
  (Overdrive 2).
- For the badge, the SNES port's rule fits as it is: keep running averages of a drawn and a skipped frame,
  draw at least 1 in k, and draw an extra one only when the sound ring holds its low mark plus the cost of
  the draw (`choosing.md`, "Skip drawing by cost").

## The three biggest risks

1. **The rate is not known.** The estimates stand on 5.6 to 10 ms for a million host instructions, taken
   from another emulator. At 10 ms an ordinary game draws 30 pictures a second, at 5.6 ms all 60, and at
   14 ms a frame that is not drawn takes 14 of the 16.7 ms, with almost nothing left to draw with. Nothing else in
   this scout moves the result as much. It is measured on day 1.
2. **Where the hot data and code are.** FAME/C is 286 KB of code that is entered through a 256 KB table,
   next to 600 KB of FM and Z80 tables: more than the L2 cache and more than the internal RAM. The skill
   measured 0.56 instructions a cycle for hot code of 64 to 256 KB in PSRAM and 0.13 at 480 KB. If the
   68000 core falls off that edge the 68000 is no longer the cheap part. Sound on core 1 also shares the
   PSRAM with core 0.
3. **The licence.** No sale, and the complete source with every modified binary. It is not compatible with
   the GPL, so the GPL files of the sibling ports cannot be copied in as they are (the SNES port's own
   files are GPL-3.0-or-later; their author can give them another licence, and the port kit's files are
   MIT). The human decides before anything is published; the SNES port is the precedent for a core that
   forbids commercial use.

Smaller ones: no commercial game was measured, so sprite-heavy scenes are an extrapolation; FM on core 1
with scanline stamps is coarser than the cycle stamps the core uses on one CPU; Sega CD games were not
measured at all.

## The first week

1. **Day 1, the rate.** Run `roms/240psnes/240pSuite.sfc` in the SNES app that is on the badge and read
   its log: 1.81 M instructions drawn and 0.22 M skipped on the PC against its milliseconds. Then the first
   link of PicoDrive (Mega Drive only, FAME/C and CZ80, no CD, no 32X, sound off) started from tanmatsu-snes:
   its display, audio ring, USB pad, profiler and logs. Log the milliseconds of a drawn and a skipped frame
   of Project MD and the 240p suite. Stop and report if a skipped frame without sound is over 14 ms.
2. **Day 2, memory placement.** `PicoMem`, the FAME jump table and the Z80 tables in internal RAM, one at
   a time, each measured with `mcycle` and `minstret` around the 68000, the Z80 and the renderer
   (`diagnostics.md`). Try FAME with computed gotos (upstream sets `FAMEC_NO_GOTOS`).
3. **Day 3, sound.** FM, PSG and mixing at the codec's measured rate on core 0 first, paced from the ring
   as in the SNES port. Then FM on core 1 by way of the `_940` hooks, and compare the two in one run.
4. **Day 4, pictures.** Frame skip by cost; 8-bit output with the palette applied in the scaler; the
   renderer as a setting ("accurate" by default, "fast" for slow scenes); the scale as a setting (2x, fit).
5. **Day 5, a game.** The human plays their own cartridges' ROMs: pad mapping (three and six buttons),
   battery saves on a save task, save state on leave. Master System and Game Gear switched on: they need
   no more than the file types.
6. **Later, on their own:** Sega CD (disc ring, CD music on core 1, measure a scaling game before any
   promise), then a spike for the SH2 recompiler on RV32 under an emulator on the PC before the badge.

## Reproduce

```
cd build/nodrc && CFLAGS=-g taskset -c 10 make -f Makefile.libretro -j1 use_sh2drc=0 use_svpdrc=0
scout/build-harness.sh build/nodrc
cd build
nodrc/harness -q -S ../bios -n 30000 -c od2.csv ../roms/overdrive2/titan-overdrive2.bin
python3 ../scout/windows.py od2.csv
nodrc/harness -q -n 14100 -D 13600:st/od2-13600.st ../roms/overdrive2/titan-overdrive2.bin
../scout/cg.sh od2-def 300 nodrc/harness -q -L 13600:st/od2-13600.st -w 50 ../roms/overdrive2/titan-overdrive2.bin
../scout/heap.sh od2 nodrc/harness -q -n 300 ../roms/overdrive2/titan-overdrive2.bin
../scout/rv32-objects.sh nodrc nodrc.log rv32-O2 -O2
```

`upstream/`, `build/`, `roms/` and `bios/` are not in git. The Project MD pad script is in NOTES.md.
