# Changes

## 0.1.1 (not released yet)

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
