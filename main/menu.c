// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT

#include "menu.h"

#include <stdbool.h>
#include <string.h>

#include "font8x8.h"

void menu_clear(uint16_t* pic) {
    memset(pic, 0, MENU_W * MENU_H * sizeof(uint16_t));
}

void menu_bar(uint16_t* pic, int row, uint16_t colour) {
    if (row < 0 || row >= MENU_ROWS) {
        return;
    }
    uint16_t* p = pic + row * 8 * MENU_W;
    for (int i = 0; i < 8 * MENU_W; i++) {
        p[i] = colour;
    }
}

void menu_text(uint16_t* pic, int col, int row, uint16_t colour, const char* text) {
    int x = col;
    for (const char* c = text; *c != '\0'; c++) {
        if (*c == '\n') {
            x = col;
            row++;
            continue;
        }
        if (x >= 0 && x < MENU_COLS && row >= 0 && row < MENU_ROWS) {
            // Anything outside ASCII (a name with an accent) shows as "?"
            const unsigned char  ch    = (unsigned char)*c;
            const uint8_t* const glyph = font8x8[(ch >= 0x20 && ch <= 0x7E ? ch : '?') - 0x20];
            uint16_t*            p     = pic + row * 8 * MENU_W + x * 8;
            for (int j = 0; j < 8; j++) {
                for (int i = 0; i < 8; i++) {
                    if (glyph[j] & (1u << i)) {
                        p[j * MENU_W + i] = colour;
                    }
                }
            }
        }
        x++;
    }
}

void menu_text_px(uint16_t* pic, int stride, int width, int height, int x, int y, uint16_t colour, const char* text) {
    if (y < 1 || y + 9 > height) {
        return;
    }
    for (const char* c = text; *c != '\0' && x >= 1 && x + 9 <= width; c++, x += 8) {
        const unsigned char  ch    = (unsigned char)*c;
        const uint8_t* const glyph = font8x8[(ch >= 0x20 && ch <= 0x7E ? ch : '?') - 0x20];
        for (int j = -1; j < 9; j++) {
            uint16_t* p = pic + (y + j) * stride + x;
            for (int i = -1; i < 9; i++) {
                const bool on = j >= 0 && j < 8 && i >= 0 && i < 8 && (glyph[j] & (1u << i)) != 0;
                p[i]          = on ? colour : 0;
            }
        }
    }
}
