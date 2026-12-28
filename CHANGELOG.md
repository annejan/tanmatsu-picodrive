# Changes

## 0.2.0 (2026-12-28)

A new menu, and a game goes on where it was left. The battery saves, the
state and `settings.txt` of 0.1.1 are read as they are: its one state is
slot 1 of the four.

- The menu is the port kit's `tpk_menu`, the one that all emulators get: by
  the badge's keys, by a gamepad and by a mouse. It has the look of the
  Commodore 64 app's menu, in the same blue for every machine.
- In a list a direction that is held goes on and speeds up, Left and Right
  turn a page, a letter jumps to the next name with it, and the list stands
  where it was when you come back.
- The power button opens the menu and closes it. It no longer leaves the
  app: Leave is the menu's last row.
- In a menu the pad's bottom button chooses and its right button goes back.
  (Before: Start, B or C chose, and A went back.)
- A game goes on where it was left. Restart, in Options, starts it from its
  beginning.
- Four slots for Save and Load, with the day and time of each. F2 and F3
  use the slot that the menu shows. Slot 1 is the state of version 0.1.
- Pad, Players and Region are kept for each game. A game without choices
  of its own starts with what `settings.txt` had for all games.
- The start is a list of files, at the game that was chosen last, with
  folders: a ROM may be anywhere on the card.
- The right mouse button opens the menu.
- The keyboard task of the board support runs above the emulator now, so a
  key and the power button arrive in a game that leaves a core no time.
- For those who build the app: `make build DEVICE=tanmatsu RELEASE=1
  TEST=1` makes a test build that stands beside the released app
  (`test.picodrive`, with its files in `/picodrive-test`), and `make build`
  checks that the bootloader will map all of the app
  (`tools/check-page-tail.py`).

Tested:

- By hand on the badge, by the owner on 2026-12-28, a test build of this
  version's code with a save folder of its own: once with the badge's keys
  alone and once with a gamepad alone, choosing a game, Save, Load,
  Options, another game and Leave. All of it worked.
- On the badge, by script: copies of three save states that 0.1.1 wrote in
  the owner's own games load in this version, each where it was saved.
- By script on the badge, with nobody there, in test builds: the power
  button opens and closes the menu; every page; Save and Load in a slot,
  F2 and F3; a Mega Drive demo and a Game Gear game go on where they were
  left; a list of 502 files (held keys, pages, a letter, Home and End). Six
  games ran with the menu closed as fast as with the code of 0.1.1: five
  within 0.1 ms a frame, one 0.4 ms faster.
- On the PC: every page of the menu by the keys alone, by a gamepad alone
  and by a mouse alone (`tools/host/test_menu.sh`). States, battery RAM
  and settings written by the code of 0.1.1 are read by this version, and
  0.1.1 reads this version's settings (`tools/host/test_compat.sh`).

Not tested:

- A gamepad and a mouse in the menu by script on the badge: a script
  cannot make their reports.
- Battery RAM that 0.1.1 wrote was read on the PC only, not on a badge.

## 0.1.1 (2026-12-26)

- USB gamepad: with a second USB device beside the pad, such as a mouse,
  unplugging that device made the pad stop. Fixed.
- A game whose file name says "(PAL)", "[PAL]", "(Europe)", "(E)" or "50Hz"
  runs at 50 Hz when Machine is "as the game asks". Master System, Game
  Gear and SG-1000 ROMs do not say it themselves, and demos made for 50 Hz
  lose step with their music at 60.

## 0.1.0 (2026-12-26)

The first release.

- Sega Mega Drive / Genesis, Master System and Game Gear on PicoDrive
  (irixxxx/picodrive `ea492ccd`) with its C cores. Measured on the badge:
  60 frames a second with every frame drawn in ten Mega Drive games, 8 to
  13 ms of the 16.6 ms a frame has; a Master System frame takes 4 ms.
- Sound at 32 kHz. The YM2612 runs on the second core.
- A list of the ROMs in `/roms/megadrive`, `/roms/sms` and `/roms/gg` on
  the SD card (`.zip` too).
- The badge's keyboard and a USB gamepad, three or six buttons; two players
  with the pad and the keys.
- A menu in the game: save and load a state, reset, picture size (whole
  pixels, fill the panel, television shape), pad, players, machine (60 or
  50 Hz), drawing.
- Battery saves, written two seconds after the game wrote them, and save
  states, written beside the game. Settings are kept.

Tested:

- By hand, by the owner on a Tanmatsu on 2026-12-26, with Mega Drive games:
  the keyboard, a USB controller, saving and loading a state, the picture
  size, picture and sound.
- By script on the badge: ten Mega Drive games, battery saves over a
  restart, a state saved and loaded while the music plays, settings over a
  restart, the menu.
- Not by hand: a battery save over a restart, two players, Master System
  and Game Gear games (those ran from test ROMs by script only).

Known limits:

- No Sega CD, 32X or Pico.
- One USB gamepad.
- One save state for each game.
- The Master System's FM sound unit was not tried.
