// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Text screens: 50 columns by 30 rows of an 8x8 font in a 400x240 RGB565
// picture, which the panel shows at twice the size.
#pragma once

#include <stdint.h>

#define MENU_W    400
#define MENU_H    240
#define MENU_COLS (MENU_W / 8)
#define MENU_ROWS (MENU_H / 8)

#define MENU_WHITE  0xFFFF
#define MENU_GREY   0x8410
#define MENU_BLUE   0x3C9F
#define MENU_YELLOW 0xFFE0

void menu_clear(uint16_t* pic);
// Text at a column and a row. "\n" goes to the next row at the same column.
// Text past the right edge is cut.
void menu_text(uint16_t* pic, int col, int row, uint16_t colour, const char* text);
// A filled bar over the whole width, behind a row
void menu_bar(uint16_t* pic, int row, uint16_t colour);
// Text on a black box in a picture of any size, at a pixel: for a line over
// the game's picture. Text past the right edge is cut.
void menu_text_px(uint16_t* pic, int stride, int width, int height, int x, int y, uint16_t colour, const char* text);
