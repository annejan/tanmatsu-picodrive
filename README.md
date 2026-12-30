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

A `.zip` holds one ROM. The app starts with the list of files, at the game
that was chosen last. A file in another folder of the card can be chosen
too: `..` is the first row of every folder.

What the emulator writes is in `/picodrive`:

| File | Holds |
|---|---|
| `saves/megadrive`, `saves/sms`, `saves/gg`: `<name>.srm` | the game's battery RAM |
| `<name>.state`, `<name>.2.state` to `<name>.4.state` | the four slots of Save and Load |
| `<file name>.resume` | where the game was left |
| `games/<file name>.txt` | this game's own choices: pad, players, region, slot |
| `settings.txt` | volume, picture, drawing, the game that was chosen last |
| `log.txt` | the log |
| `crash.txt` | what ended the last run, when that was a crash or a game that stood still |

The saves of version 0.1 stay as they are: its battery RAM files, and its
one state of a game, which is slot 1 now.

**A game goes on where you left it.** When the menu opens, the whole machine
goes to the card, beside the menu, and the next start of that game reads it
back. *Restart*, in Options, starts the game from its beginning.

**A game that stands still.** When the app does nothing at all for 30
seconds, it writes down where it was (`crash.txt`) and goes back to the
launcher. A menu that waits for you, however long, is not that.

Battery saves go to the card two seconds after the game wrote them, when
the menu opens and when the game is left. Every file is a new file that
takes the old one's place when it is complete: a badge that loses power in
the middle keeps a whole file.

## Keys

| Key              | Does                                             |
|------------------|--------------------------------------------------|
| Arrows           | D-pad                                            |
| A S D            | A B C (Master System: S and D are buttons 1, 2)  |
| Q W E            | X Y Z                                            |
| Space bars       | left: B, middle and right: C                     |
| Enter            | Start (Master System: Pause)                     |
| Tab              | Mode                                             |
| Esc              | the menu                                         |
| Power button     | the menu, and back to the game                   |
| F2 / F3          | save / load, in the slot that the menu shows     |
| F4               | picture size                                     |
| Volume keys      | volume                                           |

A USB gamepad: the left, bottom and right buttons are A, B and C, the top
one is Y, the shoulders are X and Z, Start is Start and Select is Mode. The
home button, or Mode held and then Start, is the menu. A USB mouse: the
right button is the menu. A pad and a mouse may be plugged in and taken out
while a game runs.

## The menu

The power button opens it, and closes it from every page. So do Esc with
Fn, and the pad's home button. The game and its sound stand still.

| Keys | Gamepad | Mouse | Does |
|---|---|---|---|
| Up, Down | D-pad or left stick | pointer, wheel | another row |
| Left, Right | D-pad or left stick | click on the value, or on `<` | another value; in a list of files: a page |
| Enter, space bar | bottom button | click | choose |
| Esc, Backspace | right button | right button | back |
| F1 | | | the page with the keys |
| a letter or a digit | | | in a list of files: the next name that starts with it |

The bottom line shows the keys of what was used last: the badge's keys, the
pad or the mouse. A direction that is held goes on, and faster after a
good second; in a list of files Left and Right turn a page, and the list
stands where it was when you come back to it.

- **Back to the game**.
- **Save**, **Load**: four slots for each game. The row shows the slot and
  when it was saved; Left and Right choose another. Save and Load close the
  menu.
- **Options**:
  - **Volume**.
  - **Picture**: *whole pixels* (each pixel 2x2 on the panel, 3x3 for the
    Game Gear: sharp), *fill the panel* (as large as fits), or *television
    shape* (as large as fits, with the pixels as wide as a television
    showed them: wider than tall for the Master System, narrower for the
    Mega Drive's 320 pixel mode).
  - **Pad**: six or three buttons (Mega Drive). A few old games only work
    with three.
  - **Players**: with *two*, the gamepad is player 1 and the keys are
    player 2. The badge reads one USB pad.
  - **Region**: America (60 Hz), Europe (50 Hz), Japan, or *by the game*.
    With *by the game*, a file with "(PAL)", "[PAL]", "(Europe)", "(E)" or
    "50Hz" in its name runs at 50 Hz: Master System, Game Gear and SG-1000
    ROMs do not say it themselves. It changes when the game starts again,
    and the game then starts from its beginning.
  - **Drawing**: *fast* draws a Mega Drive frame in one pass. It saves
    about 1 ms a frame and is wrong in games that change the picture in the
    middle of a frame. Leave it on *accurate*.
  - **Keys**: the keys of this machine, on the badge and on a pad.
  - **Restart**: the game from its beginning. It asks first.
- **Other game**: the list of files. The game that runs waits behind it:
  Back is the menu again.
- **Leave**: to the launcher.

Pad, Players, Region and the slot are kept for each game. Volume, Picture
and Drawing are kept for all games.

## Build

    git submodule update --init --recursive
    make build DEVICE=tanmatsu            # with log
    make build DEVICE=tanmatsu RELEASE=1  # without
    make install DEVICE=tanmatsu          # badgelink, never a serial flash
    make build DEVICE=tanmatsu RELEASE=1 TEST=1   # a test build beside the released app

`TEST=1` gives the app the slug `test.picodrive` and the folder
`/picodrive-test` on the card, so that the released app and its saves stay
as they are. Put it on with `badgelink appfs upload test.picodrive
"PicoDrive menu test" 2 build/tanmatsu-test-release/application.bin`.

Needs ESP-IDF v6.0.2 (its path in `.IDF_PATH`).

## Tests on the PC

- `tools/host/test_input.sh`: the badge's input, settings and save-file code
  (`main/input.c`, `settings.c`, `safefile.c`) with the board support's own
  event structures.
- `tools/host/test_menu.sh [folder for pictures]`: the menu
  (`main/gamemenu.c` with the port kit's `tpk_menu`), every page played by
  the keys only, by a gamepad only and by a mouse only, through the board
  support's own events and the kit's own gamepad report.
- `tools/host/test_compat.sh [tag] [more ROMs]`: do the files of a released
  version still load? It builds the save and settings code of the tag
  (default `v0.1.1`) and of this tree. The old program writes a state, the
  battery RAM and `settings.txt` for our own test ROMs, and this tree's
  reads them. It does not cover `main/main.c`, which makes the files'
  names.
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
(`main/main.c`, `read_autorun()`). A job's word `keys=` is a player by
script: `keys=3000,power,500,down,right,enter,2000,f3,shot` presses those
keys through the board support's own queue, so the menu, the slots and
"where the game was left" run as they do for a player (`player_task()`).
It cannot press a gamepad or a mouse. `shot` writes the panel's picture to
the card; in play that is a pause of 0.2 to 0.6 s with silence, as the
menu is one, and its time is not in the job's figures. "Underruns in play"
in the record then counts only gaps that a player would hear.

The menu has the common blue of all emulators for the Tanmatsu. The port
kit can give a machine a colour and a mark of its own (`accent` and `mark`
in `tpk_menu_config_t`); this app sets neither.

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
