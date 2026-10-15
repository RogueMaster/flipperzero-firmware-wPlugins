// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the game's menu (platform/fz_menu.h) over its frame, in the
// loader's font: dark letters with a light outline, readable on any wall.
// No firmware calls, so it builds on a PC too (menu preview). ui.c includes
// it, sharing the font (one copy in the app's RAM).

#include "menu_draw.h"

#include <string.h>

#include "ui_assets.h"

#define LINE   9 // pixels from one line to the next: the font's 7 and the outline's 2
#define TOP    11 // the first item, under the title
#define ROWS   ((64 - TOP) / LINE)
#define MARGIN 9 // left of the items: the cursor goes there
#define RIGHT  117 // the values end here (the view is 120 wide)

static int menu_glyph(char c)
{
	if(c >= 'a' && c <= 'z') c -= 'a' - 'A';
	return c >= UI_FONT_FIRST && c <= UI_FONT_LAST ? c - UI_FONT_FIRST : -1;
}

static int menu_text_width(const char* s, size_t n)
{
	int w = 0;
	for(size_t i = 0; i < n && s[i]; i++) w += menu_glyph(s[i]) < 0 ? UI_FONT_SPACE : ui_font_width[menu_glyph(s[i])];
	return w;
}

static void menu_put(uint8_t* frame, int x, int y, uint8_t level)
{
	if(x >= 0 && x < 128 && y >= 0 && y < 64) frame[y * 128 + x] = level;
}

// n characters of s at x, y: the outline (light) first, then the letters
static void menu_text(uint8_t* frame, uint8_t period, int x, int y, const char* s, size_t n)
{
	for(int pass = 0; pass < 2; pass++) {
		int cx = x;
		for(size_t i = 0; i < n && s[i]; i++) {
			const int g = menu_glyph(s[i]);
			if(g < 0) {
				cx += UI_FONT_SPACE;
				continue;
			}
			for(int r = 0; r < UI_FONT_H; r++) {
				const uint8_t bits = ui_font[g * UI_FONT_H + r];
				for(int b = 0; b < ui_font_width[g]; b++) {
					if(!(bits >> b & 1)) continue;
					if(pass)
						menu_put(frame, cx + b, y + r, period);
					else
						for(int dy = -1; dy <= 1; dy++)
							for(int dx = -1; dx <= 1; dx++) menu_put(frame, cx + b + dx, y + r + dy, 0);
				}
			}
			cx += ui_font_width[g];
		}
	}
}

static void menu_text_center(uint8_t* frame, uint8_t period, int y, const char* s, size_t n)
{
	menu_text(frame, period, (120 - menu_text_width(s, n)) / 2, y, s, n);
}

// a message: its lines, wrapped at words to the view's width, centred
static void menu_message(uint8_t* frame, uint8_t period, const char* s)
{
	const char* lines[8];
	size_t len[8];
	int count = 0;
	while(*s && count < 8) {
		size_t n = 0, fit = 0;
		while(s[n] && s[n] != '\n') {
			n++;
			if((!s[n] || s[n] == ' ' || s[n] == '\n') && menu_text_width(s, n) <= 116) fit = n;
			if(menu_text_width(s, n) > 116) break;
		}
		if(!fit) fit = n; // a word longer than the line
		lines[count] = s;
		len[count++] = fit;
		s += fit;
		while(*s == ' ') s++;
		if(*s == '\n') s++;
	}
	int y = (64 - count * LINE) / 2 + 1;
	for(int i = 0; i < count; i++, y += LINE) menu_text_center(frame, period, y, lines[i], len[i]);
}

void menu_draw(uint8_t* frame, uint8_t period, const fz_menu_t* m)
{
	// the game behind, washed out to a third of its darkness
	for(int y = 0; y < 64; y++)
		for(int x = 0; x < 120; x++) frame[y * 128 + x] /= 3;

	if(m->message) {
		menu_message(frame, period, m->message);
		return;
	}
	if(m->title) menu_text_center(frame, period, 1, m->title, strlen(m->title));

	// the rows around the cursor when there are more items than rows
	int first = m->cursor - ROWS / 2;
	if(first > m->count - ROWS) first = m->count - ROWS;
	if(first < 0) first = 0;
	for(int i = first; i < m->count && i < first + ROWS; i++) {
		const int y = TOP + (i - first) * LINE;
		if(i == m->cursor) menu_text(frame, period, 2, y, ">", 1);
		if(m->item[i]) menu_text(frame, period, MARGIN, y, m->item[i], strlen(m->item[i]));
		if(m->value[i][0])
			menu_text(frame, period, RIGHT - menu_text_width(m->value[i], 4), y, m->value[i], strlen(m->value[i]));
	}
}
