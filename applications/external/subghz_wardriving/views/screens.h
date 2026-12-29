#pragma once

#include "panel.h"

// What each scene shows on the shared view. The comments name the fields of the model it reads

/** The menu of the app, with GPS in the bottom line: list, gps */
void subghz_screen_start(Canvas* canvas, const SubGhzPanelModel* model);

/** How GPS is doing: gps, source */
void subghz_screen_gps(Canvas* canvas, const SubGhzPanelModel* model);

/** A received signal. title: the first line of its text, text: the others, info: frequency and
 * modulation, list and count: its place in the list, can_send, can_save, sending */
void subghz_screen_signal(Canvas* canvas, const SubGhzPanelModel* model);

/** A saved signal: title, text, info, can_send, sending, external */
void subghz_screen_emulate(Canvas* canvas, const SubGhzPanelModel* model);

/** The way to where a signal was heard: heard, gps, source, info */
void subghz_screen_geo(Canvas* canvas, const SubGhzPanelModel* model);

/** The menu of a saved file. title: its name, list, heard, gps */
void subghz_screen_file(Canvas* canvas, const SubGhzPanelModel* model);

/** title: the protocol, text: the file, info: frequency and modulation */
void subghz_screen_delete(Canvas* canvas, const SubGhzPanelModel* model);

/** Signals are about to be lost. leaves: Read, or only its list, count: signals, unsaved: how many
 * of them are not saved, saving, hold */
void subghz_screen_lose(Canvas* canvas, const SubGhzPanelModel* model);

/** title, text: two lines, info: frequency and modulation */
void subghz_screen_not_sent(Canvas* canvas, const SubGhzPanelModel* model);

void subghz_screen_no_keys(Canvas* canvas, const SubGhzPanelModel* model);

/** The bottom line for as long as the radio sends. Also for the list of signals */
void subghz_screen_draw_sending(Canvas* canvas);
