# PicoDrive for the Tanmatsu

Sega Mega Drive / Genesis, Master System and Game Gear on the Tanmatsu badge
(ESP32-P4), with [PicoDrive](https://github.com/irixxxx/picodrive) as the
emulator. Free of charge and not for commercial use: see "Licence" below.

On the badge, with the test ROMs (NOTES.md, "Badge runs"): 60 frames a second
with every frame drawn; a Mega Drive frame takes 9 to 11 ms of the 16.7 ms
there are, a Master System frame 4 ms.

Sega CD, 32X and Pico are not supported (SCOUT.md says why).

## Games

The emulator comes without games. Put your own ROM files on the SD card:

| Folder            | Files                             | Also read                    |
|-------------------|-----------------------------------|------------------------------|
| `/roms/megadrive` | `.md` `.bin` `.gen` `.smd` `.zip` | `/roms/genesis`, `/roms/md`  |
| `/roms/sms`       | `.sms` `.sg` `.zip`               | `/roms/mastersystem`         |
| `/roms/gg`        | `.gg` `.zip`                      | `/roms/gamegear`             |

A `.zip` holds one ROM. What the emulator writes is in `/picodrive`:
battery saves and save states in `saves/megadrive`, `saves/sms` and
`saves/gg`, the settings in `settings.txt`, the log in `log.txt`.

Battery saves go to the card two seconds after the game wrote them, and when
the game is stopped. A save is a new file that takes the old one's place
when it is complete: a badge that loses power in the middle keeps a whole
file.

## Keys

| Key              | Does                                             |
|------------------|--------------------------------------------------|
| Arrows           | D-pad                                            |
| A S D            | A B C (Master System: S and D are buttons 1, 2)  |
| Q W E            | X Y Z                                            |
| Space bars       | left: B, middle and right: C                     |
| Enter            | Start (Master System: Pause)                     |
| Tab              | Mode                                             |
| Esc              | the menu; in the list: to the launcher           |
| F2 / F3          | save / load the state                            |
| F4               | picture size                                     |
| Volume keys      | volume                                           |
| Power button     | to the launcher                                  |

A USB gamepad: the left, bottom and right buttons are A, B and C, the top
one is Y, the shoulders are X and Z, Start is Start and Select is Mode. Hold
Mode and press Start (or press the home button) for the menu. In the list and the
menu the pad's Start, B and C are Enter, and A goes back.

## The menu

Esc in a game. The game and its sound stand still.

- **Save state, Load state**: one state for each game.
- **Reset the game**.
- **Picture**: *whole pixels* (each pixel 2x2 on the panel, 3x3 for the Game
  Gear: sharp), *fill the panel* (as large as fits), or *television shape*
  (as large as fits, with the pixels as wide as a television showed them:
  wider than tall for the Master System, narrower for the Mega Drive's 320
  pixel mode).
- **Pad**: six or three buttons (Mega Drive). A few old games only work
  with three.
- **Players**: with *USB pad is 1, keys are 2* two can play, one on the pad
  and one on the keys. The badge reads one USB pad.
- **Machine**: America (60 Hz), Europe (50 Hz), Japan, or as the game asks.
  With "as the game asks", a file with "(PAL)", "[PAL]", "(Europe)", "(E)" or
  "50Hz" in its name runs at 50 Hz (after 0.1.0): Master System, Game Gear and
  SG-1000 ROMs do not say it themselves.
  It changes when a game is started.
- **Drawing**: *fast* draws a Mega Drive frame in one pass. It saves about
  1 ms a frame and is wrong in games that change the picture in the middle of
  a frame. Leave it on *accurate*.
- **Stop the game**: back to the list.

The choices and the volume are kept for the next time.

## Build

    git submodule update --init --recursive
    make build DEVICE=tanmatsu            # with log
    make build DEVICE=tanmatsu RELEASE=1  # without
    make install DEVICE=tanmatsu          # badgelink, never a serial flash

Needs ESP-IDF v6.0.2 (its path in `.IDF_PATH`).

## Tests on the PC

- `tools/host/test_input.sh`: the badge's input, settings and save-file code
  (`main/input.c`, `settings.c`, `safefile.c`) with the board support's own
  event structures.
- `tools/host/build.sh` builds the same core and glue for the PC:
  `build/host/pd_host rom frames shot.ppm` runs a ROM without a window and
  writes a picture.
- `tools/host/check.sh folder` runs every test ROM in a folder: sound,
  picture and save state, with the YM2612 on one thread and on two.
- `tools/testrom/make_testrom.py out.gg` makes a small test ROM of our own
  (colour bars and a tone) for the Game Gear or the Master System;
  `tools/testrom/make_sramrom.py folder` makes two that count their starts
  in battery RAM.

On the badge a test runs from `/picodrive/autorun.txt` with nobody there
(`main/main.c`, `read_autorun()`).

## Licence: free, not for sale

PicoDrive, the emulator inside this app, has its own licence. In plain
words:

- **This app is free of charge. Nobody may sell it**, alone or as part of
  something else, **and nobody may use it in a commercial product or
  activity.**
- Who gives a changed build to others gives the complete source code with
  it. The complete source of a build of this repository is: this repository
  with its two git submodules (PicoDrive and the port kit), the components
  named in `dependencies.lock`, and ESP-IDF v6.0.2.
- The licence text goes with every copy: it is in `LICENSE`.

The port's own files (`main/`, `components/picodrive/port/`, `tools/`) are
under the MIT licence, the scaffold files under CC0-1.0; each file says
which, or `REUSE.toml` does. Linked with PicoDrive, the binary as a whole is
under PicoDrive's terms. No GPL code is in it. NOTES.md, "Licence record",
has the list per part.

No game comes with the app. Games are under copyright: use ROMs of games
that you own.
