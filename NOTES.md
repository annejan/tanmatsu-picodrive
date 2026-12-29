# PicoDrive on the Tanmatsu: notes

Commit ids marked "private history" are of the working history, which is not published ("The release,
prepared").

State, 2026-12-26 afternoon: Mega Drive, Master System and Game Gear run on the badge at full speed with
every frame drawn, from test scripts with nobody at the badge ("Badge runs"). The app has a ROM list, a menu
in the game, settings that stay, battery saves, save states, two players (pad and keys), three picture
sizes, metadata, an icon and a CI file ("Towards a release"). No person has played it: keys, a pad, the
controls are untested by hand; the owner saw and heard a scripted run and found both good ("Badge runs",
14:45). Ten of the owner's Mega Drive games ran at full speed from a script. Nothing
is published: no remote, no push, no release. The scout of 2026-12-25 is in SCOUT.md.

## The task

From the coordinator session, 2026-12-25: can PicoDrive run on the badge at full speed, go or no-go with
measured numbers, PC only, one core for builds, no commercial ROMs, local commits only. The owner was away
and had approved the scout. No question was asked.

## Decisions

- Upstream: `irixxxx/picodrive` `ea492ccd` (2026-12-22). `notaz/picodrive` HEAD is an ancestor of it.
- C cores: FAME/C for the 68000 and CZ80 for the Z80, as upstream's plain C build picks them. Musashi was
  built once for the comparison and lost (SCOUT.md).
- Measured through the libretro build and a frontend of our own (`scout/harness.c`), not through upstream's
  SDL frontend: the libretro API gives frames, sound, save states and options without a window.
- ROMs: only free ones from their authors' pages (table in SCOUT.md). The Sega CD BIOS is the owner's own file, copied
  into the ignored `bios/` folder. `roms/`, `bios/`, `upstream/` and `build/` are in `.gitignore`.
- The SNES core of tanmatsu-snes was built on the PC as well (`scout/snes-calib/`), read-only from that
  project's submodule, so that one run on the badge can later link host instructions to milliseconds.

## The port (2026-12-26)

The owner, through the coordinator, 2026-12-26 about 03:10: "let's go on OpenTTD and Mega Drive etc". The
coordinator's order: Master System and Game Gear first, then Mega Drive with the scout's cuts; a test ROM on
the badge proven by a frame dump, with frames a second and the time per part; sound paced by the audio
clock; keys, USB pad, three and six buttons; ROM list, battery saves, save states; scaling, whole multiples
first. Sega CD only after all that; 32X is out. The owner slept: no question was asked, open points are
below.

Decisions:

- Scaffold: tanmatsu-port-kit's `examples/minimal` (CC0), the kit as a submodule at `port-kit/` (`c2030ba`).
  Nothing was copied from tanmatsu-snes: its port files are GPL-3.0-or-later, which PicoDrive's licence
  does not go with.
- PicoDrive is the unchanged submodule `components/picodrive/picodrive` (`ea492ccd`). Everything the port
  needs from it is done from outside: `sources.txt` (the file list), `port/pd_core.c` (platform functions,
  load, frame, pads, saves), the linker's `--wrap` (`wraps.txt`) for the timers and the sound hand-over.
- `-DNO_32X` no longer compiles upstream (`pico/state.c`, `draw.c`, `memory.c` use 32X names without the
  guard). The 32X and Sega CD files are in the build; `pd_core_load()` refuses those media. The cost is
  code size only.
- Sound at 32 kHz (`CONFIG_TPK_AUDIO_SAMPLE_RATE`), run at the rate the codec is measured to have. The
  YM2612 costs by the sample (SCOUT.md).
- The YM2612 on core 1, one frame behind (`port/pd_fm.c`, `pd_fm1.c`). PicoDrive's chip is one global that
  the emulator's core reads between the chip's calls (address latch, timers, status, DAC), so the worker
  gets a second chip: `ym2612.c` compiled once more under other names. The emulator's task writes down
  register writes and render lengths; the worker plays them a frame later and runs PicoDrive's own mixer
  on PSG, DAC and FM together. On the host the sound is the same sample for sample, also through a save
  state, and the state files are the same (`tools/host/pd_host` with `PD_FM1=1` against without).
- Static data: 1.03 MB of tables in PSRAM, 0.2 MB of machine state internal (`linker.lf`).
- The picture: PicoDrive draws RGB565 into a 320x240 picture of the kit, and the kit's PPA path scales the
  part that holds the game. Whole multiples (the default): the part is padded with black lines to 240 (or
  160 for the Game Gear), which is exactly twice (three times) on the 480 lines of the panel: 640x448 for
  the Mega Drive, 512x384 for the Master System, 480x432 for the Game Gear. F4: as large as fits (2.125
  and 2.5 and 3.3 times, in the PPA's steps of 1/16).
- ROM folders are the ones the coordinator named: `/sd/roms/megadrive`, `/sd/roms/sms`, `/sd/roms/gg`. The
  siblings use one folder per app (`/sd/snes`). Saves, states, log and test files: `/sd/picodrive`.
- Test ROMs are in `~/Projects/tanmatsu-picodrive-testroms`, outside the repository: the free ones the
  scout fetched from their authors' pages (table in SCOUT.md), and `tpk-bars.gg` and `tpk-bars.sms`, which
  `tools/testrom/make_testrom.py` writes: free Game Gear homebrew from an author's own page was not found
  quickly, and a ROM of our own has a picture whose content is known.

Not done, not verified (see also "Badge runs" and "Towards a release"):

- The Master System FM unit (YM2413) runs on the emulator's core, never measured.
- Two USB pads: the kit's HID host keeps one pad's state. Two players are the pad and the keys.

## Towards a release (2026-12-26, afternoon)

The owner, through the coordinator, about 12:15: "let's go work on everything a bit more unless it ready to
publish after test play". The order: bring the port to a build that is ready to publish once the owner has
played it. Nothing is published: local commits only.

What was added, and how each was checked:

- **Input** is `main/input.c`, with nothing of the hardware in it. `tools/host/test_input.sh` runs it on
  the PC with the board support's own `bsp_input_event_t` and the kit's `gamepad_report_t`: every key of
  the pad, the space bars, three keys at once, each pad button by its place, stick and dead zone, a report
  that is not the pad's, the pad pulled out with a button down, the menu chord, two players, the repeat of
  a held direction across the clock's wrap. Not checked by anything: that the badge sends those events for
  those keys (the mapping is the one of the first night, which nobody has pressed either).
- **Two players**: one USB pad is all the kit's HID host keeps. The menu's "Players" makes the pad
  player 1 and the keys player 2 while a pad is in.
- **The menu** (Esc; on a pad Mode held and then Start, or the home button): back, save state, load
  state, reset, picture, pad, players, machine, drawing, stop. A test job opens it (`menu`) and dumps its
  picture: `docs/badge-runs/2026-12-26-menu.png`.
- **Settings** (`main/settings.c`, `/sd/picodrive/settings.txt`): picture, volume, machine, pad, players,
  drawing. Written when the menu closes and when a game stops. Proven on the badge by a test's `set` line
  and a second start ("Badge runs").
- **Battery saves and states** (`main/safefile.c`): written as `.new`, renamed to `.tmp` when complete,
  then to the name. A read without the file takes a `.tmp`. Host test: power lost during the first write,
  during a later write, between the remove and the rename. In a folder for each system
  (`saves/megadrive`, `saves/sms`, `saves/gg`): the first badge run of the day showed the Master System
  test ROM reading the Mega Drive one's save, both being `tpk-sram`.
- **States beside the game**: `pd_core_state_to_memory()` and `_from_memory()` give PicoDrive's state code
  a file in memory; the saver task has the card. The bytes are those of the file (`tools/host/check.sh`
  compares them for every test ROM). A load that fails goes back to the game as it was.
- **Silence**: a task on core 1 writes silence to the ring while no game runs (list, load, menu), after a
  slope of 8 ms from the last sample. The count of underruns in play is then the ring's count during the
  game loop alone.
- **Picture**: whole pixels, fill the panel, television shape (the kit's `tpk_display_set_pixel_aspect()`
  before each picture: 7/8 for the 256 pixel modes, 35/32 for the Mega Drive's 320 pixel mode, 1 for the
  Game Gear).
- **Machine**: `PicoIn.regionOverride`, for the next start of a game. Host: the 240p suite at 50 Hz with
  240 lines when Europe is chosen.
- **ROM folders**: the card has no `/sd/roms` (read-only look, 2026-12-26 12:40); the owner's other
  emulators have a folder each (`/sd/snes`, `/sd/nes_roms`). `/sd/roms/megadrive`, `sms` and `gg` stay, on
  the coordinator's word, and `genesis`, `md`, `mastersystem` and `gamegear` are read too.
- **A new player**: a screen that names the folders when there is no game or no card; README; icon
  (`tools/mkicon.py`, own drawing); `metadata/metadata.json` and `metadata/LICENSE`; REUSE passes
  (`reuse lint`); `.github/workflows/build.yml` (REUSE, host tests, release build; never run: there is no
  remote).
- A review by a second agent of the commit found eight risks; six were fixed (a battery save that could
  land under the next game's name, a part of a file read as a save after a first write that lost power, a
  failed state load, seeks past the end of a state, the hand-over flags, unchecked allocations). Two were
  left: a pad report that is not the pad's keeps the buttons as they were (meant so), and Start pressed
  before Mode reaches the game for some frames (the README says Mode first).

Sega CD, a look only (nothing built): the files are in the binary already and `pd_core_load()` refuses the
media. It would take: the BIOS from the card (the owner's own); disc images read from the card in play
(`.cue` with `.bin`, `.iso`; CHD would add libchdr, 195 KB); CD music (audio tracks as raw `.bin` are free,
MP3 or Ogg tracks need a decoder on core 1; the Ogg calls are stubs now); 1.6 MB more memory; the second
68000. Speed, from the scout's counts and this port's measured 4.0 ms per million host instructions (an
estimate, not a measurement): a menu 8 ms, the BIOS logo with the scaling chip 22 ms, or 18 ms with the
sound on core 1, against 16.7. So: full speed in plain scenes, every second frame drawn where the scaling
chip works. No free Sega CD game is at hand to measure with (the 240p suite's disc is a still menu).

## Licence record (for the owner, before any release)

This is a record, not a decision. Nothing was published.

What is in a binary of this app, and under what:

| Part | Licence |
|---|---|
| PicoDrive core (`pico/`), FAME/C, CZ80, YM2612, SN76496, mixer | PicoDrive's `COPYING` (`LICENSE`); `ym2612.c`, `sn76496.c` and `mix.c` come from MAME under the same kind of terms; `famec.c` and `cz80.c` carry no licence text of their own and fall under `COPYING` |
| emu2413 (Master System FM) | MIT |
| zlib, unzip | zlib licence |
| `pico/sound/resampler.c` | GPL-2.0-or-later or MAME licence, at the user's choice; the MAME choice is the one that fits |
| This port's files, the port kit, badge-bsp, hid-host | MIT (some kit files BSD-2-Clause, CC0-1.0) |
| ESP-IDF, usb, usb_host_hid | Apache-2.0 (FreeRTOS MIT, newlib BSD) |
| The font in `main/font8x8.h` | public domain |
| From the menu on (branch `menu`): the letters of the menu, Saira Regular as pax-gfx has it (port kit, `tpk_menu_font.c`) | OFL-1.1 (Copyright 2020 The Saira Project Authors) with pax-gfx's MIT (Julian Scheffers). It may go with any software and may not be sold by itself; the notice and the licence go with every copy: both are in `LICENSE` |
| From the menu on: the sign of the F1 key (port kit, `tpk_menu_icon.h`) | MIT, Copyright 2025 Nicolai Electronics (the launcher's `f1.png`) |

What `COPYING` asks, in its words: "Redistributions may not be sold, nor may they be used in a commercial
product or activity"; "Redistributions that are modified from the original source must include the complete
source code, including the source code for all components used by a binary built from the modified
sources" (not what normally comes with the operating system's major components); and the notice and the
conditions must be in the documentation or other materials of a distribution.

What that means here:

- Linking: the permissive parts (ESP-IDF, the kit, the BSP, this port) may be combined with PicoDrive; the
  binary as a whole is then under PicoDrive's terms. GPL code may not be linked in: the GPL does not allow
  the no-sale condition on the combined work. None is linked (the kit's and the BSP's licences were
  checked; pax-gfx is not used; nothing comes from tanmatsu-snes's GPL files).
- The app repository: a binary there is a redistribution. It must be free of charge and not part of a
  commercial product or activity. Whether the badge's app repository, run beside a badge that is sold, is
  such an activity is the owner's call (and badge.team's). The precedent is tanmatsu-snes, published there
  with a core under the Snes9x licence, which has the same no-sale condition.
- Source: the binary is built from PicoDrive plus our files, which reads as "modified from the original
  source". The complete source of every component of the binary must then come with it: this repository
  with its two submodules pinned, the managed components pinned by `dependencies.lock`, and ESP-IDF
  v6.0.2. All are public. A release would have to say where each is (the metadata's repository field, and
  the README).
- Notice: the README names the terms and `LICENSE` has the text. A release's
  description should say "no commercial use" in plain words.
- The metadata's licence field would be `LicenseRef-PicoDrive`, as tanmatsu-snes has `LicenseRef-Snes9x`.
- ROMs: none are in the repository or would be in a release.

## Badge protocol (this session)

The badge was shared with other workers (rr-port, rct-port, descent-port, themehospital-port,
openttd-port). Rules given: read `badge_status` before every step; claim only when USB is `badgelink` and
the badge is plainly free, as "picodrive-port", at most 8 minutes, SD folder `/sd/picodrive` only; the
release workers go first; uninstall the app after each round (AppFS had about 13 pages free); no serial
flash, ever. Tests run from `/sd/picodrive/autorun.txt` (format in `main/main.c`, `read_autorun()`); test
ROMs go to `/sd/picodrive/test/`, never into `/sd/roms`.

## Badge runs

### 2026-12-26 04:39, Master System and Game Gear (release build without the 68000 core, 797,712 bytes)

Build of private history `a43fa50` plus the `MD=0` change (committed after as the next commit), ELF `e1655aa3e`,
installed over badgelink, started by slug, run from `autorun.txt`, nobody at the badge. The record is
`docs/badge-runs/2026-12-26-sms-gg-record.txt`. Measured on the badge:

| ROM | System | Frames a second | Drawn | ms a drawn frame | Z80 | Video | PSG |
|---|---|---|---|---|---|---|---|
| SMS Test Suite 0.38 (menu) | Master System | 60.1 | 59.9 | 4.1 (4.0 without the part timers) | 0.9 | 2.7 | 0.2 |
| `tpk-bars.gg` (ours) | Game Gear | 60.2 | 59.9 | 2.2 (2.1 without) | 0.5 | 1.2 | 0.2 |
| `tpk-bars.sms` (ours), every frame drawn | Master System | 60.3 | 60.3 | 3.6 | | | |

- Pictures: frame dumps `shot1.raw` (the test suite's menu, 256 wide in 240 lines), `shot3.raw` (the
  bars, 160x160: whole multiple) and `shot4.raw` (160x144: fit) were fetched and looked at: the menu
  text and the 16 colours of the bars are right. The dumps are the pictures as the app made them, not
  a photograph of the panel: nobody saw the panel.
- Pace: 60 frames a second from the sound ring, at the codec's measured rate; the panel showed 59.5 to
  60.2 pictures a second. A frame that is not drawn costs 1.7 ms (1.2 on the Game Gear).
- Sound: the ring ran dry 86 times before the first frame and 15 to 30 times at each change of ROM
  (the load); none while a ROM ran (the count stays the same between the lines of one job). Nobody
  listened: that the sound is right is not verified.
- Memory while a ROM runs: 84 KB of internal RAM free (largest block 63 KB), 29.6 MB of PSRAM free,
  13.7 KB of the main task's 32 KB stack left.
- A Mega Drive ROM in this build is refused with a message (job 6).
- The scout's question, host instructions to P4 time: the test suite's menu costs 1.04 M host
  instructions a frame on the PC (SCOUT.md, at 44.1 kHz) and 4.0 ms here at 32 kHz: about 3.9 ms a
  million, better than the scout's central 5.6. One pair, Z80 and the mode 4 renderer only; the 68000
  with its 256 KB jump table in PSRAM is not measured.

### 2026-12-26 05:45, Mega Drive (release build, 1,085,456 bytes, 17 AppFS pages)

Build of private history `7cafedc` plus the test jobs' state step, ELF `5c8f2fd87`. Two runs from `autorun.txt`,
nobody at the badge; records in `docs/badge-runs/2026-12-26-megadrive-record.txt` and
`-megadrive-demo-record.txt`. Sound at the codec's measured rate (asked 32 kHz), accurate renderer,
YM2612 on core 1 unless said. Measured on the badge:

| ROM | Frames a second | Drawn | ms a drawn frame | Budget | 68000 | Z80 | Video | FM | PSG |
|---|---|---|---|---|---|---|---|---|---|
| 240p Test Suite 1.32, menu (light) | 60.6 | 60.1 | 9.0 | 16.7 | 3.2 | 0.0 | 5.2 | 0.2 on core 1 | 0.2 |
| Project MD in play (heavy game scene) | 59.4 to 60.1 | 59.1 to 60.0 | 10.6 to 10.8 | 16.7 | 3.2 | 1.3 | 5.5 | 2.1 on core 1 | 0.2 |
| the same, YM2612 on the emulator's core | 60.0 | 59.9 | 12.2 | 16.7 | 3.1 | 1.3 | 5.5 | 1.6 | 0.2 |
| the same, fast renderer | 60.1 | 60.0 | 9.6 | 16.7 | 3.4 | 1.5 | 4.1 | 2.3 on core 1 | 0.2 |
| Overdrive (Titan, PAL demo), first 75 s | 50.0 | 49.9 | 10.8 mean, 17.2 in its heaviest 6 s | 20.0 | 3.1 (5.5) | 1.5 | 5.5 (8.9) | 2.5 on core 1 | 0.2 |

- Every frame was drawn at full speed in all of them; the worst 2 s of the demo left 2.8 ms of the 20.
- A frame that is not drawn costs 4.9 ms (Project MD; few were skipped, so this is from a few frames).
- The part timers cost about 0.2 ms a frame (10.8 with, 10.6 without).
- YM2612 on core 1 saves 1.4 to 1.6 ms a frame on the emulator's core; on core 1 the same work takes
  2.1 ms against 1.6 (it shares the core with the panel and the sound output, and its tables are in
  PSRAM).
- Fast renderer: 1.2 ms less in this game (video 4.1 against 5.5), with 1738 wrong pixels in the PC
  comparison of one frame. Not worth being the default at these numbers.
- Pictures: `shot1.raw` (240p suite menu), `shot2.raw` (Project MD in play after the state load) and the
  demo's were fetched and looked at.
- Save states on the card: Mega Drive save 380 ms, load 115 ms; Master System 210 and 52 ms; Game Gear
  243 and 52 ms. All reported done, and the game ran on after the load. A save stops the sound for its
  length (23 ring underruns).
- Sound ring: dry only while a ROM loads (45 to 120 times, the 3.9 MB demo the most) and at a state
  save; never while a ROM ran. Nobody listened: that the sound is right is not verified on the badge
  (on the PC the samples are the same as PicoDrive's own).
- Memory with a Mega Drive ROM: 84 KB internal free (largest block 63 KB), 14.1 KB of the main stack
  left.
- Host instructions to P4 time, with the 68000: Project MD at 32 kHz is 3.04 M host instructions a frame
  (SCOUT.md) and 12.2 ms on one core: 4.0 ms a million. The scout's central guess was 5.6, its
  pessimistic 10.

Not run on the badge, in any build: the keys, a USB pad, the ROM list and its messages, battery saves,
F1 to F5, the debug build (19 pages: no room), a 4 MB or larger commercial-size game, Overdrive 2 (8 MB,
two minutes of upload), a game with the DAC in heavy use, two-player pads. The badge was left as found:
the app uninstalled both times; the test ROMs and records are in `/sd/picodrive`.

AppFS: the Mega Drive build needs 17 pages; the shared badge had 14 free until rct-port's own app
shrank. A debug build (19 pages) never fitted. The 68000 core is 287 KB of that and does not shrink
(`-Os`: 271 KB).

### 2026-12-26 12:38, the afternoon's first build (release, 1,093,488 bytes, 17 AppFS pages, ELF `413e046e9`)

The build before private history `75719e0`: all of that commit but the save folders for each system and the shorter
record lines. Two starts from `autorun.txt`, nobody at the badge. Records:
`docs/badge-runs/2026-12-26-afternoon-runA-record.txt` and `-runB-record.txt`; the menu's picture:
`docs/badge-runs/2026-12-26-menu.png`.

Run A: `set picture=2 volume=45`, then `tpk-sram.md` 4 s, `tpk-sram.sms` 4 s, Project MD 36 s with `state`
and `menu`. Run B, a new start of the app: `tpk-sram.md` 4 s, `tpk-sram.sms` 4 s with `tv`, the SMS Test
Suite 8 s with `tv`, Overdrive 75 s with `region=1` (the PAL demo on a 60 Hz machine).

| What | Result (measured on the badge) |
|---|---|
| Settings | run A: "settings not on the card, defaults ... (after the test's set line)"; run B: "settings read from the card: picture=2 volume=45" |
| Battery RAM, written in play and read after a restart | run A: no file for the Mega Drive ROM, which counts its first start (byte 1 becomes 1) and the saver writes it in play; run B, after the restart: "1024 bytes read from the card", byte 1 is 1 before the ROM runs. One fault: the Master System ROM read and wrote the Mega Drive ROM's file in both runs (same name, so its byte 0 counted on the same file): fixed after, by a folder for each system, not yet run on the badge |
| State save, Project MD | 141,191 bytes; 31 ms in the game's frame for the copy, 500 ms on the card beside the game |
| State load | 87 ms on the card beside the game, 0 ms (rounded) in the frame that takes it |
| The menu in a game | opened by the job for 2 s, picture dumped, game went on at 60 frames a second |
| Project MD in play | 59.0 frames/s over the run, 10.6 ms a drawn frame, longest 13.0 ms, none over 16.6 ms |
| Overdrive at 60 Hz | 4494 frames in 75.0 s: 59.9 frames/s, every frame drawn, 10.0 ms mean; 16.2 ms mean over its heaviest 6 s; 14 of 4494 drawn frames over 16.6 ms; no frame skipped; the sound ring never ran dry in play |
| Master System, television shape | 59.9 frames/s, 4.0 ms (the shape itself is not in a dump: it is made after it) |
| Loads | Overdrive (3.9 MB) 1.8 s, Project MD 0.44 s, the small ROMs 0.1 to 0.2 s |
| Underruns | 75 at the start of the app (before the silence task runs, while the codec's rate is measured), then none in play outside the state save (31) and load (4) |

Two things in that run were the test's own doing, and are changed in the build after it:

- The game stood still for about 0.5 s at the state save (45 frames/s in that 2 s of the record, 31
  underruns). The job wrote a line to the record on the card at that moment, and that write waited for the
  saver's. The line now comes when the saver is done. Whether a save is free of a stall without it is
  **not yet measured**.
- The record's lines were cut at about 256 characters; they are two lines now.

The microphone (`badge_listen`, 25 s during run A, volume 45): -56 to -60 dBFS with no steady tone. That is
the room's level: the microphone did not tell the game's sound from silence. Sound by ear stays open.

### 2026-12-26 14:45, the owner's games (release build of private history `8536e2b`, 1,093,936 bytes, 17 pages, ELF `ca0a4f880`)

The owner's card was back in with ten Mega Drive games of their own in `/sd/roms/megadrive` (read only;
none is in this repository). Three starts from `autorun.txt`, sound at volume 45, whole pixels. Each game
got a script of Start presses and then Right with B and C; Vectorman and Comix Zone reached play (checked
on the PC with the same script first), the others were in their title, demo or first scene. Records:
`docs/badge-runs/2026-12-26-games-runE-record.txt`, `-runF-` and `-runG-`.

| Game | Seconds | Frames/s (drawn) | ms a drawn frame, mean | Drawn frames over budget | Underruns in play |
|---|---|---|---|---|---|
| Vectorman | 62 | 59.9 (59.8) | 12.7; 14.5 in play | 12 of 3712 | 1 (at the state save) |
| Comix Zone | 55 | 59.9 (59.8) | 11.6; 12.7 at most over 2 s | 1 of 3295 | 0 |
| Ecco the Dolphin | 28 | 59.9 (59.9) | 9.8 | 2 of 1680 | 0 |
| Shinobi III | 28 | 59.9 (59.9) | 10.4 | 2 of 1680 | 0 |
| Golden Axe | 28 | 59.9 (59.9) | 8.1 | 1 of 1681 | 0 |
| Altered Beast | 28 | 59.9 (59.9) | 9.2 | 8 of 1680 | 0 |
| Golden Axe II | 15 | 59.9 (59.9) | 8.1 | 1 of 902 | 0 |
| Golden Axe III (a 50 Hz machine by the ROM's region) | 15 | 49.9 (49.9) | 9.8 of 20.0 | 1 of 752 | 0 |
| Crack Down | 15 | 59.9 (59.9) | 8.9 | 1 of 902 | 0 |
| Gain Ground | 15 | 59.9 (59.9) | 9.5 | 1 of 902 | 0 |

The budget is 16.6 ms (20.0 at 50 Hz). Every game has one drawn frame of 23 to 56 ms, most likely its
first (not looked into); the sound ring carried it. The YM2612 on core 1 took 1.1 to 3.9 ms a frame.

The owed tests, on the same build:

- **Battery RAM with a folder for each system**: first start "no file" for both test ROMs, written in play
  (sums `9e298c41` and `e0ff7bdf`); second start: "1024 bytes read", sum `9e298c41`, and "32768 bytes
  read", sum `e0ff7bdf`: each ROM got its own file back.
- **State save during music, without the record's write in the frame**: Vectorman 43 ms in the game's
  frame for the copy, 496 ms on the card beside the game, 1 underrun, 59.9 frames/s in those 2 s (2 frames
  not drawn); Comix Zone 31 ms and 465 ms, no underrun. Loads: 101 ms on the card, 32 ms in the frame that
  takes the state, no underrun. So the 0.5 s stall of the 12:38 run was the test's own write, as thought.
- **Settings**: read from the card at each start.
- **Sound**: `badge_listen` during run E: -49 dBFS before the game, -32 to -36 dBFS from the second
  Vectorman started.
- **Pictures**: dumps looked at for Golden Axe (in play) and Golden Axe III (player choice): right.

**A person's check.** The owner watched the badge during run E (Vectorman, then Comix Zone; 14:45 to
14:47) or the start of run F (the two test ROMs, then Ecco the Dolphin from 14:48:30): the messages came
through the coordinator at about 14:47 and 14:47:30, which puts them at Vectorman and Comix Zone. Their
words: "SEGA looks great imo" and "sounds great too". That is a person's check of the picture on the panel
and of the sound from the speaker, for build `ca0a4f880`, with whole pixels at volume 45. It says nothing
about the keys, a pad, the list, the menu or play by hand: the script pressed the buttons. Later the
coordinator passed on a third remark about that run: "very SEGA sounding".

**The owner's play test by hand**, 2026-12-26 after 15:40, on the same installed build (ELF `ca0a4f880`),
with their own Mega Drive games. The coordinator had asked them to try PicoDrive's F2, F3, F4 and a USB
controller; the answer: "loading, saving, picture size, keyboard and USB controller all work <3". The
coordinator reads these words as being about PicoDrive and was confirming that with the owner when this
was written. Taken so, checked by hand: the keyboard, a USB controller, saving and loading a state,
the picture size. Not checked by hand, as far as the words go: a battery save across a restart (by script
only), two players, the menu's other lines (pad, players, machine, drawing, reset), the television shape
by eye, a Master System or Game Gear game, a long session. (A remark about F2 and F3 doing nothing, seen
in passing, was about another port.)

Not done in this slot: Overdrive 2 (8 MB, SSF2 mapper: the upload alone is two minutes), the television
shape seen on the panel (the camera showed a black picture: not aimed at the badge), a time split per
part for Vectorman.

After the slot: the release build `ca0a4f880` stays installed (17 pages; 42 free), no test script is on
the card, `settings.txt` is back to the defaults (whole pixels, volume 60), the badge is in BadgeLink mode
in the launcher. The saves folder holds the test's state files of Vectorman and Comix Zone.

## The release, prepared (2026-12-26; published later that day, see "Released")

The owner's word, through the coordinator, about 15:30: publish as the SNES emulator was, free of charge
and with the source beside the binary, after their test play. Until the owner has played and says so:
no repository on GitHub, no push, no tag, no pull request.

Prepared:

- Version 0.1.0: `metadata/metadata.json`, `CHANGELOG.md` (dated 2026-12-26, with what was tested).
- `LICENSE` and `metadata/LICENSE` (the same text: our words, then PicoDrive's `COPYING`); the README's
  "Licence: free, not for sale".
- The app repository's validator (`.validator/validate.js`, schema of 2026-12-26) passes on
  `metadata/metadata.json`. It allows no comma in the description and at most 256 characters.
- The branch is `main`, which the CI file builds; a `v*` tag makes a GitHub release with `picodrive.bin`.
- A store folder beside this repository, `~/Projects/store-releases/picodrive`: the app repository's
  entry (`com.annejan.picodrive/`), the release notes, the pull request text, and `build-info.txt` with
  the commit, size and checksum of the binary in it.

**One public commit.** The owner, through the coordinator, about 15:40: publish the code as one clean
first commit, without the older history. So:

- `main` is one root commit with the whole tree, and the two submodules at the commits they had. It is
  the only branch that is ever pushed.
- The working history (every commit from the scout to the preparation of the release) stays in this repository on
  the branch `private/history`, which is never pushed. Where these notes say "private history" with a
  commit id, the commit is there and is not public.
- Why: the working history holds a path in the owner's home folder (an `.IDF_PATH` file of one early
  commit) and the name of the folder where the owner keeps BIOS files (early texts of `SCOUT.md` and
  `NOTES.md`). Neither is in the tree of `main`.
- Checked on a clone of `main` alone (`git clone --single-branch --branch main`): 1 commit; no object of
  the clone holds the home path or the BIOS folder's name (every blob, tree and commit read with
  `git cat-file` and searched); no ROM, BIOS, save, state or dump among the file names; no
  `Claude-Session` line.
- A guard in this clone, `.git/hooks/pre-push`, refuses a push of anything but `main` and `v*` tags. It
  is local: another clone of this folder does not have it. The commands below name `main` and the tag,
  never `--all`, `--mirror` or `--tags`.

**Is the release what the owner plays?** The build on the badge is private history `8536e2b` (ELF
`ca0a4f880`). From there to `main`, `git diff 8536e2b refs/heads/main -- main components sdkconfigs CMakeLists.txt
Makefile partition_tables dependencies.lock .gitmodules port-kit` shows two changed lines, both comments
(the licence file's name in `pd_core.c` and `pd_fm1.c`). Everything else that changed is text, metadata
and CI. A binary built later differs in what the build stamps into it: the version (from `git describe`:
a commit id now, `v0.1.0` at the tag), the build's date and time, and the checksums over them.
`build-info.txt` in the store folder says how the two binaries compare, byte for byte. The binary of the
pull request is the one GitHub's CI builds at the tag: it should run on the badge once before the pull
request is opened.

**The commands, in order** (by the owner or the session the owner talks to; a sub-agent's `gh repo
create` was refused in a sibling port):

```sh
cd ~/Projects/tanmatsu-picodrive
git switch main
git status --short                      # must print nothing
git rev-list --count refs/heads/main    # 1: never the private history
                                        # ("main" alone is also the folder main/: git asks which)
tools/host/test_input.sh && tools/host/check.sh ~/Projects/tanmatsu-picodrive-testroms && reuse lint

# 1. (done: the changelog's date and tests are in the one commit of main)

# 2. the repository, public: the licence asks for the source beside the binary
gh repo create annejan/tanmatsu-picodrive --public --source . --remote origin \
  --description "Sega Mega Drive, Master System and Game Gear on the Tanmatsu badge (PicoDrive). Free, not for commercial use."
git push -u origin refs/heads/main:refs/heads/main   # main only: no --all, no --mirror
gh run watch                            # REUSE, host tests, release build: all green

# 3. the tag; CI builds it and makes the release with picodrive.bin
git tag -a v0.1.0 -m "PicoDrive for the Tanmatsu 0.1.0" refs/heads/main
git push origin v0.1.0                  # this tag only: no --tags
gh run watch
gh release edit v0.1.0 --notes-file ~/Projects/store-releases/picodrive/release-notes.md

# 4. CI's binary into the store folder, and once on the badge
gh release download v0.1.0 -p picodrive.bin -D ~/Projects/store-releases/picodrive/com.annejan.picodrive --clobber
#    install it over badgelink (never a serial flash), start a game, then fill in the two FILL IN
#    lines of ~/Projects/store-releases/picodrive/pull-request.md

# 5. the app repository
cd ~/Projects/app-repository
git fetch upstream && git switch -c add-picodrive-0.1.0 upstream/main
cp -r ~/Projects/store-releases/picodrive/com.annejan.picodrive .
(cd .validator && npm install && node validate.js ../com.annejan.picodrive/metadata.json)
git add com.annejan.picodrive && git commit -m "Add PicoDrive 0.1.0"
git push -u origin add-picodrive-0.1.0
gh pr create -R Nicolai-Electronics/app-repository --head annejan:add-picodrive-0.1.0 \
  --title "Add PicoDrive 0.1.0" --body-file ~/Projects/store-releases/picodrive/pull-request.md
```

The pull request's body: the title line at the top of `pull-request.md` is for `--title`; take it out of
the body. Check the app repository's default branch name before step 5.

## Released: 0.1.0 (2026-12-26)

The owner typed the commands; the coordinator reported it. Read back with `gh`, not from memory:

- Repository `https://github.com/annejan/tanmatsu-picodrive`, public; `main` is the one root commit
  `cbaf8ba`; the tag `v0.1.0` points at it. `private/history` was not pushed.
- Release `v0.1.0`, published 2026-12-26 14:49 UTC, with CI's `picodrive.bin`: 1,093,936 bytes (the size
  of the local builds), sha256 `98e069ee0ef66e4b4c78ac40242cf3c202205783f390bb29dff442e3187f5da6`. So the
  CI file's first run passed. Not compared byte for byte with the local build here.
- The owner played CI's binary on the badge with a USB controller: "played a bit of altered beast with
  controller . . was great (not a good game . . but it runs graat) so yes !" (through the coordinator).
- Pull request 372 in `Nicolai-Electronics/app-repository`, "Add PicoDrive 0.1.0", opened 14:53 UTC and
  merged (the coordinator: 15:56).

From here on `main` gets ordinary commits on top of `cbaf8ba`; they are pushed only on the owner's word.

## Demos and homebrew (2026-12-26, on the PC)

The owner's order after the release: scene demos and free homebrew for every machine the app plays, to
test the emulator. Nothing here ran on the badge yet. No commercial ROM, nothing from a ROM site; nothing
is in git. Downloads: `~/Projects/tanmatsu-picodrive-testroms/dl/<name>/` (the archive and its unpacked
files). The set for the card: `~/scout-data/sdcard/sega-homebrew/{megadrive,sms,gg}` with `MANIFEST.txt`
(title, maker, year, source, terms, bytes, sha256): 39 files, 33.8 MB (Mega Drive 29.6 MB, Master System
and SG-1000 3.4 MB, Game Gear 0.8 MB). Overdrive, Overdrive 2 and Project MD are not in it: the
coordinator copies those.

How it was run: `tools/host/pd_host` (the badge's source list, defines and glue; 32 kHz, the YM2612 on a
second thread) with two new switches: `PD_CSV` (host instructions of the main thread, frame by frame) and
`PD_SHOTS` (a picture every n frames). `tools/demos/run.sh`, `ref.sh` and `pair.py` make the sheets: our
picture beside the reference's at the same frame numbers. No input was given to demos.

The reference. Genesis Plus GX (the scout's build) is right for the Master System demos but wrong for two
Mega Drive demos where PicoDrive is right: noise in Convolved (the maker's own screenshot looks like ours)
and in the ribbon part of The Kessler Incident. For the Mega Drive the reference is BlastEm (the libretro
core, `libretro/blastem` `efdf9c9`, built in `build/blastem`, 3 minutes on one core), which the makers of
the Kessler demo name. `scout/harness.c` now also takes a core that draws 32-bit pixels and full option
names (`-o genesis_plus_gx_region_detect=pal`).

Estimate for the badge, first form: 4.1 ms a million main-thread instructions, from Overdrive (2.65 M
mean and 4.13 M in its heaviest 300 frames here, 10.8 ms and 17.2 ms measured on the badge in the 05:45
run). **Corrected after Overdrive 2 ran on the badge** ("Overdrive 2 on the badge" below): a line through
the origin is too steep for heavy frames. The fit over 215 two-second windows is **ms = 2.75 + 3.30 x M**
(correlation 0.98). At 3 M both forms give 12.6 ms; at 6.3 M the old one says 26 ms and the badge needed
22 to 24. The "Badge, estimate" column below still has the first form: read it as 1 ms too high at 4 M
and 2 to 3 ms too high at 6 M. A frame has 16.7 ms at 60 Hz and 20 ms at 50 Hz. Past that the app skips
pictures (at most three in a row) and the sound goes on.

| Mega Drive | Hz | Ends | Heaviest 300 frames, M | Badge, estimate | Picture against BlastEm |
|---|---|---|---|---|---|
| Overdrive (Titan, 2013) | 50 | first 4500 frames run | 4.13 | 17 ms (measured 17.2) | same at the 7 frames compared |
| Overdrive 2 (Titan, 2017), 8 MB, SSF2 mapper | 50 | frame 23569 (7 min 51 s), to its end | 6.37, worst frame 7.03 | 26 ms, worst 29 ms: 4370 of 25000 frames (17%) over 20 ms, in seven stretches between frames 6532 and 19901 | same parts at the same frames, 24 frames compared (every 1000th) and 12 more; where colours are random (frames 19700 to 20000) the shapes agree |
| The Spiral (Resistance, 2019), 60 Hz file | 60 | 12215 | 3.09 | 12.7 ms | same, against Genesis Plus GX only |
| The Spiral, 50 Hz file | 50 | 8441 | 3.25 | 13.3 ms | same |
| Masiaka (Resistance, 2017) | 60 | loops its credits | 3.15 | 12.9 ms | same (Genesis Plus GX) |
| The Kessler Incident (Resistance, 2023), 6 MB, SSF2 | 60 | 16620 | 3.43 | 14.1 ms | two faults, below |
| Red Eyes (Remute, 2019) | 50 | loops | 3.48 | 14.3 ms | same (Genesis Plus GX) |
| Malabars Bumper (Resistance, 2016) | 60 | end text loops | 2.84 | 11.6 ms | same parts; its physics run a few frames apart |
| Day Trip (Planet Earth, 2013) | 60 | 9746 | 3.16 | 13.0 ms | same |
| MD-NICCC (Titan, 2019) | 50 | 5317 | 3.19 | 13.1 ms | same |
| Convolved (Resistance, 2025), 32 KB | 60 | loops | 3.97, worst frame 4.81 | 16.3 ms, worst 19.7: at the limit, some pictures skipped | same |
| Zsenilia (Resistance, 2015) | 60 | loops | 2.55 | 10.5 ms | same; BlastEm's scroll text is garbled where ours reads as in the maker's screenshot |
| L'Abbaye des Morts (game) | 60 | title and first rooms | 2.00 | 8.2 ms | not compared |

Every Mega Drive file chose 50 or 60 Hz from its own header, as its maker meant.

What is wrong, and whose it is:

- **The Kessler Incident, the launch film** (frames 12000 to 13900): our film is over at frame 13780 and
  the screen is black for 1.7 s until the music brings the next part; in BlastEm the film runs until
  13880. The text of the part before (frame 11400) is also gone a little early. The film is decoded as
  fast as the 68000 goes, so PicoDrive's 68000 gets about 5% more done there than the real machine.
  Unmodified PicoDrive (the scout's libretro builds, FAME and Musashi both) does the same: upstream's,
  not our glue. The demo writes bank 12 of a 12-bank ROM once (frame 13783, "missing bank @ 600000");
  that is the player stepping past the end, and mapping it elsewhere changes nothing (tried bank 0 and 4
  in gdb).
- **SMS VDP Test** (FluBBa): three of sixteen "misc" tests fail (frame interrupt HCount, line interrupt
  HCount, VINT flag HCount). The core's interrupt position inside a line; upstream's.
- **Ours, fixed**: a Master System demo made for 50 Hz runs out of step at 60 Hz (Lambo never reaches its
  end), and such a ROM has no word for 50 Hz in it. `settings_region_for_file()`: with Machine "as the
  game asks", a file whose name has "(PAL)", "[PAL]", "(Europe)", "(E)" or "50Hz" runs at 50 Hz. Host
  test in `tools/host/test_input.c`. With 0.1.0 the player sets Machine to "Europe, 50 Hz" by hand.
- Not a fault: Overdrive 2 and the 50 Hz demos draw 224 lines; BlastEm shows 240 with the borders.
  PicoDrive does not draw borders, so effects in the border cannot show.

Master System demos at 50 Hz against Genesis Plus GX at 50 Hz: Lambo, Be No Sqr, Chunky Disaster, In
Black and The Synchrobots give the same pictures; Chunky Disaster and The Synchrobots are identical pixel
for pixel at every compared frame, In Black at all but two. All end. Heaviest 1.4 to 1.7 M: 6 to 7 ms.

Games and tools, 3600 frames each with a pad script (button 1 and Start now and then, then right and
fire): all 22 reach play. Master System 0.8 to 1.4 M, Game Gear 0.7 to 1.2 M, SG-1000 1.1 to 1.2 M: 3 to
6 ms. The YM2413 FM Tool costs 2.9 M (12 ms) and gives sound. The Game Gear Hicolor Demo (palette
changed every line) shows its pictures.

What the set covers: 50 and 60 Hz on all machines; the Sega mapper up to 512 KB and ROMs without one;
battery RAM (Flight of Pigarus); the FM unit; two players (KunKun & KokoKun 2, Bara Buru, Super Uwol);
Game Gear palette and Start; SG-1000 (`.sg` in `/roms/sms`); the Mega Drive's 256 and 320 pixel modes,
SSF2 mapper at 6 and 8 MB, 224 and 240 lines and the six-button pad through the 240p suite.

Not covered, and not judged:

- **Sound was not compared with a reference**: only that there is sound. FM CSM mode, PCM through the
  Z80 and the Game Gear's stereo are for a person's ear on the badge.
- No free ROM was found for the Codemasters or the Korean mapper; Master System 224 and 240 line modes
  only through the VDP test's screens, not looked at one by one.
- Demo pictures were compared as small pictures every 600 or 1000 frames, and numerically; a fault that
  lasts less or is a few pixels wide can have passed.
- Two years in the manifest are from memory and marked so.

Overdrive 2 and memory: the app loads a ROM whole. The file is 8,386,056 bytes, 8 MB in RAM; the badge
had 29.6 MB of PSRAM free with a small ROM loaded, so all of it fits and nothing is cut. It ran on the badge the same
afternoon (below): loaded in 3.8 s, least PSRAM free 20.5 MB.

### Overdrive 2 on the badge (2026-12-26, 16:15 to 16:26, the coordinator's run)

The released CI build 0.1.0 (ELF `37d65ce07`), by `autorun.txt`, 600 s, `region=2`; the record is
`docs/badge-runs/2026-12-26-overdrive2.txt`. Loaded in 3753 ms (estimated: about 4 s). 29943 frames in
600.1 s: 49.9 frames/s, 49.4 drawn; 13.4 ms a drawn frame, 7.1 ms one not drawn; FM on core 1 4.0 ms;
the longest drawn frame 54.3 ms; 2425 of 29633 drawn frames over 20 ms (8.2%); no underrun in play; least
PSRAM free 20.5 MB. The owner watched and listened to the end, saw the credits and the Titan logo: "yes
very smooth", "looks and sounds really great".

My PC estimate said 17% of frames over 20 ms; measured 8.2% of 600 s, of which the last 130 s are the
quiet end screen: about 10% of the demo itself. Stretch by stretch, the PC's heavy stretches against the
badge's two-second lines in the same frames:

| Frames | PC, M a frame | Badge, ms a drawn frame | ms a million | Pictures not drawn a second |
|---|---|---|---|---|
| 6532 to 7066 | 4.95 | 18.5 | 3.73 | 0 |
| 9189 to 9738 | 5.16 | 20.5 | 3.98 | 2.8 |
| 10156 to 11077 | 5.16 | 19.1 | 3.70 | 0 |
| 13217 to 14305 | 6.31 | 21.9 | 3.47 | 6.9 |
| 14562 to 14823 | 6.32 | 23.8 | 3.77 | 13.0 |
| 16160 to 16921 | 5.48 | 20.2 | 3.69 | 2.5 |
| 19368 to 19901 | 5.70 | 20.6 | 3.62 | 3.3 |

The speed stayed at 49.9 frames a second in six of the seven (49.5 in the fifth); about 300 pictures were
left out in all. Two of my seven stretches stay under 20 ms on the badge: that is the 17% against 8%.
Why the line does not go through the origin: a frame has a fixed part (the wait for the sound ring, the
copy to the panel's buffer) that the host count does not have, and the heavy frames are heavy in the
68000 and in video loops that the P4 runs at a better rate than its average.

### The set on the badge (2026-12-26, 17:16 to 17:32, build `0cff976`)

Installed over 0.1.0: the release build of `0cff976` (1,094,208 bytes, 17 pages, 3 free; version string
`v0.1.0-3-g0cff976`, ELF `64c5b0c33`), as revision 2. The 39 files went to `/sd/roms/{sms,gg,megadrive}`
over badgelink one at a time, about 8 minutes; every size on the card is the staged size. Then six jobs
by `autorun.txt`; record `docs/badge-runs/2026-12-26-homebrew.txt`, the six pictures in
`2026-12-26-homebrew.png` (all six are the right scene: Lambo's car, Chunky Disaster's tunnel, Wing
Warriors' "game over", Cheril Perils in play, Convolved, Kessler's "we've been watching you").

| Job, 40 s each | Machine and Hz the app chose | Frames/s, drawn | ms a drawn frame | Longest | Over the frame time | Underruns |
|---|---|---|---|---|---|---|
| Lambo (PAL) | Master System 50 Hz | 49.8, 49.8 | 4.4 | 5.6 | 0 of 1995 | 0 |
| Chunky Disaster (PAL) | Master System 50 Hz | 49.8, 49.8 | 5.0 | 6.6 | 0 of 1995 | 0 |
| Wing Warriors | Game Gear 60 Hz | 59.8, 59.8 | 2.1 | 4.0 | 0 of 2393 | 0 |
| Cheril Perils Classic (`.sg`) | Master System 60 Hz | 59.8, 59.8 | 4.7 | 6.1 | 0 of 2394 | 0 |
| Convolved | Mega Drive 60 Hz | 59.8, 59.8 | 12.6 | 34.1 | 33 of 2397 | 0 |
| The Kessler Incident, first 45 s | Mega Drive 60 Hz, loaded in 2.6 s | 59.8, 59.8 | 10.3 | 42.6 | 2 of 2696 | 0 |

- **The name rule works on the badge**: both "(PAL)" files ran at 50 Hz with Machine "as the game asks"
  and no `region=` in the job.
- An SG-1000 file runs from `/sd/roms/sms`; the app's line calls the machine "Master System".
- Wing Warriors wrote its battery RAM in play (a file in `/sd/picodrive/saves/gg`).
- Convolved: 12.6 ms mean over its first 40 s against the PC's 3.97 M in its heaviest five seconds, which
  the fit puts at 15.9 ms; every picture drawn, 1.4% of frames late.
- Nobody watched or listened: the pictures are the panel's buffer read back, the sound is "no underrun".
  The pad fix was not tried on the badge (it needs a hand that unplugs a mouse).
- Left: 0.1.1's build installed, no `autorun.txt`, BadgeLink mode, claim released. No other app touched.

## The common menu (2026-12-28, on the PC; branch `menu`, nothing published)

The owner's order: one menu for all emulators, built into PicoDrive first as a test version. The four
choices: the pad's bottom button chooses; a game goes on where it was left; the power button always opens
our menu; the menu is a shared part of the port kit. During the work the owner chose the look of the
Commodore 64 app's menu over the design's pictures, and asked for a list that moves better than that
app's.

- **The kit**: `tpk_menu` on branch `menu` of tanmatsu-port-kit (worktree `~/Projects/tanmatsu-port-kit-menu`,
  commits `9236e92`, `8bddb6a` and `833b136`, not pushed). This repository's `port-kit` submodule points at
  `833b136`, which is on no remote yet: **the kit's branch must be pushed before this branch can be.**
- **The touch**: the test builds had the Mega Drive's gold `D6BC5A` and a mark of three buttons, from
  `~/Projects/emulator-menu-design/v4/MACHINES.md`, behind one line (`GAMEMENU_TOUCH` in
  `main/gamemenu.h`, with the mark in `main/menu_mark.h`). On 2026-12-28 the owner chose the same blue
  for all machines ("same color is probably best"): the line and the mark are gone from this app, and
  the kit keeps the option. Every picture of a badge run in these notes and in `docs/badge-runs/` is
  of a gold build. Contrast in the
  panel's 16 bits on the chosen row: gold 8.59, the common blue 4.95; the red for errors is 4.99 on the
  ground and 4.64 on the bars and never stands on a row (there it would be 4.12).
- **The list's pace** is the Commodore 64 app's new one, which the owner tried by hand ("yes all 5"): a
  held direction comes again after 350 ms, every 90 ms, from 1.2 s on every 35 ms; a page is the rows
  less one; two rows of context.
- **This app**: `main/gamemenu.c` has the rows and nothing of the hardware; `main/main.c` does the work
  (`menu_slot()`, `menu_save()`, `menu_load()`, `menu_changed()`). The old list and the old menu are
  gone, and with them the events they needed in `main/input.c` (directions, Enter, the repeat).
- **Where a game goes on**: `<file name with its ending>.resume` beside the saves. It is written when the
  menu opens, by the saver's task, beside the menu: the only way out of a game is through the menu, and
  holding the power button cuts the power after its press has opened the menu. What F2 or F3 began just
  before is waited for first. If the write fails, it is written when the game is left. A start reads it;
  Restart removes it; a change of Region removes it at once, and that game starts from its beginning the
  next time (the state is of the other machine).
  PicoDrive's state does not hold the battery RAM (`pico/state.c` has no chunk for it), so going on
  never puts an old battery save back.
- **A game's own choices** are in `games/<file name with its ending>.txt`, not beside its saves: the
  folder of the saves is named after the system, the system is known only after the load, and Region must
  be known before it.
- **The clock**: the day and time on a slot's row are the file's time. The app sets the system clock from
  the badge's clock (`bsp_rtc_update_time()`) and the time zone from the launcher's NVS key
  (`system`/`tz`). A file from before 2025 shows "saved" in place of a time. Not tried on the badge.
- **The keyboard task** of the board support and the timer task go to priority 7 at the start
  (`raise_key_tasks()`), with the log line "Keyboard task: raised".
- **The test build**: `make build DEVICE=tanmatsu RELEASE=1 TEST=1` gives
  `build/tanmatsu-test-release/application.bin`, 1,143,840 bytes (18 AppFS pages; 0.1.1 is 1,094,208),
  slug `test.picodrive`, title "PicoDrive menu test", and everything it writes in **`/sd/picodrive-test`**
  (saves in `/sd/picodrive-test/saves/megadrive`, `sms`, `gg`). It reads the same `/sd/roms`. The released
  app, `/sd/picodrive` and its saves are not touched; the test build does not see those saves either.
- **Tests on the PC** (one core, address and undefined-behaviour checks on):
  - the kit's `components/tpk_menu/test/run.sh`: a small app with a console's rows by keys only, by pad
    only and by mouse only, the rules, the colour and the mark, and a list of 500 names (61 rows in 3
    seconds of a held key); 716 pictures, each one that was drawn in parts compared with the whole page
    drawn anew. In that list (13 names a page) a step is 47,045
    pixels, a step that moves the list 299,613, the whole page 409,079.
  - `tools/host/test_menu.sh`: PicoDrive's own pages by keys only, by pad only and by mouse only: the
    menu, Save and Load with their slots, a save that fails, an empty slot, every option, the keys of
    both machines, Restart with its question, Other game, the start without a game, the three errors;
    398 pictures. Faults put in on purpose: in the kit 7 of 7 at first, and an eighth showed a flag that
    did nothing (removed); then 15 of 16 for the pace, the pages, the colour and the mark (not found:
    nine folders deep, which no test walks); 10 of 10 here, after one blind spot was closed (Left on a
    slot going right gave the same record, because the test's slots were symmetric).
  - `tools/host/test_input.sh`: the keys, the pad, the settings with the last file, a game's own choices,
    the file helpers.
- **A review of the diff** by a second reader found five faults, all in where the game goes on, and all
  are repaired: with F2 or F3 still on its way when the menu opened, nothing went to the card at the
  opening; a battery save could be dropped behind one that was being written; after a change of Region
  the state of the old machine stayed on the card until the game was left, and a power cut in between
  made the next start read it; a load by F3 could land inside the menu without a word; "Game.md" and
  "Game.zip" shared one place to go on from (the slots and the battery RAM still share theirs, as in
  0.1). Not changed: a key that closes the menu and is still down is not down for the game until it is
  pressed again (wanted: Enter is Start); a state file of another program that is larger than a state
  is read cut off and then refused.
- **A player by script** for the badge (`keys=` in `autorun.txt`, `player_task()`): keys and the power
  button go into the board support's queue with its own `bsp_input_inject_event()`, so everything from
  the queue on is the real path. Not the coprocessor that reads the real keys, and no gamepad or mouse:
  those are USB reports, and nothing in the app can make one. `many=500` makes a folder of 500 empty
  files (`/sd/picodrive-test/many`) for the list.
- **The speed of a game** on the badge is in "The menu on the badge" below. What the PC shows: the 63 objects of
  the `picodrive` component are the same in every section and relocation in this build and in 0.1.1's
  (97,246 lines of `objdump -s -r` after `objcopy -g`), and the two `sdkconfig` files differ only in the
  kit's new option. The frame loop reads the mouse's buttons too and no longer asks for a repeat.
- **Not done on the PC**: no real save or load of a slot, no real clock, no real USB pad or mouse, no
  speed figure, no picture of the panel. The badge run below did all of these but the USB pad and mouse.

### The menu on the badge (2026-12-28, 02:01 to 02:19, test build, slug `test.picodrive`)

The coordinator's slot of 25 minutes, the owner asleep: every run with `set volume=0`. Nothing was
written outside `/sd/picodrive-test`; the released app and `/sd/picodrive` were not touched. The record of
all three runs is `docs/badge-runs/2026-12-28-menu-test.txt`, eight of the panel's pictures are
`docs/badge-runs/2026-12-28-menu-test.png` (in gold, the test builds' colour; the menu of 0.2.0 is
the common blue).

**Run A, the speed of a game with the menu closed** (build `d85606c`, 1,143,840 bytes, ELF `680bebc06`):
the six jobs of 26 December (build `0cff976`, "The set on the badge"), 40 s each, Kessler 45 s.

| Job | frames/s | ms a drawn frame, now (26 Dec) | longest, now (26 Dec) | over the frame time, now (26 Dec) | underruns |
|---|---|---|---|---|---|
| Lambo (Master System, 50 Hz) | 49.9 | 4.4 (4.4) | 5.7 (5.6) | 0 (0) | 0 |
| Chunky Disaster (Master System, 50 Hz) | 49.8 | 5.0 (5.0) | 6.5 (6.6) | 0 (0) | 0 |
| Wing Warriors (Game Gear) | 59.8 | 1.7 (2.1) | 3.4 (4.0) | 0 (0) | 0 |
| Cheril Perils Classic (SG-1000) | 59.8 | 4.6 (4.7) | 5.9 (6.1) | 0 (0) | 0 |
| Convolved (Mega Drive) | 59.8 | 12.5 (12.6) | 46.5 (34.1) | 33 of 2396 (33 of 2397) | 0 |
| The Kessler Incident (Mega Drive) | 59.8 | 10.3 (10.3) | 43.3 (42.6) | 2 of 2696 (2 of 2696) | 0 |

The same within 0.1 ms, but two figures: Wing Warriors is 0.4 ms faster (Z80 0.2 against 0.4, video 1.0
against 1.2; not looked into), and Convolved's one longest frame is 46.5 ms against 34.1 with the same
33 frames over the frame time. Convolved's parts are the same as then: 68000 3.2, Z80 1.1, video 7.6.

**Run B, the menu by script** (build `41fab53`, ELF `940751a62`; the `keys=` player, so the board
support's own queue: keys and the power button, no gamepad and no mouse):

- The power button opens the menu and closes it, in the Mega Drive demo and in the Game Gear game. Every
  page's picture was looked at: the menu, Save with slot 3 chosen by Right, the menu after the save ("3
  28 Dec 02:09": the clock and the time zone are right), Options (Volume 0 after the test's set line),
  Keys, the file list, the Game Gear's menu and its Options (no Pad row, no Drawing row). They are as the
  PC's pictures.
- **Save and Load in the menu**: slot 3 written (141,191 bytes, 370 ms on the card) and read into the
  game (99 ms); the game shows "Saved in slot 3" and "Loaded slot 3". **F2 and F3 in play**: 647 ms and
  92 ms on the card, 32 and 67 ms in the game's frame, no underrun.
- **Going on**: the second job of each game says "where it was left, 141191 bytes: the game goes on
  there" (Game Gear: 74,696 bytes); the pictures show the demo far in and the game's high scores, not a
  start. The Game Gear's picture cut the line "Going on where you left" at "you": 23 letters, the
  picture holds 20. It is "Where you left off" now (`95bdcd8`; run C's picture shows it whole).
- **Where the game is, written when the menu opens**: 141 KB in 392, 414, 654 and 510 ms, 75 KB in 433
  and 343 ms. Some are longer than the half second that a held power button leaves. `safefile_write()`
  writes a new file and renames it, so a cut in the write leaves the state of the time before.
- **The long list** (500 empty files and the demo in `/sd/picodrive-test/many`, 502 rows, 13 on a page):
  Other game opens the list on the game that runs (row 60); Home goes to `..`; Down held for 3000 ms
  ends on row 61 (the rule gives 61 or 62: the PC's test had 61); Right twice is 24 rows; `m` goes to the
  first name with M (row 234); End is the last row (501), with the scrollbar at the bottom.
- **The menu's drawing**: 73 pictures in the list's job, 6.1 ms each, the longest 10.4 ms; in the other
  jobs 2.8 to 6.3 ms each, the longest 10.9 ms (a whole page).
- **Open: underruns of the sound ring** where the sound stands still anyway. A save or a load from the
  menu: 15 and 16; going on at a start: 20, 12 and 8; the menu without save or load, and F2 and F3 in
  play: none. 0.1.1 has none at a game's start. Not looked into, and not heard: the volume was 0.
  **Later the same night: these were the test's own pictures**, not the save, the load or the start:
  see "After the slot" below.
- Making the 500 files took 69 s on the card (139 ms a file), taking them away 24 s (`clear_many()`,
  new in `41fab53`: the first build left the folder on the card).

**Run C** (build `95bdcd8`, 1,144,416 bytes, 18 AppFS pages, ELF `9a533f80b`): Wing Warriors goes on,
"Where you left off" fits, the Game Gear's Options are right. **This build stays on the badge for the
owner.**

Left on the card in `/sd/picodrive-test`: `settings.txt` (volume 60 again, written by hand after the
last run), the record and the logs, 28 `shot*.raw` pictures, and what the test's games left: Convolved
(`/sd/roms/megadrive`) and Wing Warriors (`/sd/roms/gg`) go on where the test left them, and
Convolved's slot 3 holds the test's save. No `autorun.txt`, no folder `many`. The badge's MCP tools
cannot take a file away; `badgelink.sh fs delete`, `rmdir` and `mv` can, and nobody used them here.

**Not tried on the badge**: a USB gamepad and a USB mouse in the menu (a script cannot make their
reports; the PC's tests cover them through the kit's stand-in), the volume by ear, a game of the
owner's.

## The same menu in the Amiga app (2026-12-28; a test version, nothing published)

The coordinator's order after the owner's "yes": the common menu in the Amiga emulator too, on a local
branch, with every row of its old menu kept (disk swap, second drive, Kickstart, mouse port).

- **Where**: worktree `~/Projects/tanmatsu-amiga-menu`, branch `menu` from `main` (0.16.4, `9e7e7fe`);
  commits `c6919e6`, `2d24d12` and `81a5635`, not pushed. The main checkout `~/Projects/tanmatsu-amiga` belongs to
  another session and was not touched. Its `port-kit` submodule is new and points at `1f18a74` of the
  kit's branch `menu`, which is on no remote.
- **The kit's branch `menu`** has seven commits now: `9236e92`, `8bddb6a`, `833b136` (what the PicoDrive
  test build of the badge run above has), `2aa78db` (the USB library's core is a build choice),
  `3604cde` (each list keeps its own place), `25c2482` (a click at a list's edge does not move the
  list) and `1f18a74` (a click with no pointer on the screen chooses nothing; a button held from the
  game is no press when a key waits at the first look). `3604cde` and `25c2482` were found by the
  Amiga's test by mouse, `1f18a74` by a second reader of the Amiga's glue. This repository's submodule
  is at `1f18a74` from `7bee129` on.
- **A second reader** of the Amiga's glue found no crash and no lost data, and ten smaller faults.
  Repaired: the two in the kit; Other game restarted without a question; opening the menu did not let
  go of the keys' joystick in port 1 nor of the CD32 pad's buttons on the keys (older than the branch);
  fire stayed dead after the menu while a direction was held, on pads whose D-pad is buttons; the notes
  before work that takes seconds were gone; a reason of two lines. Left for the owner: Select with
  Start on the CD32 gives the game Play before the menu opens; the CD32 and the CDTV have no row for a
  second floppy drive.
- **The rows**: Back to the game, Disk (Left and Right put the next disk in and the menu stays; Enter
  shows all), Save, Load (four slots; gone with a hard disk in), Options, Other game, Leave. Options:
  Volume, Picture, Port 1, Second drive, Hard disk, Kickstart, Machine, Disk writes, Hard disk writes,
  Colours, Draw rate, Speed figures, Keys, Restart (v4's order). On the CD32 and the CDTV "CD" stands
  in the place of Disk. The touch is orange `E8913C` with a floppy mark (`AMENU_TOUCH` in
  `components/port/amenu.h`, one line).
- **What changed for the player**: the power button opens and closes the menu and two presses no longer
  leave; the wheel's click opens the menu and is no longer the Amiga's middle button; four slots (three
  before); the app's own USB library is gone for the kit's (`tpk_badge_hid`, tasks on core 0; the USB
  host library went from 1.6.1 to 1.7.0, PicoDrive 0.1.1's).
- **Not in it**: a game does not go on where it was left (a state is 1.2 to 10 MB and takes seconds to
  write; with a hard disk in there are no states at all: the owner must say what they want here), and
  the questions at the start are the old ones, not a file list.
- **The test build**: `make build DEVICE=tanmatsu RELEASE=1 TEST=1` gives `test.amiga`, "Amiga menu
  test", 2,172,800 bytes (34 AppFS pages). It reads Kickstarts and disks from `/sd/amiga` and writes its
  own choices, states, log and figures in **`/sd/amiga-test`**. A new blank hard disk still goes to
  `/sd/amiga`, and "Disk writes" writes the image in the drive.
- **Tests on the PC**: `hosttest/amenutest.sh`, every page by keys only, by pad only and by mouse only
  against a stand-in Amiga that writes down what it was asked: 1044 pictures, each one drawn in parts
  compared with the whole page. A debug build plays the menu by script on the badge (`keys` in the
  `autorun` file, as PicoDrive's), and `amenutest.sh --keys "<steps>"` plays the same line on the PC
  first.
- **The licence**: the app is GPL-3.0-or-later; the kit's menu is MIT, its letters are Saira's
  (OFL-1.1). `LICENSE` and `LICENSES/OFL-1.1.txt` say so, and `reuse --include-submodules lint` passes.
  The OFL lets a font be embedded in any software; the owner should know that it is in a GPL app.

### Both test builds on the badge (2026-12-28, 03:04 to 03:17, volume 0, nobody at the badge)

One claim of 25 minutes, folders `/sd/picodrive-test` and `/sd/amiga-test` only. Pictures and logs:
`~/Projects/emulator-menu-design/badge-2026-12-28-slot2/`.

- **PicoDrive `7bee129`** (the kit's menu at `1f18a74`; 1,144,624 bytes, 18 pages, crc32 on AppFS
  `0x8427b289`) is the installed `test.picodrive` now. A script of two jobs with Convolved: the menu,
  Options, the file list at the running game, and the game going on at the second start ("Where you
  left off"); four pictures of the panel's memory looked at, all right. Speed with the menu closed:
  14.2 and 14.3 ms a drawn frame, against 14.1 ms for the same place in the game with the build before
  (the first slot's second run; the game went on from the same saved place). The menu drew 9 pictures
  of 5.9 ms, the longest 11.4 ms. The underruns at a start that goes on are as before (33 and 20).
- **Cleaned by name** in `/sd/picodrive-test`: Convolved's `.resume` and slot 3, Wing Warriors'
  `.resume`, and 22 `shot*.raw` files (I had written 28 to the coordinator: the folder held 22).
  `settings.txt` is back at volume 60. Left: `settings.txt`, `record.txt`, the two logs, `games/`,
  and Wing Warriors' `.srm`.
- **The Amiga test build `81a5635`** (debug, 2,351,680 bytes, 36 pages) ran twice with an A500,
  Kickstart 1.3 and Desert Dream, and did on the badge what the PC replay of the same two lines said:
  run 1: the power button opens the menu; Right on Disk puts disk B in, Left disk A again; the Disk
  list shows "in the drive"; Save in slot 2 (1,142,784 bytes, 0.7 s), Load (0.2 s) and the Amiga goes
  on; Options; Port 1 to joystick and back; the Keys page; the Restart question with "No" chosen;
  Leave. Run 2: Second drive list, Workbench into DF1: (the notice shows in the Amiga's picture); the
  lists of hard disks, Kickstarts and machines; the Keys page; Restart, and the Amiga starts again;
  Leave. 21 pictures (13 and 8), each looked at: all as the PC's, orange with the floppy mark.
  The Amiga ran at 50 pictures a second and speed 100 between the menus, with no underrun after them.
- **The main task's stack**: 3796 bytes of 8192 were never used, and that mark did not move after any
  menu page (main menu, lists, Options, Keys, the question): the menu needs less stack than the app's
  start. Not reached by the scripts: a question after a list (Kickstart, Machine, Hard disk, Other
  game), which is one call deeper than the Restart question.
- **Found on the badge, older than the menu**: the Amiga app never sets the time zone. The Save and
  Load rows said "28 Dec 02:08" for a state saved at 03:09, and its files on the card carry UTC times
  (`fs_stat` of its log: 02:13:26 at 03:13 CET). PicoDrive reads `tz` from the NVS namespace `system`
  and is right. 0.16.4 has the same fault on its States page. Not repaired in the slot (no new build
  there); repaired after it on the branch, see "After the slot" below.
- **Left on the badge**: `test.picodrive` (`7bee129`) for the owner; `test.amiga` is deleted from
  AppFS again (ScummVM's test needs the room). In `/sd/amiga-test`: the settings file with the A500
  and Desert Dream, write protected, volume back at 100 (the app's default and the owner's own value),
  the two logs and `figures.txt`; my 13 pictures and the state of slot 2 are deleted. No script on the
  card.

### After the slot (2026-12-28, 03:18 to 03:30, PC only; nothing of this has run on a badge)

- **The Amiga app takes the badge's time zone** (`73c9e8e` on the Amiga's branch `menu`). The launcher
  keeps it in NVS, namespace `system`, key `tz`, as a POSIX string with the summer time rule; the app
  sets `TZ` before the first file is written. FAT keeps local time (`get_fattime()` uses
  `localtime_r()`), and `stat()` reads it back with `mktime()` and `tm_isdst = -1`: with the zone set
  at both ends a state's row shows the local time of the save, in winter and in summer. The clock
  needs no reading: the system's time survives the start from the launcher and was right on the badge
  (to the second, in UTC). A state saved by an older version keeps the time it shows.
  The test builds of that commit: debug 2,352,720 bytes (36 pages), release 2,174,464 bytes (34 pages),
  sha256 `66c00c9849926b368ed2205fc8a5a56e31b6d691ce091c578faae1ee79f16489`, version
  `v0.16.4-4-g73c9e8e`. **This exact build has not run on a badge**: the builds that ran were of
  `81a5635`, which differs by this change alone. (It ran an hour later: see "The Amiga's build of
  `73c9e8e` on the badge".) A badge run must show: in a debug build's log
  "clock: <the local time>, time zone <the launcher's string>", and on the Save row the local time of
  a state that was just saved.
- **The underruns "in play" were the test's own pictures.** The record's lines carry the ring's count
  every two seconds. In the three runs of this night it steps only where the script's `shot` wrote the
  game's picture to the card while the game played:

  | Run, job | Picture in play | Step of the count |
  |---|---|---|
  | B, job 1 | `shot1c`, 0.7 s after Save from the menu | 75 to 90: 15 |
  | B, job 1 | `shot1e`, 0.7 s after Load from the menu | 90 to 106: 16 |
  | B, job 2 | `shot2a`, 2 s after a start that goes on | 106 to 126: 20 |
  | B, job 4 | `shot4a` (Game Gear), 2 s after such a start | 126 to 138: 12 |
  | C, job 1 | `shot1a` (Game Gear), 2 s after such a start | 75 to 83: 8 |
  | D, job 1 | `shot1d`, 2 s after the menu closed | 75 to 108: 33 |
  | D, job 2 | `shot2a`, 2 s after a start that goes on | 108 to 128: 20 |

  No step anywhere else: not at the 16 pictures taken in the menu, at F2 and F3 in play, at the start
  that goes on in run D's job 1 (75 for the first 4 s of play), when the menu opens (which writes
  where the game is) or closes. For Save and Load from the menu the record has no line between the
  menu's close and the picture 0.7 s later, so it cannot part them from their pictures: their steps
  are a picture's in size, and the same card work with the menu open, or by F2 and F3, made none.
  The cause: `player_shot()` runs in the game's task (the picture must not change under the write) and
  `tpk_display_dump()` writes 153,608 bytes to the card there (the Game Gear's picture: less). The game
  stood still for 0.2 to 0.6 s (an underrun is 512 frames, 16 ms at 32 kHz; the ring holds about
  65 ms), and the audio task held the last sample. No player can cause it: only a test's script takes
  pictures.
- **The change** (`579419e`): a picture in play is a pause as the menu is one. The silence task feeds
  the ring during the write and the time is not in the job's figures. "Underruns in play" then counts
  only what a player would hear, and a picture right after a save neither hides nor fakes one. The
  test build of that commit: 1,144,784 bytes, sha256
  `aeda2e40530c62ca8f73bb24c2b510fa3a6bf1e767ec2db26aba988feb84693c`. **Not run on a badge, and not
  installed**: the badge has `7bee129`, whose game and menu code is the same.
- **What a badge run must show** (script `~/Projects/emulator-menu-design/slot2-ready/pd-autorunE.txt`:
  Save from the menu and a picture, Load from the menu and a picture, F2, F3 and a picture, then a
  start that goes on and a picture): "0 underruns in play" for both jobs, and the ring's count in the
  record's lines the same before and after each picture. A step that stays is then a real one, at the
  save, the load or the start, and it is to look into.

### Run E on the badge (2026-12-28, 03:38 to 03:41, volume 0): the pause for a picture holds

Build `579419e` as `test.picodrive` (1,144,784 bytes, crc32 on AppFS `0xa87a8197`), the script
`pd-autorunE.txt`, record in `docs/badge-runs/2026-12-28-menu-test-3.txt`.

- **No step of the ring's count at any picture in play** (four: after Save from the menu, after Load
  from the menu, after F2 and F3, after a start that goes on), where every such picture made 8 to 33
  before. The four pictures are right ("Saved in slot 3", "Loaded slot 3", the game, "Where you left
  off").
- **Save and Load from the menu, and a start that goes on: no underrun.** The count stood at 75 from
  the start through both, with a record line between each of them and its picture this time. Job 2
  (a start that goes on): "0 underruns in play".
- **One step stays, at F3 in play**: 75 to 76 in the two seconds in which F3 loaded slot 3 into the
  running game (job 1: "1 underruns in play"). Taking the state took 88 ms of the game's task this
  time. One underrun is 512 frames, 16 ms of a held sample, at the moment the game jumps to another
  place. The first slot's F3 made none (67 ms then): a load takes about as long as the ring holds
  (65 ms), so it comes out 0 or 1. It is in `7bee129` and in 0.1.1 as well: that code did not
  change. Not repaired; a repair would be to make the load a pause as the menu is
  one (silence before the state goes in).
- Speed: 60.2 and 60.1 frames a second, all drawn.
- **Left on the badge**: `579419e` as `test.picodrive` for the owner. The run's files are deleted by
  name (the state of slot 3, the `.resume`, six pictures), `settings.txt` is back at volume 60 and read
  back, no script on the card.

### The Amiga's build of `73c9e8e` on the badge (2026-12-28, 04:42 to 04:54, volume 0)

Record: `docs/badge-runs/2026-12-28-amiga-73c9e8e.txt` (the tool's answers word for word). Files:
`~/Projects/emulator-menu-design/badge-2026-12-28-slot4/`.

- **The time zone works on the badge** (debug test build, 2,352,720 bytes, by script). The log's line:
  "clock: 2026-12-28 04:43:04, time zone CET-1CEST,M3.5.0,M10.5.0/3". A state saved at 04:43:28
  (`fs_stat`) shows "1  28 Dec 04:43" on the Save and the Load row (picture `amiga3/shot-a.png`), and
  the laptop's clock said the same minute. Save 0.5 s, load 0.3 s, Leave from the menu: the launcher
  came back.
- **The release test build was started once, and it never reached `app_main()`** (2,174,464 bytes,
  sha256 `66c00c98...`). Its code segment starts at 0x40000020, is 0x14fffc bytes long and ends at
  0x4015001c, 28 bytes over a 64 KB page edge. The AppFS bootloader (badgeteam/appfs 2.1.0,
  `appfsBlMapRegions()`) counts a segment's pages from its length, without the 0x20 bytes that the
  segment starts into its first page: it mapped 21 pages where the code needs 22. In the last 28
  bytes lies the end of `esp_flash_app_enable_os_functions()` (0x4014ffda to 0x4015000c in the
  ELF), which `esp_flash_app_init()` calls before `app_main()`. The app hung there. It asked no
  question, read no settings and switched no amplifier on. The coordinating session found this the
  same day, with cpu0 at 0x40150004 (Amiga branch `menu`, `265a5f5`; the bootloader's repair is
  badgeteam/esp32-component-appfs pull request 6). Checked here on the file:
  `tools/check-page-tail.py` says "the last 28 bytes of the segment at 0x40000020 (0x14fffc bytes)
  are not mapped by the bootloader", and the debug build of the same commit passes.
  In the slot nothing showed where the app stood: the console said nothing, and the camera's two
  pictures were black.
  `badge_recover` with this build's ELF said twice "cpu0 sent to bsp_device_restart_to_launcher
  (0x40125802, application.elf), but the launcher did not answer", each time after 3.5 minutes and
  five `BADGELINK`: it ran the app's restart function in an app that had not finished its start.
  `badge_recover` with `rom_reset` brought the launcher back in 23 s.
- **This file cannot start on a badge with that bootloader, so it shows nothing about the app's
  way out.** The repair in the app is `265a5f5`: 128 bytes in `app_main()` that never run move the
  end of the code off the page edge, and `make build` checks each binary. The owner tried that
  build by hand on 2026-12-28: "yes works perfectly".
- Left as found: `shot-a.raw` and the state deleted by name, `test.amiga` out of AppFS (56 pages
  free), `amiga500.cfg` back at the start settings (A500, Desert Dream, volume 100; read back and
  compared), no script on the card.

### Why the launcher did not come back (2026-12-28, PC only; corrected the same evening)

The app never started: the bootloader had not mapped its last page of code (the section above).
What is measured, what is read from code, and what stays open.

- **The way out is the same code in both builds.** `leave()` in `main/main.c` and in
  `components/port/port.c` differ between debug and release in log calls only, and neither changed
  since `v0.16.4`. From `bsp_device_restart_to_launcher()` down to the CPU's reset, eleven functions
  are the same instruction for instruction in the two programs when the addresses are left out
  (`samecode.py` on both disassemblies: `esp_restart`, `esp_restart_noos`, its inner part,
  `esp_system_reset_modules_on_exit`, `vTaskSuspendAll`, the time handler that runs at shutdown, and
  five more). One function deeper down can write a log line in the debug build only. At a start
  question the power button's event ends the question and calls `leave()`. Debug builds of this
  branch left the badge through `leave()` in `port.c` three times this night (`81a5635` twice,
  `73c9e8e` once), each time from the running Amiga's menu.
- **Where the app stood.** Before `app_main()`, in `esp_flash_app_init()`, from its first second:
  the bootloader maps the pages before the app's first instruction runs. It never came to the
  card's scan or to a question. No debugger was on the chip until the first recover, 19 s after
  the start.
- **What the ROM reset found**, after the two recover calls. `cpu1: pc 0x4fc00b84, sp 0`: in the
  ROM, with no stack yet (in the 2023 ROM the address is the start code that runs right after a
  reset). OpenOCD takes core 1 out of reset to examine it (`target/esp32p4.cfg`, `examine-start`),
  so core 1 was in reset.
  `cpu0: pc 0x4fc05350, ra 0x4fc00e0c`: both in the boot ROM's code. `sp 0x4ff3c800`: in the area of
  the ROM's own stack (0x4ff3afc0 to 0x4ff3cfc0), which an app's start code still stands on until
  the scheduler runs; that fits an app that hung before `app_main()`. The start selection was 0.
  `mcause 0x30000005`: the last trap was exception 5, a load access fault, taken with interrupts
  off (bit 27, the interrupt enable from before the trap, is 0). `mepc 0x4ff09d38`: in the release
  program that is `esp_cpu_compare_and_set()`, one instruction behind its atomic load. Every
  spinlock goes through that function, and `esp_restart()` takes the kernel's on its way
  (`vTaskSuspendAll()`). The two registers keep the last trap only, and nothing read them before
  the first recover: the record does not say in which of the two calls it came.
- **The ROM's names are not certain.** The chip says "ESP-ROM:esp32p4-eco2-20240710". Espressif's
  ROM symbol files (`esp-rom-elfs`, also the release of 2026-05-28) have the P4's ROM of 2023-08-11
  and of 2025 (eco5), not this one. In the 2023 ROM the code at 0x4fc00e00 to 0x4fc00f5a is the
  handler for a fatal exception: it prints the registers and 1 KB of stack and ends in an endless
  loop. It never resets.
- **OpenOCD switches every watchdog off at every halt** (`esp32p4_wdt_disable` in the P4's target
  file, called from the `halted` event: both timer groups, the RTC watchdog and the super
  watchdog). The app's restart code arms the RTC watchdog again for one second over the boot; a
  halt after that leaves the chip with none. This is read from the files. It had no part in the
  hang: the page was missing before any debugger came.
- **What the two recover calls did.** Each set cpu0 to the app's
  `bsp_device_restart_to_launcher()`. That function's code at 0x40125802 lies in a mapped page, so
  the tool's check of 16 bytes passed. But the app had not finished its start: no scheduler ran,
  and cpu0 stood on the start code's stack. The function did not bring the launcher back, either
  time. The same call has sent other release builds to the launcher (the skill's notes: Frotz,
  OpenTTD); those apps were running.
- **Not known: why the restart function fails from there.** The record has a load access fault at
  a spinlock's atomic load and, at the end, cpu0 in the boot ROM's code. It has no more: the tool
  reads no register before it sets `pc`, keeps no record of OpenOCD's lines, and keeps the console
  of its last try only.
- **So: neither the app's way out nor the recovery over JTAG is at fault.** The file could not
  start. A restart over JTAG is still no test of an app's own way out, and here it could not even
  be a recovery.
- **A build that leaves with nobody there** (Amiga branch `menu`, `45e7ece`):
  `make build DEVICE=tanmatsu RELEASE=1 TEST=1 LEAVE=20` is the release configuration with one
  addition: after 20 s a task puts the power button's event into the input queue, and the question
  that waits takes it as it takes the button. The launcher that answers `BADGELINK` half a minute
  after the start is the result. Built: 2,174,624 bytes (34 pages), sha256
  `a98a576be6df5a2723e41bb769a7db8c4325361d407aa1629c4c2c2de0d5dadb`, version `v0.16.4-5-g45e7ece`,
  the same sdkconfig as the release test build line for line; copies of it and of its ELF are in
  the slot's folder. It ran at 11:38 (the next section). Its code segment is 0x15008c bytes long,
  144 bytes more, and ends at 0x401500ac, in a page that the bootloader maps: its size, not its
  timer, is why it started where the build without the timer hung.

### The release configuration leaves by its own way (2026-12-28, 11:37 to 11:40, volume 0)

The build of `45e7ece` with `LEAVE=20` (2,174,624 bytes, 34 pages, crc32 on AppFS `0x4e9798f3`), as
`test.amiga`, with `volume=0` in its settings and nobody at the badge. Record:
`docs/badge-runs/2026-12-28-amiga-73c9e8e.txt`, its second part.

- **Two runs, both clean.** Start at 11:38:10: the console showed "ESP-ROM:esp32p4-eco2-20240710",
  "rst:0xc (SW_CPU_RESET),boot:0x1c (SPI_FAST_FLASH_BOOT)" 21 s into the read, and the launcher gave
  BadgeLink mode at the first `BADGELINK`. Start at 11:38:49: the same lines after 20 s, BadgeLink
  mode at the first `BADGELINK` again.
- **What that shows.** The release configuration (the same sdkconfig line for line, no log, no
  console, silent restart after a panic) leaves through `leave()` in `main/main.c` and
  `bsp_device_restart_to_launcher()` from its first question, and the launcher comes back.
- **Why this build ran and the build of `73c9e8e` did not.** Its code segment is 144 bytes longer
  (0x15008c against 0x14fffc) and ends 172 bytes into its last page, so the bootloader maps all of
  it. The other ends 28 bytes into that page and loses it. The run says nothing about that file.
- **What it does not show.** The event came from a task, not from the button under a finger. And
  Leave from the menu of a running Amiga (`leave()` in `port.c`, which first stops the sound and
  the USB host) ran in debug builds only in these slots, three times in the night. The owner has
  since tried the build of `265a5f5` by hand ("yes works perfectly").
- Left as found: the owner's start settings back (A500, Desert Dream, volume 100; read back and
  compared), nothing new in `/sd/amiga-test` (a release build writes no log), `test.amiga` out of
  AppFS, 56 pages free, the other four apps untouched. Released at 11:39:38.

## 0.2.0, prepared (2026-12-28; nothing published: no push, no tag, no store request)

The coordinator's order after the owner tried both new menus by hand: prepare the next version of
each app from its branch `menu`. Mega Drive (the test build of `579419e`): "Oewww yes that looks
great !!! works great too !!".

- **Prepared here**: version 0.2.0 and revision 3 in `metadata/metadata.json`, `APP_REVISION` 3 in
  the `Makefile`, the entry of 0.2.0 in `CHANGELOG.md` with what was tested, two additions to the
  README. The store's folder `~/Projects/store-releases/picodrive` has the entry for the app
  repository, `release-notes-0.2.0.md`, `pull-request-0.2.0.md` and `build-info-0.2.0.txt` with the
  size and the checksum of the local release build.
- **The branch**: `menu` holds all of `main` (`8e1af2e`, the release of 0.1.1) and is not behind
  it, so nothing was merged. `main` can take it as it is. No commit and no file of it holds a path
  of the owner's home or the name of the BIOS folder (the tree and every commit's text searched).
- **The port kit**: the submodule is at `eadac4b`, the kit's branch `menu` with the kit's master
  (`01adb95`, `tpk_raster`) merged in. The kit's checks pass on it: the menu's test (749 pictures),
  the rasteriser's host test and `reuse lint`. This app does not use `tpk_raster`. **That commit is
  on no remote.** GitHub cannot build this app before the kit's commit is there, on any branch: the
  kit first, then this repository. `tpk_menu` goes to the kit's master only with the owner's word.
- **The page check**: `make build` runs `tools/check-page-tail.py` on each binary (the Amiga's
  release build hung at the bootloader: see "Why the launcher did not come back"). No build of this
  app has ended in the bad 0x20 bytes. Run it on the binary that GitHub builds too: its size is not
  the local one's.
- **The files of 0.1.1 on the PC** (`tools/host/test_compat.sh v0.1.1`, new): the settings and
  save-file code and the core's glue of the tag are built from git beside this tree's. The old
  program writes as the app does; this tree's program reads as the app does.
  - States: eight ROMs (our three test ROMs, Miniplanets, Overdrive, Overdrive 2, the 240p Test
    Suite, the SMS Test Suite). Each state of 0.1.1 (141,191 bytes on the Mega Drive, 141,204 for
    Overdrive 2, 74,696 on the Master System and the Game Gear) loads, and 120 frames later the
    picture is the one that 0.1.1 has after its own save. For Miniplanets, Overdrive, Overdrive 2
    and the SMS Test Suite that picture is not the one of a fresh start; the other four stand
    still, so for them the test shows only that the state is taken.
  - Battery RAM: our two counting ROMs (Mega Drive, Master System). 0.1.1 starts twice, this
    version once: the count in the file goes 1, 2, 3.
  - `settings.txt`: 180 files, every value that 0.1.1 can write. Each is read as written, the
    game's name is empty, and a game without a file of its own takes the region, the pad and the
    players from it. 0.1.1 reads a file of this version too (it passes over `game=`).
- **Not tested, and why**:
  - `main/main.c` makes the names of the files (`<name>.srm`, `<name>.state` in
    `saves/megadrive`, `sms` or `gg`). It builds only for the badge. Read: the lines are the same
    as 0.1.1's but for where the folder's name is kept.
  - No file from a card. Every run on the badge was a test build with the folder
    `/sd/picodrive-test`; nothing of `/sd/picodrive` was read or written (the order of the night).
    The first start of 0.2.0 under its own name is the first time this code reads what 0.1.1 left
    on a card.
  - A gamepad and a mouse in the menu on the badge by script. Whether the owner's try by hand was
    with the keys alone and with a pad alone is not written down here.
- **The colour**: the common blue of all emulators, with no mark (the owner's choice of
  2026-12-28). The owner tried the build in gold with the mark of three buttons; the blue build
  differs from it in the colour and the mark alone: `accent` and `mark` are no longer set in the
  menu's configuration, and no other line of the app changed. The PC's menu test passes in blue
  (398 pictures), and I looked at the main menu's picture:
  `~/Projects/emulator-menu-design/release-prep-2026-12-28/both-menus-blue.png`.

### The Amiga's 0.17.0, prepared the same evening (worktree `~/Projects/tanmatsu-amiga-menu`, branch `menu`)

Amiga: "yes works perfectly" (the owner, by hand, the test build of `265a5f5`).

- **Prepared**: 0.17.0 in `CHANGELOG.md` (the test build's section, with the false sentence about
  the release build put right) and in `metadata/metadata.json`; `docs/status.md` and
  `docs/development.md`; a new folder `~/Projects/store-releases/amiga` with the entry, the release
  notes, the pull request's text and the build's record. The branch is not behind `main`
  (`9e7e7fe`, 0.16.4); its port kit is at `eadac4b` too.
- **The revision**: the store has 26, the repository's metadata said 8 (it was never counted up
  there). Both say 27 now, and the repository has the store's licence list, with OFL-1.1 for the
  menu's font. `metadata/LICENSE` had not followed `LICENSE` on the branch; it is the same file
  again.
- **The files of 0.16.4 on the PC** (`hosttest/compattest.sh v0.16.4`, new): 240 `amiga500.cfg`
  files written by the settings code of the tag are read by this tree's, value for value, and the
  other way round; so are two files from the badge's test folder. Save states: no file was read.
  The state file's head is read by `port.c`, which builds only for the badge. The script compares
  the text instead: the header, `state_path()` and `load_state()` are the tag's, `save_state()`
  differs in one `mkdir`, and the emulator's files and the CD32's and the CDTV's memory code are
  the tag's.
- **Not tested**: a state of 0.16.4 in 0.17.0 on a badge; 0.17.0 under its own name on a badge
  (as for PicoDrive: every run was a test build with `/sd/amiga-test`); on the badge by script a
  gamepad, a mouse, the A1200, the CD32, the CDTV, a hard disk and Other game.
- **The release build's code ends 156 bytes into its last page**, 124 bytes clear of the 32 that
  the bootloader loses. GitHub's build runs the same check in `make build` and stops if its size
  falls there.
- **The colour**: the common blue here too, with no mark. The owner tried the build in orange
  with the disk; `AMENU_TOUCH` and `amenu_mark.h` are gone, and nothing else changed for it. The
  PC's menu test passes in blue (1116 pictures).

### The owner's choices, and a check of the old saves on the badge, prepared (2026-12-28, evening, PC only)

The owner chose: "same color is probably best" (the common blue for every machine), and "yes sure"
(`tpk_menu` goes into the port kit).

- **The colour is out of both apps**, switch and mark: this repository `0ce890e`, the Amiga's
  `e2c6af7`. Each touches the menu's configuration (two fields less), the header with the switch,
  the mark's file (gone) and the PC test's configuration, and no other code. The Amiga's release
  build has the same length of code as the orange one (0x15007c bytes) and 288 bytes less of
  constants.
- **The kit's README** says that the emulators use the common blue and that the option stays:
  `2da6eef` on the kit's branch `menu`, on top of `eadac4b`, not pushed by me. Both apps still
  point at `eadac4b`, which the coordinator pushes to the kit's master: the newer commit changes a
  README and nothing that an app builds.
- **All PC tests again, in blue**: here the input test, the menu's test (398 pictures), the files
  of 0.1.1 (`test_compat.sh v0.1.1` with five more free ROMs: eight states, battery RAM, 180
  settings files) and `reuse lint`; for the Amiga the menu's test (1116 pictures),
  `compattest.sh v0.16.4` (240 settings files; the save state lines are the tag's) and
  `reuse --include-submodules lint`. All pass. The two main menus side by side, looked at:
  `~/Projects/emulator-menu-design/release-prep-2026-12-28/both-menus-blue.png`.
- **A check of the old saves on the badge, prepared for the coordinator** (nothing of it has run
  on a badge): `~/Projects/emulator-menu-design/release-prep-2026-12-28/badge-check/README.txt`
  has the steps, the files and the lines that the records must have.
  - Mega Drive: no new code. The release test build (`test.picodrive`, folder
    `/sd/picodrive-test`) plays a job from `autorun.txt`: it notes the battery RAM that it read
    (bytes, the first two, a sum: `tools/sram-sum.py` in that folder gives the same sum for a
    file on the PC), a script presses F3, and the record has "slot 1: read into the game". The
    files are copies of `<name>.srm` and `<name>.state` from `/sd/picodrive/saves/megadrive`. If
    the card has none: our own counting ROM with a battery RAM file and a state that the code of
    0.1.1 wrote on the PC (`badge-check/picodrive/fallback`; this tree's code reads both on the
    PC, the count goes from 2 to 3).
  - Amiga: a new switch, `make build DEVICE=tanmatsu RELEASE=1 TEST=1 STATE=1` (the Amiga's
    `d20128a`, `7769c03` and `17fbe9b`; `docs/development.md` there). A release build has no script and no
    log, and under its real name it reads `/sd/amiga`. This build takes the machine, the
    Kickstart and the disks from the header of the one state in `/sd/amiga-test/state-test`,
    starts with no sound, loads slot 1 as the menu's Load row does, lets the Amiga run for 250
    frames, writes `/sd/amiga-test/state-test.txt` and the Amiga's picture, and leaves; a
    watchdog leaves after 90 s. So one file is copied, and nothing else is set up.
  - **A state brings its drives' write protection with it** (`floppy.c`: `protect`, `dirty`
    and `any_dirty` are in the state). A state saved with "Disk writes" on would make the disk
    writable in a test that started with them off, and the Amiga's writes go to the image two
    seconds later. So in this build the wrapped `fopen()`, `remove()` and `rename()` refuse every
    path outside `/sd/amiga-test` (`rofiles.c`), and it writes no settings.
  - If the card has no state of 0.16.4: a writer. The branch `state-writer-0.16.4` of the Amiga's
    repository (`ab24904` and `c73df9f`, worktree `~/Projects/tanmatsu-amiga-writer`, local) is
    the tag `v0.16.4` with four files changed (26 lines added, 13 taken out): what it writes goes
    to `/sd/amiga-test`, its states to `/sd/amiga-test/state-test`, its choices to `writer.cfg`
    there (the test folder's `amiga500.cfg` holds what the owner chose in the test build), its
    script is `/sd/amiga-test/autorun`, and it has the same refusal for every other path. Its
    debug build saves slot 1 by script and leaves. It is the source of 0.16.4, not the store's
    binary: the README says so.
- **Not tested**: none of the three builds for the check has run on a badge. The state test's
  code builds without a warning, and its path through the app is the menu's own request
  (`REQ_LOAD`). The part that reads the state's header and makes the choices ran on the PC, cut
  out of `port.c` by a script into a harness (`badge-check/tools/statetest-pc`): no file, an A500
  state, two states, a state of version 1, a wrong first word, a short file, a CD machine with a
  name in capitals, a machine number out of range, no folder. Each gives the line and the choices
  that it should. The step that loads and leaves builds only for the badge.

## Lessons for the skill

- A demo is a better emulator test than a game, and needs a better reference than a game does: two
  accurate emulators disagreed, and the maker's own screenshot in the archive settled which was right.
  For the Mega Drive take BlastEm (it builds as a libretro core in three minutes and runs in a headless
  libretro frontend); Genesis Plus GX showed noise in two demos that PicoDrive draws right. Compare by
  frame number: a sheet with our picture beside the reference's every 600 frames finds a part that is
  black, early or missing in minutes. Source: NOTES.md, "Demos and homebrew". Badge: no. Belongs:
  choosing.md, emulators (how to check a core).
- A fault found with a demo is the port's only if the unmodified core does not have it: run the same ROM
  in the core's own libretro build before reading the glue. Here a film that ends 1.7 s early was
  upstream's CPU timing in both of its 68000 cores. Source: NOTES.md, "Demos and homebrew". Badge: no.
  Belongs: SKILL.md, debugging a wrong picture.
- An 8-bit console ROM does not say 50 or 60 Hz. Demos made for 50 Hz lose step with their music at 60.
  Read the machine from the file name ("(PAL)", "(Europe)", "50Hz") when the player has not chosen one,
  and name the staged files so. Source: `main/settings.c`, `settings_region_for_file()`. Badge: not yet.
  Belongs: tanmatsu skill or port-game, emulator front ends.
- Free test software for the Sega 8-bit machines: SMS Power!'s homebrew pages
  (`smspower.org/Homebrew/Index?q=$:Platform=SMS`, `GG`, `SG`) list several hundred programs that their
  makers upload, with version, date and a direct archive link; pouet's `prodlist.php?platform[]=...` and
  `api.pouet.net/v1/prod/?id=` give the demos and the makers' links. Read each page: some entries are a
  demo of a game that is sold. Source: NOTES.md, "Demos and homebrew". Badge: no. Belongs: choosing.md,
  the game data notes.
- Host instructions to badge time is a line with an offset, not a ratio: ms = 2.75 + 3.30 x M (million
  main-thread host instructions a frame) over 215 two-second windows of Overdrive 2, correlation 0.98. One
  ratio from a 3 M frame (4.1 ms a million) put a 6.3 M stretch at 26 ms where the badge needed 22 to 24,
  and doubled the share of late frames (17% said, 8% measured). Calibrate on a light and a heavy scene.
  Count the main thread only when a second core does the FM chip. Source: NOTES.md, "Overdrive 2 on the badge". Badge: yes.
  Belongs: choosing.md, the scout steps.
- PicoDrive (irixxxx fork, `ea492ccd`) with its plain C cores is a go for the Mega Drive and the Master
  System, a go with cuts for the Sega CD and a no-go for the 32X. Measured on the PC: a game frame 3.3 M
  host instructions (video 1.26, YM2612 0.84 at 44100 Hz, 68000 0.46, Z80 0.21), a frame that is not drawn
  2.0 M, Master System 1.0 M, Sega CD BIOS logo 5.5 M, 32X menu 16 M with the SH2 interpreters; 906 KB of
  RV32 code for all four systems, 1.25 MB static. Source: SCOUT.md, "Instructions per frame" and "Code
  size". Badge: no. Belongs: choosing.md, "An emulator instead of a PC game", as a scouted candidate, and
  other-ports.md if a port follows.
- The skill has no measured rate from host instructions to P4 time for an emulator core, and its sources
  disagree by a factor of 3.6: 360 M/s (ceiling), 200 to 360 M/s (the Descent 3 and Dungeon Keeper II
  scouts, from the JIT spike), about 180 M/s (esp32ami: 2.21 to 2.97 M a frame on the PC, 25 to 83% of a
  core at 50 Hz), 100 M/s (the Amiga session's line for uae4all). A scout's verdict moves with that choice.
  One calibration pair would settle it: the SNES core of tanmatsu-snes costs 1.81 M instructions a frame
  drawn and 0.22 M not drawn on the 240p Test Suite for the SNES (free ROM, PC); run the same ROM in the
  SNES app and read its milliseconds. Source: SCOUT.md, "From host instructions to the P4";
  `scout/snes-calib/harness_snes.c`. Badge: no. Belongs: choosing.md, "An emulator instead of a PC game"
  ("Measure the core on the badge first"), and a table of measured rates next to "A JIT on the P4".
- Count host instructions per frame inside the harness with `perf_event_open`
  (`PERF_COUNT_HW_INSTRUCTIONS`, `exclude_kernel`), not with callgrind: it needs no `perf` tool, works at
  `perf_event_paranoid` 2, agrees with callgrind to three digits, and runs at full speed, so a whole
  30,000-frame demo gives its per-frame series in seconds. Pick the light and heavy windows from that series,
  then use callgrind only on those windows. Source: `scout/harness.c`, `perf_open()`; `scout/windows.py`.
  Badge: no. Belongs: choosing.md, the scout steps ("instructions a frame").
- For an emulator with a libretro build, scout through libretro with a frontend of 250 lines: `retro_run`
  per frame, core options through `GET_VARIABLE`, frame skip through the audio buffer status callback, and
  `retro_serialize` to write a save state before the heavy window, so callgrind starts there with no
  warm-up (2 s for a window of 250 frames). The same frontend ran Genesis Plus GX unchanged for the
  comparison. Source: `scout/harness.c` (`-D`, `-L`, `-k`); `scout/cg.sh`. Badge: no. Belongs: choosing.md,
  "An emulator instead of a PC game".
- Split a callgrind profile by the source file of each function's exclusive cost
  (`callgrind_annotate --threshold=100 --auto=no`, then a table of path patterns): the inclusive cost of
  the CPU core contains the video and sound work that its memory handlers start, so it overstates the CPU.
  It works on an `-O3` LTO build with `-g`; an inlined function counts for its caller's file. Source:
  `scout/cgsplit.py`. Badge: no. Belongs: choosing.md, the scout steps, or diagnostics.md.
- Before sound is moved to core 1 in an emulator, look in its tree for an old handheld with two CPUs.
  PicoDrive still has the GP2X hooks that ran the YM2612 on that machine's second CPU: `POPT_EXT_FM`,
  `YM2612Write_940(a, d, scanline)` behind `#ifdef __GP2X__` in `pico/memory.c:1493-1575`, with the timers
  kept on the CPU side so that status reads do not wait. Source: `pico/memory.c`, `platform/gp2x/940ctl.c`
  (`ea492ccd`); read, not run. Badge: no. Belongs: audio.md, or choosing.md next to "A coprocessor can go
  to the second core unchanged".
- A recompiler that lists RISC-V may mean RV64 only. PicoDrive's README says "RISC-V (RV64IM)" for the SH2
  recompiler; `cpu/drc/emit_riscv.c` has `__riscv_xlen` switches and compiles for RV32 with the badge's
  compiler (69 KB), but that says nothing about whether its code runs. On the PC the recompiler takes a
  32X menu from 16 M to 2.8 M instructions a frame, so the interpreter alone is a no-go. Source: SCOUT.md,
  "The C cores it falls back to" and "The other systems". Badge: no. Belongs: choosing.md, row "A JIT or a
  dynamic recompiler".
- The code-size scout needs no hand-made file list when the host build prints its compile lines: run each
  `cc -c -o obj src flags` line of the log again with `riscv32-esp-elf-gcc`, without `-fPIC`, `-flto` and
  `-g`, into another folder. For C the toolchain's own newlib headers are enough; the one missing header
  (`sys/mman.h`) was a ten-line stand-in. 122 of 123 files in 30 s on one core. Source:
  `scout/rv32-objects.sh`. Badge: no. Belongs: choosing.md, "Build natively first", the code-size
  paragraph (next to tanmatsu-rct's `rv32-objects.sh`).
- Check `size` of the "more accurate" emulator before it is preferred: Genesis Plus GX's libretro build has
  36.8 MB of `.bss` and 6.5 MB of `.data` on x86-64, PicoDrive 1.8 MB without its recompiler cache. It also
  needs half as many instructions again in a game (4.9 M against 3.3 M). Source: SCOUT.md, "Against Genesis
  Plus GX". Badge: no. Belongs: choosing.md, "Pick a core for the P4".
- Free test data for a console emulator scout, all fetched with curl: the 240p Test Suite (Mega Drive,
  Sega CD disc image, SNES and more) from the author's itch.io page (POST `/download_url`, read the upload
  ids from the page it names, POST `/file/<id>?source=game_download` with the page's `csrf_token`); demos
  from scene.org by way of `api.pouet.net/v1/prod/?id=`; homebrew ROMs that authors keep in their own
  repositories. Test suites are still screens: take a scene demo for the heavy case and say that no
  commercial game was measured. Source: SCOUT.md, "How it was measured". Badge: no. Belongs: choosing.md,
  the game data notes.
- Pass extra compiler flags to an upstream Makefile in the environment (`CFLAGS=-g make ...`), not on the
  make command line: `make CFLAGS=-g` replaced every `CFLAGS +=` of the Makefile, and the build failed on
  the first include path. Source: this scout, first build. Badge: no. Belongs: choosing.md, "Build
  natively first".
- A sound chip that is one global, which the emulator's own core reads between the chip's calls (latch,
  timers, status), goes to the other core without a change to upstream: compile the chip's file once more
  under other names (`#define ym2612 fm1_ym2612`, the same for its exported functions, then `#include` the
  `.c`), catch the calls with the linker's `--wrap`, write the register writes and render lengths of a frame
  on a list, and let a worker play the list on the second chip one frame later. Give the worker the
  engine's own mixer (held back on the emulator's task with `--wrap` too): PicoDrive's mixer filters and
  limits, and a plain add of the FM differed in 89 % of the samples. With the mixer on the worker the sound
  is the same sample for sample as without the worker, also through a save state, and the state files are
  the same. Before a save, copy the worker's chip into the emulator's own; after a load, the other way.
  Source: `components/picodrive/port/pd_fm.c`, `pd_fm1.c`, `pd_core.c`; host check `PD_FM1=1 PD_SND=b.raw
  build/host/pd_host ...` against the same without `PD_FM1` (2400 frames of three ROMs, 0 samples differ).
  Badge: see "Badge runs". Belongs: performance.md, "Use core 1", and choosing.md, "An emulator instead of
  a PC game".
- The parts of an emulated frame can be timed from outside the engine: `-Wl,--wrap=` on each part's entry
  function (the CPU cores' run functions, the line renderer, the sound chips), one macro that subtracts the
  time of wrapped calls made inside a wrapped call, and the cycle counter (`esp_cpu_get_cycle_count()`) as
  the clock: `esp_timer_get_time()` twice per call would cost more than some of the parts. `--wrap` only
  catches calls between object files: a call inside the file that defines the function stays direct.
  Source: `components/picodrive/port/pd_core.c` (`TIMED`), `wraps.txt`. Badge: see "Badge runs". Belongs:
  performance.md, "Measure before you change".
- A whole multiple of the picture with the port kit as it is: offer the panel the picture with black lines
  around it, as many as make 480 a whole multiple (240 lines twice, 160 lines three times). The kit then
  finds the factor 2.0 or 3.0 itself. A pointer into the middle of a picture is fine for the PPA when the
  lines are 320 RGB565 pixels: 640 bytes a line is ten cache lines, so every line start is 64-aligned; the
  busy check must be asked with that same pointer. Source: `main/main.c`, `show_game_pic()`. Badge: see
  "Badge runs". Belongs: display.md, "Scaling".
- An upstream switch that the main build does not use can be broken: PicoDrive's `NO_32X` no longer
  compiles (`pico/state.c`, `draw.c`, `memory.c`, `pico.c`, `carthw.c` use 32X names outside the guard).
  The scout's code-size estimate "without the 32X" assumed it worked. Try the switch in the scout's trial
  build. Source: the first host build of `tools/host/build.sh`. Badge: no. Belongs: choosing.md, the scout
  steps.
- A host build can pass on a header the badge build does not have: PicoDrive's `unzip.c` includes
  `<zlib.h>`, which the PC found in `/usr/include` and the badge build did not (the core carries its own in
  `zlib/`). The host test and the component should take their include paths from one place. Source: the
  first ESP-IDF build; `tools/host/build.sh`, `components/picodrive/CMakeLists.txt`. Badge: no. Belongs:
  scaffold.md, "Test on the host first".
- Render the text screens on the PC before the first badge slot: the list's footer was 54 characters in a
  50-column picture, found by compiling `main/menu.c` with ten lines of test code and looking at the PNG.
  A badge slot is too scarce for that. Source: private history `a845fdb`. Badge: no. Belongs: scaffold.md.
- When no free homebrew exists for a system (Game Gear), write the test ROM: 150 lines of Python with
  hand-assembled Z80 give colour bars with a known content and a tone, and the same script makes the
  Master System one. Its picture can be checked by value (16 colours, the colour at a given tile).
  Source: `tools/testrom/make_testrom.py`. Badge: see "Badge runs". Belongs: choosing.md, "An emulator
  instead of a PC game" (test ROMs).
- Measured rate from host instructions to P4 time for an emulator core in plain C: 4.0 ms a million host
  (x86-64) instructions. Mega Drive game frame 3.04 M and 12.2 ms on one core (68000 with a 256 KB jump
  table in PSRAM, line renderer and machine RAM internal); Master System menu 1.04 M and 4.0 ms. That is
  250 M host instructions a second, between the skill's sources (100 to 360). The scout's central guess
  of 5.6 ms was 40 % too slow, its pessimistic 10 ms a factor 2.5. Source: SCOUT.md, "Instructions per
  frame"; `docs/badge-runs/`. Badge: yes. Belongs: choosing.md, "An emulator instead of a PC game", as
  the first row of a table of measured rates.
- Check the app's size in AppFS pages against the free pages before the badge slot, not in it: the first
  slot was lost to "19 pages needed, 14 free". A release build is 160 KB smaller than a debug build
  here, and a test that writes its numbers to a record on the card (`tpk_heartbeat_record`,
  `tpk_heartbeat_note`) needs no log, so the release build is the one to test with when room is short.
  A build with a part left out (`make MD=0`, a stub of seven functions in place of the 68000 core) gave
  the first measurements while the room question was open. Source: NOTES.md, "Badge runs"; `port/
  pd_no68k.c`. Badge: yes. Belongs: SKILL.md, the badge-sharing rules, and scaffold.md.
- Several test jobs in one trigger file (ROM, seconds, options, pad script; one dump and one record line
  each) made a 6-minute slot yield five measurements: with and without the part timers, the sound chip
  on either core, both renderers, a state save and load. Source: `main/main.c`, `read_autorun()`;
  `docs/badge-runs/`. Badge: yes. Belongs: diagnostics.md, the trigger-file section.
- The sound ring runs dry while a ROM loads and during a state save (380 ms on the emulator's task):
  45 to 120 underruns a load, 23 a save, none in play. Silence should be written to the ring during a
  load, and a state should be saved by a task of its own from a copy. Not done here. Source: the
  underrun counts in `docs/badge-runs/2026-12-26-megadrive-record.txt`. Badge: yes. Belongs: audio.md.
- A test job that writes its record to the SD card must not write while the thing it measures is on the
  card: the write waits for the card's lock, and the game with it. Measured: a state save handed to another
  task (500 ms on the card) cost the game 0.5 s and 31 underruns only because the job noted "started" in
  the record in the same frame. Note it when the other task is done. Source: NOTES.md, "Badge runs",
  12:38; `main/main.c`, the job's state step. Badge: yes. Belongs: port-game, diagnostics.md (test record,
  `tpk_heartbeat_note`), and the kit's README beside `tpk_heartbeat_note`.
- `tpk_heartbeat_note` cuts a line at about 256 characters: the end of a long result line (the underruns,
  the dump's name) was lost in the record. Keep a note short, or write two. Source: the 12:38 records in
  `docs/badge-runs/`. Badge: yes. Belongs: the kit's `tpk_heartbeat.h` (say the limit) and
  diagnostics.md.
- Save files by the ROM's name need the system in the path when one app runs several systems: two test
  ROMs with the same name on two systems shared one battery file, and a test showed it only because each
  ROM counts its starts in a different byte. Source: NOTES.md, "Badge runs", 12:38; `main/main.c`,
  `run_game()`. Badge: yes. Belongs: port-game, the emulator section of choosing.md or scaffold.md (saves).
- A file written as "name.tmp, remove the old, rename" is not safe at the first save: without an old file
  a write that loses power leaves a part of a `.tmp`, and a reader that takes a `.tmp` when the file is
  missing loads it. Write `name.new`, rename it to `.tmp` when it is closed, then to the name: a `.tmp` is
  then always complete. A reviewer found it, a host test now covers it. Source: `main/safefile.c`,
  `tools/host/test_input.c`. Badge: no. Belongs: tanmatsu skill, the SD card (FAT does not rename over a
  file), and scaffold.md (saves).
- Input as a file with no hardware in it, fed with the BSP's own `bsp_input_event_t` and the kit's
  `gamepad_report_t`, compiles on the PC with three small stand-in headers (`esp_err.h`,
  `freertos/FreeRTOS.h`, `freertos/queue.h`) and the real `bsp/input.h` and `badge_hid_drivers.h` from
  `managed_components`: keys, pad, chords and key repeat are then tested before anyone presses a key.
  Source: `main/input.c`, `tools/host/test_input.sh`, `tools/host/stubs/`. Badge: no. Belongs: port-game,
  scaffold.md (input) and diagnostics.md (host tests).
- A save state through memory keeps the card out of the frame: PicoDrive's state code takes read, write,
  seek and end-of-file functions, so the state is copied to PSRAM in the game's frame (31 ms for 141 KB,
  measured) and another task writes the file (500 ms). The memory file must allow a seek past the end, as
  `fseek` does. Source: `components/picodrive/port/pd_core.c`, `pd_core_state_to_memory()`; NOTES.md,
  "Badge runs". Badge: yes. Belongs: other-ports.md (PicoDrive) and the emulator section of choosing.md.
- The kit's HID host keeps one gamepad's state: two USB pads through a hub cannot be two players. Two
  players here are the pad and the keys. Source: `port-kit/components/tpk_badge_hid/include/
  badge_hid_host.h` (`badge_hid_state_t`). Badge: no. Belongs: the kit's README (`tpk_badge_hid`) and the
  tanmatsu skill, USB.
- `tpk_display_set_pixel_aspect()` is read at each `tpk_display_present_async_sized()`, so a port can set
  it for every picture (1.0 for its menu, 7/8 for a 256 pixel console picture). Read in the kit's source,
  `fit()`; the result on the panel was not seen. Source: `port-kit/components/tpk_display/src/
  tpk_display.c`; `main/main.c`, `show_game_pic()`. Badge: no. Belongs: the kit's `tpk_display.h` (it says
  "takes effect at the next tpk_display_init() or tpk_display_set_picture_size()").
- reuse ignores files named `LICENSE`, so a licence that only `LICENSE` and `metadata/LICENSE` carry must
  not also be a file in `LICENSES/`: the lint fails on "unused licenses". Keep such a text (a core's own
  licence, which no file of the repository outside the submodule is under) in `LICENSE` alone, as
  tanmatsu-snes does with the Snes9x licence. Source: `REUSE.toml`; `reuse lint`; the private history. Badge: no. Belongs: tanmatsu skill, releasing (metadata and REUSE).
- Ten commercial Mega Drive games (the owner's own) on PicoDrive's C cores, release build, YM2612 on
  core 1, 32 kHz: all at full speed with every frame drawn, 8.1 to 12.7 ms a drawn frame against 16.6;
  the heaviest, Vectorman in play, 14.5 ms. The free test ROMs (9.0 to 10.8 ms) were a fair forecast, a
  little low. Source: NOTES.md, "Badge runs", 14:45; `docs/badge-runs/2026-12-26-games-run*-record.txt`.
  Badge: yes. Belongs: other-ports.md (PicoDrive's line) and choosing.md, "An emulator instead of a PC
  game".
- `badge_status` can call another worker's claim "(yours)" when several workers are agents of one
  session; `~/.local/state/tanmatsu-badge/claim.json` names the holder. Source: the coordinator's order
  of 14:40 and three `badge_status` answers of this session. Badge: yes. Belongs: port-game, the shared
  badge (protocol for sub-agents).
- A scripted run with the sound on at a set volume lets the owner judge picture and sound in passing,
  without playing: two messages from the owner during a two-minute run settled what the microphone and a
  black camera picture could not. Source: NOTES.md, "A person's check". Badge: yes. Belongs: port-game,
  playtest (what a scripted run can and cannot prove).
- A font of pax-gfx can go into a component that has no pax-gfx: draw every character once on the PC
  with pax-gfx itself and keep the pixels as a table of 4 bits each. At the font's own size the result is
  pax-gfx's to the pixel (0 of 307,200 differ in a page of rows); at a scaled size it differs at letter
  edges only, because pax-gfx places scaled letters on parts of a pixel. Keep the advances in eighths of a
  pixel: rounded per letter, a title came out 5 pixels short over 13 letters. On the PC pax-gfx reads
  UTF-8 through a signed `char` and loses every character above 127: build it with `-funsigned-char`.
  Source: tanmatsu-port-kit, branch `menu`, `components/tpk_menu/tools/make_font.c`. Badge: no. Belongs:
  tanmatsu skill, pax-gfx (fonts).
- A menu is tested on the PC through the badge's own structures by a script of what the player does and
  a clock that moves only when the menu waits. Two rules make it strict: the menu waiting with the script
  at its end fails, and steps left over when the menu returns fail. Then put faults in on purpose: one
  of ten was not found, because the test's data was symmetric (slots 1 and 3 used, 2 and 4 empty, so Left
  and Right gave the same record). Source: tanmatsu-port-kit `components/tpk_menu/test/script.h`;
  `tools/host/test_menu.c`; NOTES.md, "The common menu". Badge: no. Belongs: port-game, tests on the PC.
- To draw only what changed with two or three pictures that take turns, remember each picture by what is
  in it (a sum per row, per bar), not "the last page": each picture is two steps behind. A build switch
  that compares every picture drawn in parts with the whole page drawn anew makes the test prove it.
  A step in a list is then 47,045 pixels against 409,079. Source: tanmatsu-port-kit
  `components/tpk_menu/src/tpk_menu.c`, `show()`. Badge: no. Belongs: tanmatsu skill, display (menus).
- "The game's speed did not change" can be half shown without the badge: the emulator's objects are the
  same in both builds. Compare `objdump -s -r` of each object after `objcopy -g` (the debug sections hold
  the build folder's name). `objcopy -O binary` of an object that is not linked is no comparison: its
  sections all sit at address 0 and overlay each other (204 KB compared of 619 KB). The same code is not
  the same timing: the figure still comes from the badge. Source: NOTES.md, "The common menu". Badge: no.
  Belongs: port-game, measuring.
- An emulator's per-game settings cannot live in a folder named after the system when one of them must be
  known before the ROM is loaded (the region) and the system is known only after it. Name the file after
  the ROM's file name with its ending. Source: `main/main.c`, `run_game()`. Badge: no. Belongs:
  choosing.md, emulators.
- With the power button as the menu key, write the battery RAM and the state to go on from at the press,
  beside the menu, and not when the game is left: a long press cuts the power after the menu has opened.
  First read whether the core's state holds the battery RAM (PicoDrive's does not); if it does, going on
  from an old state puts an old save back. Source: `main/main.c`, `run_game()`; the design's "For who
  builds it". Badge: no, not tried. Belongs: port-game, saves.
- The look of a GPL app can go into an MIT component as numbers (colours, heights, margins), written
  anew; its font and icons need their own check. Here: Saira is OFL-1.1 with no reserved name, pax-gfx's
  copy says nothing of it, and the launcher's key icons are MIT. The OFL notice then goes into every
  app's licence file. Source: tanmatsu-port-kit README, "Where each file comes from"; `LICENSE`. Badge:
  no. Belongs: tanmatsu skill, licences.
- A line over the game's picture must fit the narrowest machine: the Game Gear's picture is 160 pixels,
  20 letters of the 8 x 8 font, and "Going on where you left" was cut at "you". No test on the PC found
  it (they compare the menu's pages); the panel's picture on the badge did. Check each line's length
  against the narrowest picture at build time, or look at one picture of each machine. Source: NOTES.md,
  "The menu on the badge". Badge: yes. Belongs: choosing.md, emulators (front ends).
- A test that needs a long list on the card pays for it: 500 empty files with long names took 69 s to
  make on the badge (139 ms a file) and 24 s to take away (48 ms a file), three times the test itself.
  And the test should take them away itself, at the end of its last job: the badge's MCP tools copy
  files to the card and from it and cannot remove one, and `badgelink.sh fs delete` takes one file at
  a time, at about half a second each. Source: `main/main.c`, `make_many()`, `clear_many()`;
  NOTES.md, "The menu on the badge". Badge: yes. Belongs: port-game, tests on the badge.
- A menu's list rule that counts time and not frames gives the same on the badge as in the PC's test: a
  key held for 3000 ms went 61 rows on both (after 350 ms, every 90 ms, every 35 ms from 1.2 s). A
  whole 800 x 480 page of the menu takes 10 to 11 ms to draw on the P4, a step in a list 3 to 6 ms.
  Source: NOTES.md, "The menu on the badge"; tanmatsu-port-kit `components/tpk_menu`. Badge: yes.
  Belongs: tanmatsu skill, display (menus).
- A state of 75 to 141 KB takes 300 to 650 ms to write to the card with a new file, fsync and two
  renames: not always inside the half second that a held power button leaves. Write the new file under
  another name and rename it, so that a cut leaves the state of the time before, and let the read take
  the complete temporary file when the last rename did not happen. Source: `main/safefile.c`; NOTES.md,
  "The menu on the badge". Badge: yes. Belongs: port-game, saves.
- A menu that keeps one place for all its lists moves a long page when the player comes back from a
  list under it (a page of 14 rows that shows 11, then a list of 3): keep a place for each list, by its
  title and length. And a click on a row at the edge of a list must not let the list move on the next
  look, or the second click of a mouse lands on another row: the pointer chose, so no rows of context.
  Both were found by the second app's test, by mouse only, not by the kit's own. Source:
  tanmatsu-port-kit branch `menu`, commits `3604cde` and `25c2482`. Badge: no. Belongs: tanmatsu skill,
  display (menus).
- The USB library's tasks need their core as a build choice: it had core 1 fixed, and an emulator whose
  machine runs on core 1 at a high priority needs them on core 0. Source: tanmatsu-port-kit branch
  `menu`, commit `2aa78db` (`CONFIG_TPK_BADGE_HID_CORE`). Badge: not yet. Belongs: tanmatsu skill, USB.
- A click of the mouse with no pointer on the screen must choose nothing. The menu remembered where the
  pointer was the time before (at first: the middle of the panel), and a left click right after the
  menu opened chose the row there, which in one app was "Leave". Let such a click only show the
  pointer. No test by mouse found it: every test moved the mouse before it clicked. Source:
  tanmatsu-port-kit branch `menu`, commit `1f18a74`; a second reader's report. Badge: no. Belongs:
  tanmatsu skill, display (menus), and port-game, tests on the PC (a test by mouse also clicks first).
- When a menu opens, read the pad and the mouse before the first key can end the look: else a button
  that is held since the game counts as a press at the next look, and the mouse's way since the last
  menu as a move. Source: tanmatsu-port-kit branch `menu`, commit `1f18a74`. Badge: no. Belongs:
  tanmatsu skill, USB (gamepads in menus).
- A list that opens on the item in use needs a question before a choice that restarts: Enter twice is
  what a player does to leave a list, and here it threw the running game away. Source:
  tanmatsu-amiga branch `menu`, commit `81a5635` (`other_game()`). Badge: no. Belongs: port-game,
  menus.
- Play a badge script on the PC before the slot: the same line of key steps, fed through the BSP's
  input structures into the real menu code with a stand-in for the machine, prints what the menu asked
  and writes its pictures. Two scripts of 60 and 70 steps landed on every row as meant at the first
  try on the PC, with no slot spent on a wrong row. Source: tanmatsu-amiga branch `menu`,
  `hosttest/amenutest.c`, `replay()`. Badge: yes (2026-12-28: both scripts did on the badge what the
  replay said, row for row). Belongs: port-game, tests on the badge.
- An app that shows or writes file times must set the time zone itself: read `tz` from the NVS
  namespace `system`, `setenv("TZ", ...)` and `tzset()` before the first file is written. Without it
  the times are UTC: a save state's row said 02:08 for a save at 03:09, and the files on the card are
  an hour old when they are made. FAT keeps local time and `stat()` reads it back as local time
  (`tm_isdst = -1`), so the zone must be set where the file is written and where it is read. The
  clock itself comes right from the launcher. Source: badge run 2026-12-28 with the Amiga test build
  (`fs_stat` of its log); `main/main.c` of this repository; tanmatsu-amiga branch `menu`, `73c9e8e`
  (the repair); tanmatsu-launcher `main/menu/settings_clock_timezone.c` (the two
  NVS keys, `timezone` the name and `tz` the string). Badge: yes, both: the fault, and the repair an
  hour later (a state saved at 04:43:28 by `fs_stat` shows "28 Dec 04:43" on its row).
  Belongs: tanmatsu skill, time (RTC and zone); the Amiga port's list.
- A run at volume 0 leaves volume 0 in the app's settings on the card: put the settings back as the
  last step of the slot, and read them back. The owner starts the app in the morning and hears
  nothing otherwise. Source: both slots of 2026-12-28 (`settings.txt`, `amiga500.cfg`). Badge: yes.
  Belongs: port-game, tests on the badge (runs at night).
- Count what is to be deleted from a listing, not from memory: I asked for leave to delete 28
  pictures, and the folder held 22. Deleting by name from a fresh listing made the wrong number
  harmless. Source: the slot of 2026-12-28, `/sd/picodrive-test`. Badge: yes. Belongs: port-game,
  sharing the badge (the card).
- A task's stack mark that the app logs anyway answers "does the new menu need more stack" with no
  new build: read the figure before the first menu and after the deepest page. Here it did not move
  (3796 of 8192 left). Source: the Amiga test build's `stk_keys` in its figures line. Badge: yes.
  Belongs: port-game, tests on the badge.
- A test's picture, taken while the game plays, is written to the card by the game's own task, and the
  game stands still for 0.2 to 0.6 s: the sound ring runs dry and the test counts gaps that it made
  itself. Make the picture a pause as the menu is one (silence into the ring, the time out of the
  figures), or the figure "underruns in play" means nothing. This is the second instrument of this
  port that did so: on 26 December it was a line of the record. Source: this file, "After the slot";
  `main/main.c`, `run_game()`, commit `579419e`. Badge: yes, both: seven pictures made seven steps,
  and with the pause four pictures made none (run E). Belongs: port-game, tests on the badge, and
  diagnostics.md (pictures of a running game).
- Before a cause is named for a count, follow the count through the record line by line. I wrote
  "underruns at Save and Load from the menu and at a start that goes on" in two reports, from the
  totals of the jobs; the lines show that every step lies at a picture of the test and none at a save,
  a load or a start. And where two events lie between the same two lines (the save and the picture
  0.7 s later), say that the record cannot part them. Source: `docs/badge-runs/2026-12-28-menu-test.txt`
  (runs A to C) and `2026-12-28-menu-test-2.txt` (run D). Badge: yes. Belongs: port-game, reading a
  test's record.
- A state that is loaded into a running game stops the game's task for a moment (here 32 to 88 ms for
  141 KB: a copy of the game as it is, then the load), which is about what the sound ring holds
  (65 ms): one underrun or none. Make the load a short pause with silence if it must be clean; the game jumps to another place
  there in any case. Source: run E, `docs/badge-runs/2026-12-28-menu-test-3.txt` (the count's only
  step is at F3); `main/main.c`, `state_into_game()`. Badge: yes. Belongs: port-game, saves (state
  loads in play).
- After `badge_recover` with an ELF ends in "the launcher did not answer", do not send the same
  call again: go to `rom_reset` at once. The ELF way runs the app's own restart function, and that
  needs an app that has finished its start. Here the app hung before `app_main()` (the bootloader
  had not mapped its last page of code). The tool's check of 16 bytes passed all the same, because
  the restart function's own page was mapped, and the function did not bring the launcher back,
  twice. The tool can know: it has the ELF, so let it print the function in which each core's `pc`
  and `ra` lie before it sets `pc`. Source: this file, "Why the launcher did not come back";
  `~/Projects/emulator-menu-design/badge-2026-12-28-slot4/record.txt`. Badge: yes (two calls of 3.5
  minutes each without a launcher, then `rom_reset` in 23 s; cpu0's place, 0x40150004, was read by
  the coordinating session later that day, not in the slot). Belongs: tanmatsu skill,
  `unattended.md` ("A hang"); the MCP server's `badge_recover`.
- OpenOCD switches every watchdog of the P4 off at every halt: the two timer groups, the RTC
  watchdog and the super watchdog (`esp32p4_wdt_disable`, called from the `halted` event). So after
  a halt nothing ends a stop by itself, neither in the app nor in the boot after a restart, until
  code arms a watchdog again; `esp_restart()` arms the RTC watchdog for 1 s, and a halt after that
  takes it away again. Do not wait for a watchdog after a halt. This explains no hang by itself: I
  read it to explain the Amiga release build's, and that hang was there before any debugger came.
  Source: `openocd-esp32` v0.12.0-esp32-20260424, `share/openocd/scripts/target/esp32p4.cfg` and
  `esp_common.cfg`. Badge: no (read). Belongs: tanmatsu skill, `unattended.md` (recovery over
  JTAG) and `serial.md` (JTAG).
- What `badge_recover` prints is the only record of a hang, and the line that names this one was
  missing: where cpu0 stood before the tool moved it. The ELF way sets `pc` and reads nothing
  first; `rom_reset` printed the registers only after two such calls had run code there. Let both
  ways print for each core `pc`, `ra`, `sp`, `mepc`, `mcause` and `mtvec`, with the ELF's function
  names, before any change. `badge_recover` should also keep OpenOCD's own lines and the console
  of every try: it reports the last 3 s only, and the ROM's banner or a fault's register dump
  comes in the first second after the jump. Source: this file, "Why the launcher did not come
  back" (why the restart function failed stays open for want of these). Badge: yes. Belongs: the
  MCP server (`rom_reset()`, `t_recover()`, `to_badgelink()`).
- Do not write where a silent app stands from its code. I reported that the release build "asks
  its start questions and waits for a key". The console had said nothing and the camera's pictures
  were black; the app had never reached `app_main()`. On that I built a reading that blamed the
  debugger, and a run of another build that seemed to confirm it. When an app shows nothing and
  says nothing, first find out whether it started: each core's `pc` over JTAG, with nothing
  changed, and the page check on the file. Source: this file, "The Amiga's build of `73c9e8e` on
  the badge" and "Why the launcher did not come back" as corrected; Amiga branch `menu`, `265a5f5`.
  Badge: yes. Belongs: tanmatsu skill, `unattended.md` ("A hang"), before any recovery.
- There is no symbol file for the badge's boot ROM. The chip says "esp32p4-eco2-20240710";
  `esp-rom-elfs` (the tools' 20241011 and upstream's 20260528) has "esp32p4-20230811" as rev0 and an
  eco5 ROM of 2025. The jump table at 0x4fc00000 is the same (`esp32p4.rom.ld`); the code behind it
  is not known to be. Name an address inside the ROM from the 2023 file as "about there" and say so.
  Source: `strings -a` on the ELFs; `components/esp_rom/roms.json` of ESP-IDF 6.0.2. Badge: the ROM's
  name yes (17 start banners this session). Belongs: tanmatsu skill, JTAG and crash reading.
- A release build cannot leave without a key, and a restart over JTAG is no test of its own way
  out. Give the test build a switch that puts the power button's event into the input queue after
  some seconds (`LEAVE=20`): the code that waits takes it as it takes the button, the release
  configuration leaves by its own function, and the launcher that answers is the result. Build it
  before the night, not after the first hang. It proves the configuration, not another file: the
  switch changes the size, and here the size alone decided whether the app started (the build
  without the switch ended 28 bytes over a page edge and hung before `app_main()`; the build with
  it was 144 bytes longer and ran). Source: tanmatsu-amiga branch `menu`, `45e7ece`
  (`main/main.c`, `test_leave_task()`; Makefile `LEAVE`). Badge: yes (two runs of 20 s, the launcher
  back at the first `BADGELINK` both times). Belongs: port-game,
  tests on the badge (release builds with nobody there), beside the `RELEASE_TEST` variant.
- To show that two builds leave by the same code, compare the functions of the way out in both
  disassemblies with the addresses left out (operation and the names it refers to). Eleven functions
  from `bsp_device_restart_to_launcher` to the CPU's reset were the same in the debug and the
  release program; a call graph from `esp_restart` showed the one difference deeper down (a log
  line in the debug build). Ten minutes, and it turns "the release build may leave differently" into
  a fact. Source: `~/Projects/emulator-menu-design/badge-2026-12-28-slot4/samecode.py` and
  `callgraph.py`. Badge: no. Belongs: port-game, diagnostics (release against debug).
- Before an update, test the old version's files with the old version's code. `git archive <tag>`
  gives the save and settings sources of the release; build one small program twice, with those
  and with the tree's, let the old one write as the app does and the new one read as the app does.
  Here it reads states, battery RAM and 180 settings files of 0.1.1; the other way
  round it shows that the old version reads the new settings file. Say what it leaves out: here
  the file names, which `main.c` makes. Source: `tools/host/test_compat.sh`, `test_compat.c`;
  tanmatsu-amiga branch `menu`, `hosttest/compattest.sh` (settings only: the state file's head is
  read by code that builds only for the badge, so the script prints which of those lines changed
  since the tag). Badge: no. Belongs: port-game, `release.md` (an update: the old version's files).
- A test build with a folder of its own proves the menu, not the update. It never reads what the
  released version left on the card, so the first start under the real name is the first test of
  that. Plan one start of the real release build on a card with old saves before the store
  request, or say plainly that it was not done. Source: this file, "0.2.0, prepared". Badge: no
  (the gap was seen while writing the release notes). Belongs: port-game, `release.md` (updates)
  and the test build pattern (`TEST=1`).
- A save state can bring write permission with it. The Amiga core keeps each drive's write
  protection and its written tracks in the state, so a state saved with "Disk writes" on makes the
  disk writable again in an app that started with them off, and two seconds after the Amiga writes
  the port puts the tracks into the image on the card. A test that loads the owner's state on the
  owner's card must not trust its own start settings: in a test build refuse every write, delete
  and move outside the test folder at the one place where files are opened (here the linker's wrap
  of `fopen()`, `remove()` and `rename()`), and search the sources for every other way to write
  (`open(` with `O_WRONLY`: here one, the state's own save). Source: tanmatsu-amiga branch `menu`,
  `d20128a` (`components/port/rofiles.c`, `outside()`); `floppy.c`, `floppy_state()`. Badge: no.
  Belongs: port-game, tests on the badge (work on copies of the owner's files), beside the test
  build pattern (`TEST=1`).
- For "the new version loads the old version's save" on the badge, make the test build take its
  choices from the save itself. The Amiga's state has the Kickstart, the disks and the machine in
  its header, so the test needs one copied file and no settings file to match it. Give the test a
  folder that holds nothing but that file (a folder with older test files would make the choice a
  guess, and a tool to delete on the card may not be at hand), start the log file again at each
  run, end it with one fixed word ("leaving"), and add a watchdog that writes a line and leaves:
  then a log without the last word means a crash, and nothing waits for a key. Load through the
  request that the menu makes, not through a copy of its code. Source: tanmatsu-amiga branch
  `menu`, `d20128a`, `7769c03` and `17fbe9b` (`port.c`, `state_test_step()`, `port_state_test_choices()`;
  Makefile `STATE=1`; `docs/development.md`). Badge: no (built, the page check passes, not run).
  Belongs: port-game, `release.md` (an update: the old version's files) and tests on the badge.
- When the card may hold no save of the released version, have a writer ready: the release's tag
  in a worktree, patched so that all it writes goes to the test folder (here four files, 26 lines
  added), built as a debug build that saves by script and leaves. It writes with the released
  source, and that is not the store's binary: say which of the two a result rests on. Check its
  strings for every card path before it goes on a badge (`strings -a app.bin | grep /sd/`), and
  give it the same refusal for paths outside the test folder. Source: tanmatsu-amiga branch
  `state-writer-0.16.4`, `ab24904` and `c73df9f`. Badge: no. Belongs: port-game, `release.md` (an update).
- When the owner tried build A by hand and the release is build B, write down what differs and
  show how small it is. Here A had a colour and a mark for each machine and B has the common
  blue: `git diff --stat A B` names the files (the menu's configuration, the switch, the mark),
  the code segment has the same length in both, the constants are 288 bytes shorter, and the PC's
  picture test ran again on B. Put that sentence in the changelog, the release notes and the
  store request, and label every kept picture of A with its colour. Source: this file, "The
  owner's choices"; tanmatsu-amiga `e2c6af7`. Badge: no. Belongs: port-game, `release.md` (what
  was tested by hand and what was not).
