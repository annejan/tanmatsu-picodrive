// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT

#include "input.h"

#include "pd_core.h"

static uint32_t keys_down;    // PD_* bits from the keys (scancodes)
static uint32_t spaces_down;  // the space bars, which come as navigation events
static uint32_t usb_down;     // PD_* bits from the USB gamepad
static uint32_t nav_down;     // EV_UP .. EV_RIGHT that a key holds
static bool     usb_in;
static bool     usb_menu;     // the pad's menu chord is down
static bool     f1_down;
static bool     two_players;

static uint32_t repeat_bits;  // the directions the repeat clock runs for
static uint32_t repeat_at;
static bool     repeat_armed;

#define EV_DIRS (EV_UP | EV_DOWN | EV_LEFT | EV_RIGHT)

void input_reset(void) {
    keys_down = spaces_down = usb_down = nav_down = 0;
    usb_menu = f1_down = false;
    repeat_bits  = 0;
    repeat_armed = false;
}

void input_two_players(bool on) {
    two_players = on;
}

// The badge's keys as a pad: the arrows; A S D for A B C and Q W E for
// X Y Z, as the pad has them in two rows; Enter for Start; Tab for Mode.
static uint32_t scancode_bit(uint32_t code) {
    switch (code) {
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_UP: return PD_UP;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN: return PD_DOWN;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_LEFT: return PD_LEFT;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT: return PD_RIGHT;
        case BSP_INPUT_SCANCODE_A: return PD_A;
        case BSP_INPUT_SCANCODE_S: return PD_B;
        case BSP_INPUT_SCANCODE_D: return PD_C;
        case BSP_INPUT_SCANCODE_Q: return PD_X;
        case BSP_INPUT_SCANCODE_W: return PD_Y;
        case BSP_INPUT_SCANCODE_E: return PD_Z;
        case BSP_INPUT_SCANCODE_ENTER: return PD_START;
        case BSP_INPUT_SCANCODE_TAB: return PD_MODE;
        default: return 0;
    }
}

// A USB gamepad, by the place of its buttons (the kit names them a bottom,
// b right, x left, y top): left, bottom and right are A, B and C, as on the
// three-button pad; the top one and the two shoulders are Y, X and Z.
// On a Master System B and C are buttons 1 and 2.
static uint32_t pad_from_usb(const gamepad_report_t* pad) {
    uint32_t bits = 0;
    if (pad->buttons.up || pad->ly < 64) bits |= PD_UP;
    if (pad->buttons.down || pad->ly > 192) bits |= PD_DOWN;
    if (pad->buttons.left || pad->lx < 64) bits |= PD_LEFT;
    if (pad->buttons.right || pad->lx > 192) bits |= PD_RIGHT;
    if (pad->buttons.x) bits |= PD_A;
    if (pad->buttons.a) bits |= PD_B;
    if (pad->buttons.b) bits |= PD_C;
    if (pad->buttons.l1) bits |= PD_X;
    if (pad->buttons.y) bits |= PD_Y;
    if (pad->buttons.r1) bits |= PD_Z;
    if (pad->buttons.start) bits |= PD_START;
    if (pad->buttons.select) bits |= PD_MODE;
    return bits;
}

uint32_t input_event(const bsp_input_event_t* event) {
    uint32_t events = 0;
    switch (event->type) {
        case INPUT_EVENT_TYPE_SCANCODE: {
            const uint32_t code    = event->args_scancode.scancode;
            const bool     release = (code & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) != 0;
            const uint32_t key     = code & ~(uint32_t)BSP_INPUT_SCANCODE_RELEASE_MODIFIER;
            const uint32_t bit     = scancode_bit(key);
            if (key == BSP_INPUT_SCANCODE_F1) {
                f1_down = !release;
                if (!release) events |= EV_F1;
            }
            if (release) {
                keys_down &= ~bit;
            } else {
                keys_down |= bit;
                events    |= EV_ANY_KEY;
            }
            break;
        }
        case INPUT_EVENT_TYPE_NAVIGATION: {
            const bsp_input_event_args_navigation_t* nav = &event->args_navigation;
            uint32_t                                 bit = 0;
            uint32_t                                 ev  = 0;
            switch (nav->key) {
                case BSP_INPUT_NAVIGATION_KEY_SPACE_L: bit = PD_B; break;
                case BSP_INPUT_NAVIGATION_KEY_SPACE_M:
                case BSP_INPUT_NAVIGATION_KEY_SPACE_R: bit = PD_C; break;
                case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP: ev = EV_VOL_UP; break;
                case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN: ev = EV_VOL_DOWN; break;
                case BSP_INPUT_NAVIGATION_KEY_ESC: ev = EV_ESC; break;
                case BSP_INPUT_NAVIGATION_KEY_UP: ev = EV_UP; break;
                case BSP_INPUT_NAVIGATION_KEY_DOWN: ev = EV_DOWN; break;
                case BSP_INPUT_NAVIGATION_KEY_LEFT: ev = EV_LEFT; break;
                case BSP_INPUT_NAVIGATION_KEY_RIGHT: ev = EV_RIGHT; break;
                case BSP_INPUT_NAVIGATION_KEY_RETURN: ev = EV_ENTER; break;
                case BSP_INPUT_NAVIGATION_KEY_F2: ev = EV_F2; break;
                case BSP_INPUT_NAVIGATION_KEY_F3: ev = EV_F3; break;
                case BSP_INPUT_NAVIGATION_KEY_F4: ev = EV_F4; break;
                case BSP_INPUT_NAVIGATION_KEY_F5: ev = EV_F5; break;
                case BSP_INPUT_NAVIGATION_KEY_F6: ev = EV_F6; break;
                default: break;
            }
            if (nav->state) {
                spaces_down |= bit;
                nav_down    |= ev & EV_DIRS;
                events      |= ev;
            } else {
                spaces_down &= ~bit;
                nav_down    &= ~(ev & EV_DIRS);
            }
            break;
        }
        case INPUT_EVENT_TYPE_ACTION:
            if (event->args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON && event->args_action.state) {
                events |= EV_LAUNCHER;
            }
            break;
        default: break;
    }
    return events;
}

uint32_t input_gamepad(bool connected, const gamepad_report_t* report) {
    const uint32_t before      = usb_down;
    const bool     menu_before = usb_menu;
    usb_in                     = connected;
    if (!connected) {
        usb_down = 0;
        usb_menu = false;
    } else if (report != NULL) {
        usb_down = pad_from_usb(report);
        usb_menu = report->buttons.home || (report->buttons.start && report->buttons.select);
    }
    uint32_t       events  = 0;
    const uint32_t pressed = usb_down & ~before;
    if (pressed & PD_UP) events |= EV_UP;
    if (pressed & PD_DOWN) events |= EV_DOWN;
    if (pressed & PD_LEFT) events |= EV_LEFT;
    if (pressed & PD_RIGHT) events |= EV_RIGHT;
    if (pressed & (PD_START | PD_B | PD_C)) events |= EV_ENTER;
    if (pressed & PD_A) events |= EV_BACK;
    if (pressed != 0) events |= EV_ANY_KEY;
    if (usb_menu && !menu_before) {
        // The chord is for the menu, not an Enter in it
        events = (events & ~(uint32_t)EV_ENTER) | EV_MENU;
    }
    return events;
}

static uint32_t usb_dirs(void) {
    uint32_t dirs = 0;
    if (usb_down & PD_UP) dirs |= EV_UP;
    if (usb_down & PD_DOWN) dirs |= EV_DOWN;
    if (usb_down & PD_LEFT) dirs |= EV_LEFT;
    if (usb_down & PD_RIGHT) dirs |= EV_RIGHT;
    return dirs;
}

uint32_t input_repeat(uint32_t now_ms) {
    const uint32_t held = nav_down | usb_dirs();
    if (held == 0 || held != repeat_bits) {
        repeat_bits  = held;
        repeat_at    = now_ms + 400;
        repeat_armed = held != 0;
        return 0;
    }
    if (repeat_armed && (int32_t)(now_ms - repeat_at) >= 0) {
        repeat_at = now_ms + 80;
        return held;
    }
    return 0;
}

uint32_t input_pad(int player) {
    const uint32_t keys = keys_down | spaces_down;
    // While the menu chord is down the game sees nothing of the pad
    const uint32_t usb  = usb_menu ? 0 : usb_down;
    if (two_players && usb_in) {
        return player == 0 ? usb : player == 1 ? keys : 0;
    }
    return player == 0 ? (keys | usb) : 0;
}

bool input_f1_down(void) {
    return f1_down;
}

bool input_pad_connected(void) {
    return usb_in;
}

bool input_pad_present(bool any_device_connected, bool gamepad_seen) {
    (void)any_device_connected;
    return gamepad_seen;
}
