// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The badge's keys and a USB gamepad as two Sega pads and as menu events.
// Nothing in here touches the hardware: the caller hands over the events of
// the BSP's queue and the gamepad's reports, so tools/host/test_input.c can
// run the same code on the PC with the badge's own event structures.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "badge_hid_drivers.h"
#include "bsp/input.h"

// What happened, apart from the pads: the keys that are the app's own. The
// menu reads the keys, the pad and the mouse itself (the port kit's tpk_menu).
enum {
    EV_POWER    = 1 << 0,  // the power button: the menu
    EV_ESC      = 1 << 1,  // Esc: the menu
    EV_MENU     = 1 << 2,  // pad: the home button, or Mode held and then Start
    EV_F2       = 1 << 3,  // save
    EV_F3       = 1 << 4,  // load
    EV_F4       = 1 << 5,  // picture size
    EV_VOL_UP   = 1 << 6,
    EV_VOL_DOWN = 1 << 7,
};

// Forget every key and button that is down.
void input_reset(void);

// false (the start value): the keys and the pad are both player 1.
// true: the pad is player 1 and the keys are player 2, while a pad is in.
void input_two_players(bool on);

// One event from the BSP's queue. Returns EV_* bits.
uint32_t input_event(const bsp_input_event_t* event);

// The USB gamepad as it is now. `connected`: a pad is in; `report`: its
// latest report, or NULL when it sent none that says where its buttons are
// (the last one then stays). Returns EV_MENU when the menu's buttons went
// down.
uint32_t input_gamepad(bool connected, const gamepad_report_t* report);

// PD_* bits of player 0 or 1
uint32_t input_pad(int player);

bool input_pad_connected(void);

// Is a pad plugged in? The kit's "a device is connected" goes away when ANY
// USB device is unplugged, also a mouse beside a pad that stays; "a gamepad
// was seen" goes away only when the pad itself is unplugged. So only that one
// counts.
bool input_pad_present(bool any_device_connected, bool gamepad_seen);
