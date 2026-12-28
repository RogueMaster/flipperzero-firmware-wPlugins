/* File Manager Pro - screens: custom drawing, input handling, flows. */
#include "fmp.h"
#include "fmp_font.h"
#include "fmp_icons.h"

#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------- */
/* Low-level drawing helpers (128x64 monochrome)                             */
/* ------------------------------------------------------------------------- */

/* Unified text inset. Every text element keeps the same clear space from the
 * frame edges:
 *   - left-aligned text starts at FMP_TEXT_X (column 2), so columns 0..1 stay
 *     blank outside the title bar and full-row highlight bars;
 *   - right-aligned text ends at column 125 (FMP_TEXT_RIGHT_X = 127), so
 *     column 126..127 stay blank outside the scrollbar and highlight bars;
 *   - a full row is FMP_TEXT_COLS (20) characters: x = 2 .. 120, leaving 7
 *     blank columns on the right. 20 is the most a row can hold while both
 *     sides keep the same 2-pixel minimum inset (21 characters would reach
 *     column 126).
 * Two texts that share a row (name + value, title + right label) divide
 * these 20 columns with at least one blank column between them. */
#define FMP_TEXT_X            2
#define FMP_TEXT_COLS         20
#define FMP_TEXT_RIGHT_X      127
/* The right label of the title bar (pager, counters, selection, line number)
 * takes at most this many characters; the title gets the rest. */
#define FMP_HEADER_RIGHT_COLS 9
/* Columns available to text beside a line-number gutter (x = 28 .. 124 with a
 * 4-digit number). Mirrored by fmp_text_wrap_cols() in fmp_scan.c. */
#define FMP_TEXT_VIEW_COLS    16

static uint8_t fmp_slen(const char* s) {
    uint8_t n = 0;
    if(!s) return 0;
    while(s[n] && n < 200)
        n++;
    return n;
}

static void fmp_d_text(Canvas* c, int x, int y, const char* s) {
    if(!s) return;
    int px = x;
    for(; *s && px <= 128 - FMP_FONT_W; s++, px += FMP_FONT_ADVANCE) {
        unsigned char ch = (unsigned char)*s;
        if(ch < FMP_FONT_FIRST || ch > FMP_FONT_LAST) ch = '?';
        const uint8_t* g = FMP_FONT[ch - FMP_FONT_FIRST];
        for(int row = 0; row < FMP_FONT_H; row++) {
            uint8_t bits = g[row];
            if(!bits) continue;
            for(int col = 0; col < FMP_FONT_W; col++) {
                if(bits & (1U << col)) canvas_draw_dot(c, px + col, y + row);
            }
        }
    }
}

static void fmp_d_text_right(Canvas* c, int right_x, int y, const char* s) {
    int len = fmp_slen(s);
    int x = right_x - len * FMP_FONT_ADVANCE;
    if(x < 0) x = 0;
    fmp_d_text(c, x, y, s);
}

/* Centred text is fitted to a full 20-character row first, so it can never be
 * pinned to column 0 or cut off at the right edge. */
static void fmp_d_text_center(Canvas* c, int y, const char* s) {
    char tmp[FMP_TEXT_COLS + 1];
    fmp_fit_text(s ? s : "", tmp, FMP_TEXT_COLS, 0);
    int len = fmp_slen(tmp);
    int x = (128 - len * FMP_FONT_ADVANCE) / 2;
    if(x < FMP_TEXT_X) x = FMP_TEXT_X;
    fmp_d_text(c, x, y, tmp);
}

static void fmp_d_fit(Canvas* c, int x, int y, const char* s, size_t chars, uint8_t from_end) {
    char tmp[28];
    if(chars > sizeof(tmp) - 1) chars = sizeof(tmp) - 1;
    fmp_fit_text(s ? s : "", tmp, chars, from_end);
    fmp_d_text(c, x, y, tmp);
}

static void
    fmp_d_fit_right(Canvas* c, int right_x, int y, const char* s, size_t chars, uint8_t from_end) {
    char tmp[28];
    if(chars > sizeof(tmp) - 1) chars = sizeof(tmp) - 1;
    fmp_fit_text(s ? s : "", tmp, chars, from_end);
    fmp_d_text_right(c, right_x, y, tmp);
}

static void fmp_d_fit_center(Canvas* c, int y, const char* s, size_t chars, uint8_t from_end) {
    char tmp[28];
    if(chars > sizeof(tmp) - 1) chars = sizeof(tmp) - 1;
    fmp_fit_text(s ? s : "", tmp, chars, from_end);
    fmp_d_text_center(c, y, tmp);
}

/* Inverse title bar: title at x = 2 on the left, optional right-aligned text
 * ending at column 125. The right text takes at most FMP_HEADER_RIGHT_COLS (9)
 * characters, and the title is shortened to the remaining columns of the
 * 20-column row, so at least one blank column always separates them. Screens
 * have no footer bar: everything a footer used to carry lives here. */
static void fmp_d_header(Canvas* c, const char* title, const char* right) {
    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, 0, 0, 128, 9);
    char tmp[32];
    int right_chars = 0;
    if(right && *right) {
        fmp_fit_text(right, tmp, FMP_HEADER_RIGHT_COLS, 0);
        right_chars = fmp_slen(tmp);
        canvas_set_color(c, ColorWhite);
        fmp_d_text_right(c, FMP_TEXT_RIGHT_X, 1, tmp);
    }
    fmp_fit_text(title ? title : "", tmp, (size_t)(FMP_TEXT_COLS - right_chars), 0);
    canvas_set_color(c, ColorWhite);
    fmp_d_text(c, FMP_TEXT_X, 1, tmp);
    canvas_set_color(c, ColorBlack);
}

static void fmp_d_bar(Canvas* c, int x, int y, int w, int h, uint64_t num, uint64_t den) {
    canvas_set_color(c, ColorBlack);
    canvas_draw_frame(c, x, y, (size_t)w, (size_t)h);
    if(den) {
        uint64_t fill = num > den ? den : num;
        int inner = w - 2;
        int fw = (int)((fill * (uint64_t)inner) / den);
        if(fw > 0) canvas_draw_box(c, x + 1, y + 1, (size_t)fw, (size_t)(h - 2));
    }
}

static void fmp_d_scroll(Canvas* c, uint16_t top, uint16_t count, uint16_t rows) {
    if(count <= rows) return;
    const int x = 126, y0 = 10;
    /* The track is 9 rows per entry minus one: every list shows 6 rows, so
     * the track runs from row 10 to row 62 and row 63 stays empty. */
    const int h = (int)rows * FMP_ROW_H - 1;
    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, x, y0, 2, 1);
    canvas_draw_box(c, x, y0 + h - 1, 2, 1);
    uint16_t th = (uint16_t)((rows * h) / count);
    if(th < 5) th = 5;
    uint16_t max_top = (uint16_t)(count - rows);
    uint16_t t = top > max_top ? max_top : top;
    uint16_t ty = (uint16_t)(y0 + ((uint32_t)t * (uint32_t)(h - th)) / (max_top ? max_top : 1));
    canvas_draw_box(c, x, ty, 2, th);
}

/* Pager text for the title bar of the text viewer and hex view ("Pg 3/15").
 * The right label holds FMP_HEADER_RIGHT_COLS (9) characters: when the "Pg "
 * form is wider the prefix is dropped ("2184/2184" still fits), and when even
 * the bare form is too wide (hex view of a file near 4 GiB: 268,435,456
 * pages) only the current page number is shown; the absolute byte offset is
 * already on the "Pos" line of the hex view. */
static void fmp_d_pager_text(char* out, size_t out_size, uint32_t cur, uint32_t total) {
    char full[40], bare[32];
    snprintf(full, sizeof(full), "Pg %lu/%lu", (unsigned long)cur, (unsigned long)total);
    if(fmp_slen(full) <= FMP_HEADER_RIGHT_COLS) {
        fmp_strlcpy(out, full, out_size);
        return;
    }
    snprintf(bare, sizeof(bare), "%lu/%lu", (unsigned long)cur, (unsigned long)total);
    if(fmp_slen(bare) <= FMP_HEADER_RIGHT_COLS) {
        fmp_strlcpy(out, bare, out_size);
        return;
    }
    snprintf(out, out_size, "%lu", (unsigned long)cur);
}

/* Icons are 9x9 and are always drawn next to a list row whose highlight bar
 * starts one pixel above the text line (y - 1) and is 9 pixels tall. Anchoring
 * the icon at y - 1 keeps it inside the bar, so it stays fully visible (and
 * correctly inverted) on the selected row. */
static void fmp_d_icon(Canvas* c, uint8_t type, int x, int y) {
    if(type >= FmpTypeCount) type = FmpTypeUnknown;
    canvas_draw_xbm(c, x, y - 1, FMP_ICON_W, FMP_ICON_H, FMP_ICONS[type]);
}

/* Highlight helper for list rows: call before drawing row content. */
static void fmp_d_row_bg(Canvas* c, int y_row, bool hot, int right_width) {
    if(!hot) return;
    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, 0, y_row, (size_t)right_width, 9);
    canvas_set_color(c, ColorWhite);
}

/* 7x7 check box for list rows: columns x..x+6, rows y+1..y+7 (the glyphs of
 * the same row sit on rows y..y+6). Drawn in the current colour, so callers
 * switch to white on a highlighted row first. */
static void fmp_d_check(Canvas* c, int x, int y, bool marked) {
    canvas_draw_frame(c, x, y + 1, 7, 7);
    if(marked) canvas_draw_box(c, x + 1, y + 2, 5, 5);
}

/* Name on the left starting at column x, value right-aligned at column 125.
 * The name gets as many of the 20 columns as remain before the value, minus
 * at least one blank column, so a long name can never touch a long value. */
static void fmp_d_name_value(Canvas* c, int x, int y, const char* name, const char* value) {
    int vx = FMP_TEXT_RIGHT_X - fmp_slen(value) * FMP_FONT_ADVANCE;
    /* last glyph of an n-character name ends at x + (n-1)*6 + 4 and has to
     * end at or before vx - 2 (one blank column before the value). */
    int room = (vx - x - 6) / FMP_FONT_ADVANCE + 1;
    if(room < 1) room = 1;
    if(room > FMP_TEXT_COLS) room = FMP_TEXT_COLS;
    fmp_d_fit(c, x, y, name, (size_t)room, 0);
    fmp_d_text_right(c, FMP_TEXT_RIGHT_X, y, value);
}

/* ------------------------------------------------------------------------- */
/* Action labels                                                             */
/* ------------------------------------------------------------------------- */

static const char* fmp_action_label(uint16_t id) {
    switch(id) {
    case FmpActOpen:
        return "Open";
    case FmpActCopy:
        return "Copy";
    case FmpActCut:
        return "Cut";
    case FmpActPaste:
        return "Paste Here";
    case FmpActPasteRoot:
        return "Paste to SD Root";
    case FmpActClipClear:
        return "Clear Clipboard";
    case FmpActRename:
        return "Rename";
    case FmpActDelete:
        return "Delete";
    case FmpActNewFolder:
        return "New Folder";
    case FmpActNewFile:
        return "New File";
    case FmpActInfo:
        return "File Info";
    case FmpActAddFav:
        return "Add to Favorites";
    case FmpActAddQuick:
        return "Add to Quick Access";
    case FmpActSelectMode:
        return "Select Items";
    case FmpActSortByName:
        return "Sort by Name";
    case FmpActSortBySize:
        return "Sort by Size";
    case FmpActSortByType:
        return "Sort by Type";
    case FmpActSortByModified:
        return "Sort by Modified";
    case FmpActSortToggleOrder:
        return "Reverse Order";
    case FmpActFilterClear:
        return "Show All Files";
    case FmpActFilterNfc:
        return "Filter: NFC";
    case FmpActFilterIr:
        return "Filter: Infrared";
    case FmpActFilterSubghz:
        return "Filter: Sub-GHz";
    case FmpActFilterText:
        return "Filter: Text";
    case FmpActFilterApps:
        return "Filter: Apps";
    case FmpActFilterMenu:
        return "Filters...";
    case FmpActRefresh:
        return "Refresh";
    case FmpActPageMenu:
        return "More...";
    case FmpActBatchMenu:
        return "Batch Actions";
    case FmpActSelectAll:
        return "Select All";
    case FmpActDeselectAll:
        return "Deselect All";
    case FmpActInvert:
        return "Invert Selection";
    case FmpActSelectExt:
        return "By Extension...";
    case FmpActSelectExtNfc:
        return "NFC Files (.nfc)";
    case FmpActSelectExtIr:
        return "Infrared Files (.ir)";
    case FmpActSelectExtSubghz:
        return "Sub-GHz Files (.sub)";
    case FmpActSelectExtApps:
        return "Applications (.fap)";
    case FmpActSelectExtText:
        return "Text Files (.txt)";
    case FmpActSelectExtConfig:
        return "Config Files (.cfg)";
    case FmpActSelectExtImage:
        return "Images (.bmp/.png)";
    case FmpActSelectExtCustom:
        return "Custom List...";
    case FmpActSelectExit:
        return "Exit Select Mode";
    case FmpActSearchRun:
        return "Start Search";
    case FmpActSearchEditQuery:
        return "Search Text";
    case FmpActSearchType:
        return "File Type";
    case FmpActSearchScope:
        return "Location";
    case FmpActSearchSize:
        return "Size";
    case FmpActSearchDate:
        return "Date";
    case FmpActSearchRecursive:
        return "Include Subfolders";
    case FmpActSearchReset:
        return "Reset Filters";
    case FmpActSearchCancel:
        return "Cancel Search";
    case FmpActSearchEditFilters:
        return "Edit Filters";
    case FmpActSearchAgain:
        return "Search Again";
    case FmpActOpenFolder:
        return "Show in Folder";
    case FmpActStorageDetails:
        return "Overview";
    case FmpActStorageLargest:
        return "Largest Files";
    case FmpActStorageFolders:
        return "Folders by Size";
    case FmpActStorageExts:
        return "File Types";
    case FmpActStorageRescan:
        return "Scan Again";
    case FmpActStorageCancel:
        return "Cancel Scan";
    case FmpActDupScan:
        return "Scan for Duplicates";
    case FmpActDupView:
        return "Open Group";
    case FmpActDupTrash:
        return "Recycle Selected";
    case FmpActDupDelete:
        return "Delete Permanently";
    case FmpActDupResetSelection:
        return "Reset Selection";
    case FmpActRestore:
        return "Restore";
    case FmpActRestoreKeep:
        return "Restore as Copy";
    case FmpActRestoreReplace:
        return "Restore & Replace";
    case FmpActEmptyBin:
        return "Empty Recycle Bin";
    case FmpActDeleteForever:
        return "Delete Forever";
    case FmpActTextPrev:
        return "Previous Page";
    case FmpActTextNext:
        return "Next Page";
    case FmpActTextFind:
        return "Find Text";
    case FmpActTextFindNext:
        return "Find Next";
    case FmpActTextGoto:
        return "Go to Page";
    case FmpActTextLines:
        return "Toggle Line Numbers";
    case FmpActTextEdit:
        return "Edit File";
    case FmpActTextHex:
        return "Hex View";
    case FmpActHexToggle:
        return "Toggle ASCII";
    case FmpActHexJump:
        return "Go to Offset";
    case FmpActEditLine:
        return "Edit Line";
    case FmpActEditAddAfter:
        return "Insert Line Below";
    case FmpActEditInsertBefore:
        return "Insert Line Above";
    case FmpActEditDeleteLine:
        return "Delete Line";
    case FmpActEditSave:
        return "Save";
    case FmpActEditExit:
        return "Exit Editor";
    case FmpActEditDiscard:
        return "Discard Changes";
    case FmpActEditBackup:
        return "Toggle .bak Backup";
    case FmpActFavRemove:
        return "Remove Favorite";
    case FmpActRecentRemove:
        return "Remove from Recent";
    case FmpActRecentClear:
        return "Clear Recent List";
    case FmpActHistoryClear:
        return "Clear History";
    case FmpActHistoryDetails:
        return "Details";
    case FmpActQuickAdd:
        return "Add Shortcut...";
    case FmpActQuickRemove:
        return "Remove Shortcut";
    case FmpActReceivePhone:
        return "Receive from Phone";
    default:
        return "Action";
    }
}

static const char* const FMP_MENU_ITEMS[] = {
    "Browse Files",
    "Quick Access",
    "Search Files",
    "Storage Analyzer",
    "Duplicate Finder",
    "Recycle Bin",
    "Favorites",
    "Recent Files",
    "Clipboard",
    "Operation History",
    "Settings",
    "About",
};
#define FMP_MENU_COUNT ((uint8_t)(sizeof(FMP_MENU_ITEMS) / sizeof(FMP_MENU_ITEMS[0])))

static const char* const FMP_SETTINGS_LABELS[9] = {
    "Hidden files",
    "Sort by",
    "Order",
    "Recycle bin",
    "Confirm deletes",
    "History",
    "Recent files",
    "Editor .bak",
    "Vibration",
};
#define FMP_SETTINGS_COUNT 9

/* ------------------------------------------------------------------------- */
/* Screen drawing                                                            */
/* ------------------------------------------------------------------------- */

static void fmp_draw_menu(FmpApp* app, Canvas* c) {
    fmp_d_header(c, FMP_APP_NAME, NULL);
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint8_t idx = (uint8_t)(app->menu_top + r);
        if(idx >= FMP_MENU_COUNT) break;
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == app->menu_index);
        fmp_d_row_bg(c, y - 1, hot, 126);
        fmp_d_text(c, FMP_TEXT_X, y, FMP_MENU_ITEMS[idx]);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, app->menu_top, FMP_MENU_COUNT, FMP_ROWS);
}

static void fmp_draw_browse(FmpApp* app, Canvas* c) {
    FmpBrowseState* b = &app->browse;
    if(!b->opened) {
        fmp_d_header(c, "Browse", NULL);
        fmp_d_text_center(c, 24, "Cannot open folder");
        fmp_d_text_center(c, 34, "Check the SD card.");
        return;
    }
    char title[26];
    const char* base = fmp_basename(b->path);
    if(b->depth == 0 && strcmp(b->path, "/ext") == 0)
        fmp_strlcpy(title, "SD Card", sizeof(title));
    else
        fmp_fit_text(*base ? base : "/", title, FMP_TEXT_COLS, 0);
    char right[10];
    right[0] = 0;
    if(app->select_active)
        snprintf(right, sizeof(right), "[%u]", (unsigned)app->selected.count);
    else if(b->filter_label[0])
        fmp_strlcpy(right, b->filter_label, sizeof(right));
    fmp_d_header(c, title, right[0] ? right : NULL);

    if(b->cache.count == 0) {
        fmp_d_text_center(c, 23, "Empty folder");
        fmp_d_text_center(c, 33, "Hold OK for menu");
    }
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint16_t idx = (uint16_t)(b->top + r);
        if(idx >= b->cache.count) break;
        const FmpDirItem* it = &b->cache.items[idx];
        const char* name = fmp_dir_item_name(&b->cache, idx);
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == b->cursor);
        fmp_d_row_bg(c, y - 1, hot, 126);
        if(app->select_active) {
            char full[FMP_PATH_MAX];
            bool marked = fmp_path_join(full, sizeof(full), b->path, name) &&
                          fmp_op_is_selected(app, full);
            /* Check box at x = 2..8, icon at 10..18, name from x = 20. */
            canvas_set_color(c, hot ? ColorWhite : ColorBlack);
            fmp_d_check(c, FMP_TEXT_X, y, marked);
            fmp_d_icon(c, it->type, 10, y);
            fmp_d_fit(c, 20, y, name, 17, 0);
        } else {
            /* Icon at x = 2..10, name from x = 12 (ends at column 124 at most). */
            canvas_set_color(c, hot ? ColorWhite : ColorBlack);
            fmp_d_icon(c, it->type, FMP_TEXT_X, y);
            fmp_d_fit(c, 12, y, name, 19, 0);
        }
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, b->top, b->cache.count, FMP_ROWS);
}

/* Action menu: the six rows take the whole body (y = 10, 19, 28, 37, 46, 55)
 * like every other list; the last highlight bar ends on row 62 and row 63
 * stays empty. */
static void fmp_draw_action_menu(FmpApp* app, Canvas* c) {
    fmp_d_header(c, app->action_title, NULL);
    for(uint8_t r = 0; r < FMP_MENU_ROWS; r++) {
        uint8_t idx = (uint8_t)(app->action_top + r);
        if(idx >= app->action_count) break;
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == app->action_index);
        fmp_d_row_bg(c, y - 1, hot, 126);
        fmp_d_fit(c, FMP_TEXT_X, y, fmp_action_label(app->action_ids[idx]), FMP_TEXT_COLS, 0);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, app->action_top, app->action_count, FMP_MENU_ROWS);
}

/* Confirm dialog: up to 4 fitted lines at rows 11..41 (8-pixel pitch), then
 * two buttons at rows 50..59, with rows 60..63 left blank (no footer bar). */
#define FMP_CONFIRM_LINE_Y     11
#define FMP_CONFIRM_LINE_PITCH 8
#define FMP_CONFIRM_BTN_Y      50
#define FMP_CONFIRM_BTN_H      10
static void fmp_draw_confirm(FmpApp* app, Canvas* c) {
    FmpConfirmState* s = &app->confirm;
    char title[28];
    fmp_fit_text(s->title, title, FMP_TEXT_COLS, 0);
    fmp_d_header(c, title, NULL);
    for(uint8_t i = 0; i < 4; i++) {
        if(s->lines[i][0])
            fmp_d_text(
                c, FMP_TEXT_X, FMP_CONFIRM_LINE_Y + i * FMP_CONFIRM_LINE_PITCH, s->lines[i]);
    }
    const char* ok = s->ok_label[0] ? s->ok_label : "OK";
    const char* no = s->cancel_label[0] ? s->cancel_label : "Cancel";
    int w1 = fmp_slen(ok) * FMP_FONT_ADVANCE + 8;
    int w2 = fmp_slen(no) * FMP_FONT_ADVANCE + 8;
    int gap = 6;
    int x = (128 - (w1 + w2 + gap)) / 2;
    const int y = FMP_CONFIRM_BTN_Y, h = FMP_CONFIRM_BTN_H;
    for(uint8_t i = 0; i < 2; i++) {
        int bx = (i == 0) ? x : x + w1 + gap;
        int bw = (i == 0) ? w1 : w2;
        bool sel = ((i == 0 && s->selected == 0) || (i == 1 && s->selected == 1));
        canvas_set_color(c, ColorBlack);
        if(sel) {
            canvas_draw_box(c, bx, y, (size_t)bw, (size_t)h);
            canvas_set_color(c, ColorWhite);
        } else {
            canvas_draw_frame(c, bx, y, (size_t)bw, (size_t)h);
        }
        /* label on rows 52..58, inside the 51..58 interior of the frame */
        fmp_d_text(c, bx + 4, y + 2, i == 0 ? ok : no);
        canvas_set_color(c, ColorBlack);
    }
}

static void fmp_draw_message(FmpApp* app, Canvas* c) {
    FmpMessageState* m = &app->message;
    char title[28];
    fmp_fit_text(m->title, title, FMP_TEXT_COLS, 0);
    fmp_d_header(c, title, NULL);
    /* 5 lines on rows 11..53; nothing is drawn below them. */
    for(uint8_t i = 0; i < 5; i++) {
        if(m->lines[i][0]) fmp_d_text(c, FMP_TEXT_X, 11 + i * 9, m->lines[i]);
    }
}

static void fmp_draw_quick(FmpApp* app, Canvas* c) {
    char right[16];
    snprintf(right, sizeof(right), "%u saved", (unsigned)app->quick_count);
    fmp_d_header(c, "Quick Access", right);
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint8_t idx = (uint8_t)(app->quick_top + r);
        if(idx >= app->quick_count) break;
        FmpQuickItem* q = &app->quick[idx];
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == app->quick_index);
        fmp_d_row_bg(c, y - 1, hot, 126);
        canvas_set_color(c, hot ? ColorWhite : ColorBlack);
        fmp_d_icon(c, q->icon, FMP_TEXT_X, y);
        fmp_d_fit(c, 12, y, q->label, 19, 0);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, app->quick_top, app->quick_count, FMP_ROWS);
}

static void fmp_draw_search(FmpApp* app, Canvas* c) {
    FmpSearchState* s = &app->search;
    if(s->active) {
        fmp_d_header(c, "Searching...", NULL);
        char q[44];
        fmp_fit_text(s->query[0] ? s->query : "(any name)", q, 13, 0); /* "Query: " is 7 */
        char line[56];
        snprintf(line, sizeof(line), "Query: %s", q);
        fmp_d_text(c, FMP_TEXT_X, 11, line);
        {
            char t[24];
            fmp_fit_text(fmp_search_type_label(s->type), t, 14, 0); /* "Type: " is 6 */
            snprintf(line, sizeof(line), "Type: %s", t);
            fmp_d_text(c, FMP_TEXT_X, 20, line);
        }
        {
            char t[28];
            snprintf(
                t,
                sizeof(t),
                "%s%s",
                fmp_search_scope_label(s->scope),
                s->recursive ? ", all depths" : ", top folder");
            fmp_d_fit(c, FMP_TEXT_X, 29, t, FMP_TEXT_COLS, 0);
        }
        snprintf(line, sizeof(line), "Files seen: %lu", (unsigned long)s->seen);
        fmp_d_fit(c, FMP_TEXT_X, 38, line, FMP_TEXT_COLS, 0);
        snprintf(
            line,
            sizeof(line),
            "Matches: %lu%s",
            (unsigned long)s->matched,
            s->truncated ? "+" : "");
        fmp_d_fit(c, FMP_TEXT_X, 47, line, FMP_TEXT_COLS, 0);
        return;
    }
    fmp_d_header(c, "Search Files", NULL);
    static const char* const FORM[8] = {
        "Query", "Type", "Location", "Size", "Date", "Subfolders", "Start Search", "Reset Filters"};
    uint8_t count = 8;
    /* keep the cursor inside the visible window */
    if(s->form_index >= FMP_ROWS) {
        /* top is derived on the fly */
    }
    uint8_t top = 0;
    if(s->form_index >= FMP_ROWS) top = (uint8_t)(s->form_index - FMP_ROWS + 1);
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint8_t idx = (uint8_t)(top + r);
        if(idx >= count) break;
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == s->form_index);
        fmp_d_row_bg(c, y - 1, hot, 126);
        char line[44];
        switch(idx) {
        case 0: {
            char q[28];
            fmp_fit_text(s->query[0] ? s->query : "(any)", q, 13, 0);
            snprintf(line, sizeof(line), "Query: %s", q);
            break;
        }
        case 1:
            snprintf(line, sizeof(line), "Type: %s", fmp_search_type_label(s->type));
            break;
        case 2:
            snprintf(line, sizeof(line), "Location: %s", fmp_search_scope_label(s->scope));
            break;
        case 3:
            snprintf(line, sizeof(line), "Size: %s", fmp_search_size_label(s->size));
            break;
        case 4:
            snprintf(line, sizeof(line), "Date: %s", fmp_search_date_label(s->date));
            break;
        case 5:
            snprintf(line, sizeof(line), "Subfolders: %s", s->recursive ? "On" : "Off");
            break;
        default:
            snprintf(line, sizeof(line), "%s", FORM[idx]);
            break;
        }
        fmp_d_fit(c, FMP_TEXT_X, y, line, FMP_TEXT_COLS, 0);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, top, count, FMP_ROWS);
}

static void fmp_draw_results(FmpApp* app, Canvas* c) {
    FmpSearchState* s = &app->search;
    char title[26];
    snprintf(
        title, sizeof(title), "Results: %u%s", (unsigned)s->results.count, s->truncated ? "+" : "");
    char right[12];
    right[0] = 0;
    if(app->select_active)
        snprintf(right, sizeof(right), "[%u]", (unsigned)app->selected.count);
    else if(s->results.count == 0 && s->cancelled)
        fmp_strlcpy(right, "Cancelled", sizeof(right));
    fmp_d_header(c, title, right[0] ? right : NULL);
    if(s->results.count == 0) {
        fmp_d_text_center(c, 22, "No matches found");
        fmp_d_text_center(c, 33, "Try other filters");
        return;
    }
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint16_t idx = (uint16_t)(s->top + r);
        if(idx >= s->results.count) break;
        const char* path = s->results.items[idx];
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == s->cursor);
        fmp_d_row_bg(c, y - 1, hot, 126);
        uint8_t type = (s->type == 9) ? FmpTypeFolder : fmp_type_from_path(path);
        if(app->select_active) {
            bool marked = fmp_op_is_selected(app, path);
            /* Check box at x = 2..8, icon at 10..18, name from x = 20. */
            canvas_set_color(c, hot ? ColorWhite : ColorBlack);
            fmp_d_check(c, FMP_TEXT_X, y, marked);
            fmp_d_icon(c, type, 10, y);
            fmp_d_fit(c, 20, y, fmp_basename(path), 17, 0);
        } else {
            /* Icon at x = 2..10, name from x = 12 (ends at column 124 at most). */
            canvas_set_color(c, hot ? ColorWhite : ColorBlack);
            fmp_d_icon(c, type, FMP_TEXT_X, y);
            fmp_d_fit(c, 12, y, fmp_basename(path), 19, 0);
        }
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, s->top, s->results.count, FMP_ROWS);
}

static const char* const FMP_STORAGE_KEYS[8] =
    {"Used", "Free", "Apps", "NFC", "Infrared", "Sub-GHz", "Other", "Scanned"};

/* Removes the blank fmp_human_size puts between the number and the unit. */
static void fmp_compact_size(char* s) {
    char* sp = strchr(s, ' ');
    if(sp) memmove(sp, sp + 1, strlen(sp));
}

static void
    fmp_storage_row_text(const FmpStorageState* st, uint8_t idx, char* value, size_t vsize) {
    char a[16], b[16];
    switch(idx) {
    case 0: {
        /* "133GB/499GB" has to fit the 12-character value column, so the
         * space between number and unit is dropped on this one row. */
        fmp_human_size(st->used, a, sizeof(a));
        fmp_human_size(st->total, b, sizeof(b));
        fmp_compact_size(a);
        fmp_compact_size(b);
        snprintf(value, vsize, "%s/%s", a, b);
        break;
    }
    case 1:
        fmp_human_size(st->free_space, value, vsize);
        break;
    case 2:
        fmp_human_size(st->cat[0], value, vsize);
        break;
    case 3:
        fmp_human_size(st->cat[1], value, vsize);
        break;
    case 4:
        fmp_human_size(st->cat[2], value, vsize);
        break;
    case 5:
        fmp_human_size(st->cat[3], value, vsize);
        break;
    case 6:
        fmp_human_size(st->cat[4], value, vsize);
        break;
    default:
        snprintf(value, vsize, "%lu files", (unsigned long)st->scan_files);
        break;
    }
}

static void fmp_draw_storage(FmpApp* app, Canvas* c) {
    FmpStorageState* st = &app->storage_scan;
    fmp_d_header(c, "Storage Analyzer", NULL);
    if(st->phase == 1) {
        char line[40];
        fmp_d_header(c, "Analyzing SD Card", NULL);
        snprintf(line, sizeof(line), "Files: %lu", (unsigned long)st->scan_files);
        fmp_d_fit(c, FMP_TEXT_X, 11, line, FMP_TEXT_COLS, 0);
        snprintf(line, sizeof(line), "Folders: %lu", (unsigned long)st->scan_dirs);
        fmp_d_fit(c, FMP_TEXT_X, 20, line, FMP_TEXT_COLS, 0);
        {
            char sz[16];
            fmp_human_size(st->scan_bytes, sz, sizeof(sz));
            snprintf(line, sizeof(line), "Size so far: %s", sz);
            fmp_d_fit(c, FMP_TEXT_X, 29, line, FMP_TEXT_COLS, 0);
        }
        snprintf(line, sizeof(line), "Entries: %lu", (unsigned long)st->scan_entries);
        fmp_d_fit(c, FMP_TEXT_X, 38, line, FMP_TEXT_COLS, 0);
        fmp_d_text(c, FMP_TEXT_X, 47, "Scanning the card...");
        return;
    }
    if(st->phase == 2) {
        for(uint8_t r = 0; r < FMP_ROWS; r++) {
            uint8_t idx = (uint8_t)(st->top + r);
            if(idx >= 8) break;
            int y = 10 + r * FMP_ROW_H;
            bool hot = (idx == st->cursor);
            fmp_d_row_bg(c, y - 1, hot, 126);
            char value[44];
            fmp_storage_row_text(st, idx, value, sizeof(value));
            /* key at x = 2 (max 8 chars, ends column 48), value 12 chars ending at
             * column 125 (starts column 55): 6 blank columns in between. */
            fmp_d_text(c, FMP_TEXT_X, y, FMP_STORAGE_KEYS[idx]);
            fmp_d_fit_right(c, FMP_TEXT_RIGHT_X, y, value, 12, 0);
            canvas_set_color(c, ColorBlack);
        }
        fmp_d_scroll(c, st->top, 8, FMP_ROWS);
        return;
    }
    if(st->phase == 4) {
        fmp_d_text_center(c, 22, "SD card unavailable");
        fmp_d_text_center(c, 33, "Check card and retry");
        return;
    }
    if(st->phase == 3) {
        fmp_d_text_center(c, 22, "Last scan cancelled");
        fmp_d_text_center(c, 33, "Press OK to scan SD");
    } else {
        fmp_d_text_center(c, 22, "Scan SD to see usage");
        fmp_d_text_center(c, 33, "Press OK to begin");
    }
}

static void fmp_draw_largest(FmpApp* app, Canvas* c) {
    FmpStorageState* st = &app->storage_scan;
    char right[16];
    right[0] = 0;
    if(st->largest_count) snprintf(right, sizeof(right), "%u files", (unsigned)st->largest_count);
    fmp_d_header(c, "Largest Files", right[0] ? right : NULL);
    if(st->largest_count == 0) {
        fmp_d_text_center(c, 22, "No files found");
        fmp_d_text_center(c, 33, "Run a scan first");
        return;
    }
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint16_t idx = (uint16_t)(st->top + r);
        if(idx >= st->largest_count) break;
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == st->cursor);
        fmp_d_row_bg(c, y - 1, hot, 126);
        char sz[16];
        fmp_human_size(st->largest[idx].size, sz, sizeof(sz));
        fmp_d_name_value(c, FMP_TEXT_X, y, fmp_basename(st->largest[idx].path), sz);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, st->top, st->largest_count, FMP_ROWS);
}

static void fmp_draw_storage_folders(FmpApp* app, Canvas* c) {
    FmpStorageState* st = &app->storage_scan;
    fmp_d_header(c, "Folders by Size", NULL);
    if(st->folder_count == 0) {
        fmp_d_text_center(c, 24, "No folders scanned");
        return;
    }
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint16_t idx = (uint16_t)(st->top + r);
        if(idx >= st->folder_count) break;
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == st->cursor);
        fmp_d_row_bg(c, y - 1, hot, 126);
        char sz[16];
        fmp_human_size(st->folders[idx].size, sz, sizeof(sz));
        fmp_d_name_value(c, FMP_TEXT_X, y, st->folders[idx].name, sz);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, st->top, st->folder_count, FMP_ROWS);
}

static void fmp_draw_storage_exts(FmpApp* app, Canvas* c) {
    FmpStorageState* st = &app->storage_scan;
    fmp_d_header(c, "File Types", NULL);
    if(st->ext_count == 0) {
        fmp_d_text_center(c, 24, "No files scanned");
        return;
    }
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint16_t idx = (uint16_t)(st->top + r);
        if(idx >= st->ext_count) break;
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == st->cursor);
        fmp_d_row_bg(c, y - 1, hot, 126);
        char cnt[12], sz[16];
        snprintf(cnt, sizeof(cnt), "%lu", (unsigned long)st->exts[idx].count);
        fmp_human_size(st->exts[idx].bytes, sz, sizeof(sz));
        int vx = FMP_TEXT_RIGHT_X - fmp_slen(sz) * FMP_FONT_ADVANCE; /* size starts here */
        /* Count: at most 5 characters, ending one blank column left of the size. */
        char cfit[8];
        fmp_fit_text(cnt, cfit, 5, 0);
        int count_right = vx - FMP_FONT_ADVANCE;
        int count_x = count_right - fmp_slen(cfit) * FMP_FONT_ADVANCE;
        /* Extension: at most 8 characters; its last glyph ends before count_x - 1. */
        int ext_room = (count_x - FMP_TEXT_X - 6) / FMP_FONT_ADVANCE + 1;
        if(ext_room < 1) ext_room = 1;
        if(ext_room > 8) ext_room = 8;
        fmp_d_fit(c, FMP_TEXT_X, y, st->exts[idx].ext, (size_t)ext_room, 0);
        fmp_d_text_right(c, count_right, y, cfit);
        fmp_d_text_right(c, FMP_TEXT_RIGHT_X, y, sz);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, st->top, st->ext_count, FMP_ROWS);
}

static void fmp_draw_dup_stats(FmpApp* app, Canvas* c) {
    FmpDupState* d = &app->dup;
    char line[48];
    if(d->phase == 1) {
        fmp_d_header(c, "Scanning Files...", NULL);
        snprintf(line, sizeof(line), "Files seen: %lu", (unsigned long)d->files_seen);
        fmp_d_fit(c, FMP_TEXT_X, 12, line, FMP_TEXT_COLS, 0);
        snprintf(line, sizeof(line), "Files hashed: %lu", (unsigned long)d->files_scanned);
        fmp_d_fit(c, FMP_TEXT_X, 22, line, FMP_TEXT_COLS, 0);
        snprintf(line, sizeof(line), "Candidates: %u", (unsigned)d->file_count);
        fmp_d_fit(c, FMP_TEXT_X, 32, line, FMP_TEXT_COLS, 0);
        fmp_d_text(c, FMP_TEXT_X, 44, "Hashing file data");
        return;
    }
    if(d->phase == 2) {
        fmp_d_header(c, "Verifying...", NULL);
        snprintf(
            line,
            sizeof(line),
            "Group %u of %u",
            (unsigned)(d->verify_group + 1),
            (unsigned)d->group_count);
        fmp_d_fit(c, FMP_TEXT_X, 12, line, FMP_TEXT_COLS, 0);
        fmp_d_text(c, FMP_TEXT_X, 22, "Byte-by-byte check");
        fmp_d_text(c, FMP_TEXT_X, 32, "of same-size files");
        fmp_d_bar(c, FMP_TEXT_X, 44, 100, 7, d->verify_group, d->group_count ? d->group_count : 1);
        return;
    }
    if(d->phase == 0) {
        fmp_d_header(c, "Duplicate Finder", NULL);
        fmp_d_text(c, FMP_TEXT_X, 11, "Find identical files");
        fmp_d_text(c, FMP_TEXT_X, 20, "on the SD card.");
        fmp_d_text(c, FMP_TEXT_X, 32, "Size + hash, then");
        fmp_d_text(c, FMP_TEXT_X, 41, "compare every byte.");
        return;
    }
    if(d->phase == 4) {
        fmp_d_header(c, "Scan Cancelled", NULL);
        fmp_d_text_center(c, 24, "Scan was cancelled");
        return;
    }
    if(d->phase == 5 || d->phase == 0xFF) {
        fmp_d_header(c, "Scan Failed", NULL);
        fmp_d_text_center(c, 24, "Cannot read SD card");
        return;
    }
    if(d->group_count == 0) {
        fmp_d_header(c, "No Duplicates", NULL);
        fmp_d_text_center(c, 22, "No duplicates found");
        fmp_d_text_center(c, 33, d->truncated ? "Scan hit file limit" : "Everything is unique");
        return;
    }
    fmp_d_header(c, "Duplicates Found", NULL);
    FmpDupGroup* g = &d->groups[d->current_group < d->group_count ? d->current_group : 0];
    char sz[16], sz2[16];
    fmp_human_size(g->size, sz, sizeof(sz));
    fmp_human_size(fmp_dup_recoverable(g), sz2, sizeof(sz2));
    snprintf(
        line,
        sizeof(line),
        "Groups found: %u%s",
        (unsigned)d->group_count,
        d->truncated ? "+" : "");
    fmp_d_fit(c, FMP_TEXT_X, 11, line, FMP_TEXT_COLS, 0);
    snprintf(
        line,
        sizeof(line),
        "Group %u/%u: %u copies",
        (unsigned)(d->current_group + 1),
        (unsigned)d->group_count,
        (unsigned)g->count);
    fmp_d_fit(c, FMP_TEXT_X, 20, line, FMP_TEXT_COLS, 0);
    snprintf(line, sizeof(line), "Size each: %s", sz);
    fmp_d_fit(c, FMP_TEXT_X, 29, line, FMP_TEXT_COLS, 0);
    snprintf(line, sizeof(line), "Selected: %u copies", (unsigned)fmp_op_dup_selected_count(g));
    fmp_d_fit(c, FMP_TEXT_X, 38, line, FMP_TEXT_COLS, 0);
    snprintf(line, sizeof(line), "Recoverable: %s", sz2);
    fmp_d_fit(c, FMP_TEXT_X, 47, line, FMP_TEXT_COLS, 0);
}

static void fmp_draw_dup_group(FmpApp* app, Canvas* c) {
    FmpDupState* d = &app->dup;
    if(d->current_group >= d->group_count) {
        fmp_d_header(c, "Duplicates", NULL);
        fmp_d_text_center(c, 24, "No group selected");
        return;
    }
    FmpDupGroup* g = &d->groups[d->current_group];
    char title[26];
    snprintf(
        title,
        sizeof(title),
        "Group %u/%u",
        (unsigned)(d->current_group + 1),
        (unsigned)d->group_count);
    fmp_d_header(c, title, g->verified == 1 ? "OK" : "?");
    if(g->verified != 1) {
        fmp_d_text_center(c, 22, "Verification failed");
        fmp_d_text_center(c, 33, "No duplicates here");
        return;
    }
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint8_t idx = (uint8_t)(d->top + r);
        if(idx >= g->count) break;
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == d->cursor);
        fmp_d_row_bg(c, y - 1, hot, 126);
        bool marked = (g->selected_mask & (1U << idx)) != 0;
        canvas_set_color(c, hot ? ColorWhite : ColorBlack);
        fmp_d_check(c, FMP_TEXT_X, y, marked);
        fmp_d_fit(c, 11, y, fmp_basename(d->files[g->members[idx]].path), 17, 0);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, d->top, g->count, FMP_ROWS);
}

static void fmp_draw_recycle(FmpApp* app, Canvas* c) {
    FmpRecycleState* r = &app->recycle;
    /* Only the newest FMP_BIN_MAX entries are listed; the title bar says so
     * when older ones remain on the card (Empty Bin still reclaims them).
     * The right label holds 9 characters: "+9 older" .. "99+ older". */
    char right[16];
    right[0] = 0;
    if(r->count) {
        if(r->hidden > 99)
            fmp_strlcpy(right, "99+ older", sizeof(right));
        else if(r->hidden)
            snprintf(right, sizeof(right), "+%u older", (unsigned)r->hidden);
        else
            snprintf(right, sizeof(right), "%u items", (unsigned)r->count);
    }
    fmp_d_header(c, "Recycle Bin", right[0] ? right : NULL);
    if(r->count == 0) {
        fmp_d_text_center(c, 22, "Recycle bin is empty");
        fmp_d_text_center(c, 33, "Deleted items appear");
        return;
    }
    for(uint8_t row = 0; row < FMP_ROWS; row++) {
        uint16_t idx = (uint16_t)(r->top + row);
        if(idx >= r->count) break;
        FmpBinItem* it = &r->items[idx];
        int y = 10 + row * FMP_ROW_H;
        bool hot = (idx == r->cursor);
        fmp_d_row_bg(c, y - 1, hot, 126);
        const char* name = fmp_basename(it->original);
        uint8_t type = fmp_type_from_name(name, it->is_dir != 0);
        char sz[16];
        fmp_human_size(it->size, sz, sizeof(sz));
        /* Icon at x = 2..10, name from x = 12, size right-aligned at column
         * 125; the name gets the columns before the size minus a blank one. */
        canvas_set_color(c, hot ? ColorWhite : ColorBlack);
        fmp_d_icon(c, type, FMP_TEXT_X, y);
        fmp_d_name_value(c, 12, y, name, sz);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, r->top, r->count, FMP_ROWS);
}

static const char* const FMP_INFO_KEYS[8] =
    {"Name", "Folder", "Size", "Bytes", "Type", "Access", "Modified", "Time"};

static void fmp_draw_info(FmpApp* app, Canvas* c) {
    FmpInfoState* info = &app->info;
    fmp_d_header(c, "File Info", NULL);
    if(!info->loaded) {
        fmp_d_text_center(c, 24, "Item not found");
        return;
    }
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint8_t idx = (uint8_t)(app->info_top + r);
        if(idx >= 8) break;
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == app->info_index);
        fmp_d_row_bg(c, y - 1, hot, 126);
        char value[48];
        switch(idx) {
        case 0:
            fmp_strlcpy(value, info->name, sizeof(value));
            break;
        case 1:
            fmp_fit_text(info->dir, value, 13, 1);
            break;
        case 2:
            fmp_human_size(info->size, value, sizeof(value));
            break;
        case 3:
            snprintf(value, sizeof(value), "%llu B", (unsigned long long)info->size);
            break;
        case 4:
            fmp_strlcpy(value, fmp_type_label((FmpFileType)info->type), sizeof(value));
            break;
        case 5:
            fmp_strlcpy(
                value,
                info->is_dir ? "Folder" : (info->writable ? "Writable" : "Read-only"),
                sizeof(value));
            break;
        case 6:
            fmp_format_date(info->mtime, value, sizeof(value));
            break;
        default: {
            char dt[20];
            fmp_format_time(info->mtime, dt, sizeof(dt));
            /* "12 Mar 14:22" -> show the time part only */
            const char* sp = strrchr(dt, ' ');
            fmp_strlcpy(value, sp ? sp + 1 : dt, sizeof(value));
            break;
        }
        }
        /* Key at x = 2 (longest key "Modified" / "Infrared" is 8 chars and ends
         * at column 48); the value has 12 columns from column 50 and ends at
         * column 116, so the two can never touch. */
        fmp_d_text(c, FMP_TEXT_X, y, FMP_INFO_KEYS[idx]);
        fmp_d_fit(c, 50, y, value, 12, 0);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, app->info_top, 8, FMP_ROWS);
}

static void fmp_draw_text(FmpApp* app, Canvas* c) {
    FmpTextState* t = &app->text;
    /* Title bar: file name on the left, page counter on the right (it used
     * to sit in the footer as "Pg 3/15"). */
    char right[16];
    fmp_d_pager_text(right, sizeof(right), (uint32_t)t->page + 1U, t->pages ? t->pages : 1);
    fmp_d_header(c, fmp_basename(t->path), right);
    if(t->size == 0) {
        fmp_d_text_center(c, 24, "(empty file)");
    } else if(t->row_count == 0) {
        fmp_d_text_center(c, 24, "(no preview)");
    }
    for(uint8_t r = 0; r < t->row_count && r < FMP_ROWS; r++) {
        int y = 10 + r * FMP_ROW_H;
        if(t->line_numbers) {
            char num[12];
            uint32_t ln = t->row_line[r];
            snprintf(num, sizeof(num), "%4lu", (unsigned long)ln);
            fmp_d_text(c, FMP_TEXT_X, y, num);
            /* Gutter x = 2..24 for up to 4 digits, text at x = 28 (columns
             * 25..27 blank). A 5- or 6-digit number moves the text one or two
             * 6-pixel columns right so they never touch, and the row loses the
             * same number of columns (16, 15 or 14). fmp_scan.c wraps text at
             * the same width (fmp_text_wrap_cols). */
            int tx = 28;
            int cols = FMP_TEXT_VIEW_COLS;
            if(ln > 9999) {
                int extra = (ln > 99999) ? 2 : 1;
                tx += FMP_FONT_ADVANCE * extra;
                cols -= extra;
            }
            fmp_d_fit(c, tx, y, t->rows[r], (size_t)cols, 0);
        } else {
            fmp_d_fit(c, FMP_TEXT_X, y, t->rows[r], FMP_TEXT_COLS, 0);
        }
    }
}

static void fmp_draw_editor(FmpApp* app, Canvas* c) {
    FmpEditorState* e = &app->editor;
    /* Title bar: file name on the left, line counter on the right ("L3/120*";
     * the star marks unsaved changes). The counter used to be in the footer. */
    char right[20];
    right[0] = 0;
    if(e->buf) {
        snprintf(
            right,
            sizeof(right),
            "L%u/%u%s",
            (unsigned)(e->cursor + 1),
            (unsigned)e->line_count,
            e->dirty ? "*" : "");
    }
    fmp_d_header(c, fmp_basename(e->path), right[0] ? right : NULL);
    if(!e->buf) {
        fmp_d_text_center(c, 24, "No file open");
        return;
    }
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint16_t idx = (uint16_t)(e->top + r);
        if(idx >= e->line_count) break;
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == e->cursor);
        fmp_d_row_bg(c, y - 1, hot, 126);
        char num[8];
        snprintf(num, sizeof(num), "%3u", (unsigned)(idx + 1));
        /* Gutter at x = 2..20, text at x = 23 with 17 columns (ends column 122). */
        fmp_d_text(c, FMP_TEXT_X, y, num);
        fmp_d_fit(c, 23, y, e->buf + e->line_off[idx], 17, 0);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, e->top, e->line_count, FMP_ROWS);
}

static void fmp_draw_hex(FmpApp* app, Canvas* c) {
    FmpHexState* h = &app->hex;
    /* Title bar: file name on the left, page counter on the right. */
    char right[16];
    fmp_d_pager_text(right, sizeof(right), h->page + 1U, h->pages ? h->pages : 1);
    fmp_d_header(c, fmp_basename(h->path), right);
    static const char* const HEXD = "0123456789ABCDEF";
    if(h->size == 0) {
        fmp_d_text_center(c, 24, "(empty file)");
    }
    for(uint8_t r = 0; r < 4; r++) {
        int y = 10 + r * FMP_ROW_H;
        uint32_t base = h->page * 16U + (uint32_t)r * 4U;
        if(base >= h->size) break;
        char off[8];
        snprintf(off, sizeof(off), "%04lX", (unsigned long)(base & 0xFFFFU));
        /* Offset at x = 2..24; 4 byte columns at 28, 46, 64, 82 (18 px pitch,
         * each 2 digits wide); ASCII at 102..125 when enabled. */
        fmp_d_text(c, FMP_TEXT_X, y, off);
        for(uint8_t col = 0; col < 4; col++) {
            uint8_t idx = (uint8_t)(r * 4 + col);
            int bx = 28 + col * 18;
            char byte_txt[4];
            if(idx < h->data_len) {
                uint8_t v = h->data[idx];
                byte_txt[0] = HEXD[v >> 4];
                byte_txt[1] = HEXD[v & 0x0F];
                byte_txt[2] = 0;
            } else {
                byte_txt[0] = '-';
                byte_txt[1] = '-';
                byte_txt[2] = 0;
            }
            bool sel = (idx == h->selected) && idx < h->data_len;
            if(sel) {
                canvas_set_color(c, ColorBlack);
                canvas_draw_box(c, bx - 1, y - 1, 12, 9);
                canvas_set_color(c, ColorWhite);
                fmp_d_text(c, bx, y, byte_txt);
                canvas_set_color(c, ColorBlack);
            } else {
                fmp_d_text(c, bx, y, byte_txt);
            }
            if(h->ascii) {
                char ac[2];
                ac[1] = 0;
                if(idx < h->data_len) {
                    uint8_t v = h->data[idx];
                    ac[0] = (v >= 32 && v <= 126) ? (char)v : '.';
                } else {
                    ac[0] = ' ';
                }
                fmp_d_text(c, 102 + col * 6, y, ac);
            }
        }
    }
    int y5 = 10 + 4 * FMP_ROW_H;
    if(h->data_len > 0) {
        char line[32];
        uint32_t abs = h->page * 16U + (h->selected < h->data_len ? h->selected : 0);
        snprintf(
            line,
            sizeof(line),
            "Pos %08lX = 0x%02X",
            (unsigned long)abs,
            (unsigned)h->data[h->selected < h->data_len ? h->selected : 0]);
        fmp_d_fit(c, FMP_TEXT_X, y5, line, FMP_TEXT_COLS, 0);
    }
}

static void fmp_draw_favorites(FmpApp* app, Canvas* c) {
    char right[16];
    right[0] = 0;
    if(app->fav_count) snprintf(right, sizeof(right), "%u saved", (unsigned)app->fav_count);
    fmp_d_header(c, "Favorites", right[0] ? right : NULL);
    if(app->fav_count == 0) {
        fmp_d_text_center(c, 22, "No favorites yet");
        fmp_d_text_center(c, 33, "Add from item menu");
        return;
    }
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint8_t idx = (uint8_t)(app->fav_top + r);
        if(idx >= app->fav_count) break;
        FmpFavItem* f = &app->favs[idx];
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == app->fav_index);
        fmp_d_row_bg(c, y - 1, hot, 126);
        uint8_t type = f->is_dir ? FmpTypeFolder : fmp_type_from_name(f->path, false);
        canvas_set_color(c, hot ? ColorWhite : ColorBlack);
        fmp_d_icon(c, type, FMP_TEXT_X, y);
        fmp_d_fit(c, 12, y, f->label, 19, 0);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, app->fav_top, app->fav_count, FMP_ROWS);
}

static void fmp_draw_recent(FmpApp* app, Canvas* c) {
    char right[16];
    right[0] = 0;
    if(app->recent_count) snprintf(right, sizeof(right), "%u recent", (unsigned)app->recent_count);
    fmp_d_header(c, "Recent Files", right[0] ? right : NULL);
    if(app->recent_count == 0) {
        fmp_d_text_center(c, 22, "No recent files");
        fmp_d_text_center(c, 33, "Open a file to list");
        return;
    }
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint8_t idx = (uint8_t)(app->recent_top + r);
        if(idx >= app->recent_count) break;
        FmpRecentItem* it = &app->recent[idx];
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == app->recent_index);
        fmp_d_row_bg(c, y - 1, hot, 126);
        bool is_dir = fmp_path_is_dir(app, it->path);
        uint8_t type = is_dir ? FmpTypeFolder : fmp_type_from_name(it->path, false);
        canvas_set_color(c, hot ? ColorWhite : ColorBlack);
        fmp_d_icon(c, type, FMP_TEXT_X, y);
        fmp_d_fit(c, 12, y, fmp_basename(it->path), 19, 0);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, app->recent_top, app->recent_count, FMP_ROWS);
}

static void fmp_draw_history(FmpApp* app, Canvas* c) {
    fmp_d_header(c, "Operation History", NULL);
    if(app->history_count == 0) {
        fmp_d_text_center(c, 22, "Nothing recorded yet");
        fmp_d_text_center(c, 33, "History kept on SD");
        return;
    }
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint8_t idx = (uint8_t)(app->history_top + r);
        if(idx >= app->history_count) break;
        FmpHistoryItem* h = &app->history[idx];
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == app->history_index);
        fmp_d_row_bg(c, y - 1, hot, 126);
        char left[24], when[24];
        snprintf(left, sizeof(left), "%s %u", fmp_history_label(h->type), (unsigned)h->count);
        fmp_format_time(h->when, when, sizeof(when));
        /* Label from x = 2, time right-aligned at column 125; the label gets
         * 20 - 12 = 8 columns with a blank column before the time. */
        fmp_d_name_value(c, FMP_TEXT_X, y, left, when);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, app->history_top, app->history_count, FMP_ROWS);
}

static void fmp_settings_row(const FmpApp* app, uint8_t idx, char* value, size_t vsize) {
    const FmpSettings* s = &app->settings;
    switch(idx) {
    case 0:
        fmp_strlcpy(value, s->hidden ? "On" : "Off", vsize);
        break;
    case 1: {
        static const char* const K[] = {"Name", "Size", "Type", "Modified"};
        fmp_strlcpy(value, K[s->sort_key < 4 ? s->sort_key : 0], vsize);
        break;
    }
    case 2:
        fmp_strlcpy(value, s->sort_desc ? "Descending" : "Ascending", vsize);
        break;
    case 3:
        fmp_strlcpy(value, s->recycle ? "On" : "Off", vsize);
        break;
    case 4:
        fmp_strlcpy(value, s->confirm_del ? "On" : "Off", vsize);
        break;
    case 5:
        fmp_strlcpy(value, s->history ? "On" : "Off", vsize);
        break;
    case 6:
        fmp_strlcpy(value, s->recent ? "On" : "Off", vsize);
        break;
    case 7:
        fmp_strlcpy(value, s->backup ? "On" : "Off", vsize);
        break;
    default:
        fmp_strlcpy(value, s->vibro ? "On" : "Off", vsize);
        break;
    }
}

static void fmp_draw_settings(FmpApp* app, Canvas* c) {
    char right[16];
    snprintf(
        right,
        sizeof(right),
        "%u/%u",
        (unsigned)(app->settings_index + 1),
        (unsigned)FMP_SETTINGS_COUNT);
    fmp_d_header(c, "Settings", right);
    for(uint8_t r = 0; r < FMP_ROWS; r++) {
        uint8_t idx = (uint8_t)(app->settings_top + r);
        if(idx >= FMP_SETTINGS_COUNT) break;
        int y = 10 + r * FMP_ROW_H;
        bool hot = (idx == app->settings_index);
        fmp_d_row_bg(c, y - 1, hot, 126);
        char value[20];
        fmp_settings_row(app, idx, value, sizeof(value));
        fmp_d_name_value(c, FMP_TEXT_X, y, FMP_SETTINGS_LABELS[idx], value);
        canvas_set_color(c, ColorBlack);
    }
    fmp_d_scroll(c, app->settings_top, FMP_SETTINGS_COUNT, FMP_ROWS);
}

/* About: FMP_ABOUT_PAGES pages, six 20-column lines each (y = 10, 19, ..., 55,
 * glyphs ending on row 61; rows 62..63 stay empty). Page 1 is the app, page 2
 * the feature list, pages 3 and 4 explain how to receive files from a phone
 * over Bluetooth. The page number sits in the title bar's right label. */
#ifdef FMP_HOST_TEST
const char* const fmp_about_lines[FMP_ABOUT_PAGES][FMP_ROWS + 1] = {
#else
static const char* const fmp_about_lines[FMP_ABOUT_PAGES][FMP_ROWS + 1] = {
#endif
    {
        "File Manager Pro",
        "Version " FMP_APP_VERSION,
        "Built for Momentum",
        "Flipper Zero (f7)",
        "Offline and private",
        NULL,
    },
    {
        "Browse, copy, move,",
        "delete, search, find",
        "duplicates, recycle,",
        "view text and hex,",
        "edit small files.",
        NULL,
    },
    {
        "Receive from Phone:",
        "1. Copy the file",
        "   fmp_receive.html",
        "   to your phone.",
        "2. Open it in Chrome",
        "   or Edge.",
    },
    {
        "Receive from Phone:",
        "3. In a folder hold",
        "   OK, then More...",
        "4. Pick Receive from",
        "   Phone.",
        "5. Connect and send.",
    },
};

static void fmp_draw_about(FmpApp* app, Canvas* c) {
    uint8_t page = app->about_page < FMP_ABOUT_PAGES ? app->about_page : 0;
    char right[16];
    snprintf(right, sizeof(right), "%u/%u", (unsigned)(page + 1), (unsigned)FMP_ABOUT_PAGES);
    fmp_d_header(c, "About", right);
    for(uint8_t i = 0; i < FMP_ROWS; i++) {
        const char* line = fmp_about_lines[page][i];
        if(!line) break;
        fmp_d_text(c, FMP_TEXT_X, 10 + i * FMP_ROW_H, line);
    }
}

static void fmp_draw_progress(FmpApp* app, Canvas* c) {
    FmpJob* j = &app->job;
    const char* title = "Working";
    switch(j->kind) {
    case FmpJobCopy:
        title = "Copying Files";
        break;
    case FmpJobMove:
        title = "Moving Files";
        break;
    case FmpJobTrash:
        title = "Recycling Items";
        break;
    case FmpJobDelete:
        title = "Deleting Items";
        break;
    default:
        break;
    }
    char right[12];
    right[0] = 0;
    char line[48];
    fmp_job_status_line(app, line, sizeof(line));
    fmp_d_fit(c, FMP_TEXT_X, 11, line, FMP_TEXT_COLS, 0);
    fmp_d_fit(c, FMP_TEXT_X, 20, j->message[0] ? j->message : "Preparing...", FMP_TEXT_COLS, 0);
    bool copy_phase =
        ((j->kind == FmpJobCopy || j->kind == FmpJobMove || j->kind == FmpJobTrash) &&
         j->phase == 1);
    uint64_t num, den;
    if(copy_phase) {
        num = j->done_bytes;
        den = j->total_bytes;
    } else {
        num = (uint64_t)j->done_files + j->skipped;
        den = j->total_files;
    }
    uint32_t pct = den ? (uint32_t)((num > den ? den : num) * 100ULL / den) : 0;
    snprintf(right, sizeof(right), "%lu%%", (unsigned long)pct);
    fmp_d_header(c, title, right);
    fmp_d_bar(c, 2, 31, 122, 10, num, den);
    if(copy_phase) {
        char a[16], b[16];
        fmp_human_size(j->done_bytes, a, sizeof(a));
        fmp_human_size(j->total_bytes, b, sizeof(b));
        snprintf(line, sizeof(line), "%s / %s", a, b);
        fmp_d_fit(c, FMP_TEXT_X, 45, line, FMP_TEXT_COLS, 0);
    } else {
        snprintf(
            line,
            sizeof(line),
            "%lu of %lu files done",
            (unsigned long)j->done_files,
            (unsigned long)j->total_files);
        fmp_d_fit(c, FMP_TEXT_X, 45, line, FMP_TEXT_COLS, 0);
    }
}

static void fmp_draw_conflict(FmpApp* app, Canvas* c) {
    FmpJob* j = &app->job;
    /* The title describes what is already there, i.e. the destination item.
     * The five options sit on rows 22..60 (8-px pitch, highlight bars full
     * width from row 21), and every label starts at x = 2 and is fitted to
     * 20 columns. The last bar ends on row 61; rows 62..63 stay blank. */
    fmp_d_header(c, j->pending_dst_dir ? "Folder Exists" : "File Exists", NULL);
    {
        char name[26];
        fmp_fit_text(fmp_basename(j->pending_dst), name, FMP_TEXT_COLS, 0);
        fmp_d_text(c, FMP_TEXT_X, 11, name);
    }
    const char* replace_label = j->pending_replace_ok ? "Replace Existing..." :
                                                        "Replace Not Allowed";
    const char* OPTS[5] = {
        "Keep Both (new name)",
        "Skip This Item",
        replace_label,
        "Cancel Operation",
        NULL,
    };
    for(uint8_t i = 0; i < 5; i++) {
        int y = 22 + i * 8;
        bool hot = (i == app->conflict_index);
        fmp_d_row_bg(c, y - 1, hot, 128);
        if(i < 4) {
            fmp_d_text(c, FMP_TEXT_X, y, OPTS[i]);
        } else {
            char t[32];
            snprintf(t, sizeof(t), "[%c] Apply to All", app->conflict_apply_all ? 'x' : ' ');
            fmp_d_text(c, FMP_TEXT_X, y, t);
        }
        canvas_set_color(c, ColorBlack);
    }
}

/* Receive from Phone: waiting, progress, result. */
/* Fixed body copy of the phone screen. It is drawn at x = 2, so every line
 * must be at most 20 characters (ends at column 120); tests/test_share.c
 * checks it. */
enum {
    FmpSendWaiting = 0, /* "Waiting for phone..."   */
    FmpSendOpenPage, /* "1. Open phone page"     */
    FmpSendConnect, /* "2. Connect to FMPro"    */
    FmpSendPin, /* "3. Enter PIN shown"     */
    FmpSendPick, /* "4. Pick files, Send"    */
    FmpSendNearby, /* "Keep phone nearby"      */
    FmpSendReceived, /* "Phone sent and"         */
    FmpSendVerified, /* "verified every file."   */
    FmpSendUnchanged, /* "Nothing was saved."     */
    FmpSendLineCount
};
#ifdef FMP_HOST_TEST
const char* const fmp_send_text_lines[FmpSendLineCount + 1] = {
#else
static const char* const fmp_send_text_lines[FmpSendLineCount + 1] = {
#endif
    "Waiting for phone...",
    "1. Open phone page",
    "2. Connect to FMPro",
    "3. Enter PIN shown",
    "4. Pick files, Send",
    "Keep phone nearby",
    "Phone sent and",
    "verified every file.",
    "Nothing was saved.",
    NULL, /* end marker for tests/test_share.c */
};

static void fmp_draw_send(FmpApp* app, Canvas* c) {
    FmpShare* s = &app->share;
    const char* title = "Receive from Phone";
    char right[12];
    right[0] = 0;
    bool receiving = s->phase == FmpShareData || s->phase == FmpShareReply;
    if(receiving) {
        title = "Receiving...";
        if(s->file_count > 1) {
            snprintf(
                right,
                sizeof(right),
                "%u/%u",
                (unsigned)(s->file_index + 1),
                (unsigned)s->file_count);
        }
    } else if(s->phase == FmpShareDone) {
        title = "Saved!";
    } else if(s->phase == FmpShareCancelled) {
        title = "Cancelled";
    } else if(s->phase == FmpShareError) {
        title = "Receive Failed";
    }
    fmp_d_header(c, title, right[0] ? right : NULL);

    char a[16], b[16], line[48];
    if(s->phase == FmpShareWaitInfo) {
        /* Five hint lines on an 8-pixel pitch: rows 10..53, so the lower
         * body (rows 54..63) stays empty in this state. */
        static const uint8_t wait_y[5] = {10, 19, 28, 37, 46};
        for(uint8_t i = 0; i < 5; i++)
            fmp_d_text(c, 2, wait_y[i], fmp_send_text_lines[i]);
    } else if(receiving) {
        fmp_d_fit(c, FMP_TEXT_X, 12, fmp_share_current_name(app), FMP_TEXT_COLS, 0);
        fmp_d_bar(c, FMP_TEXT_X, 23, 122, 8, s->received, s->file_size);
        fmp_human_size(s->received, a, sizeof(a));
        fmp_human_size(s->file_size, b, sizeof(b));
        snprintf(line, sizeof(line), "%s / %s", a, b);
        fmp_d_fit(c, FMP_TEXT_X, 35, line, FMP_TEXT_COLS, 0);
        fmp_d_text(c, FMP_TEXT_X, 45, fmp_send_text_lines[FmpSendNearby]);
    } else if(s->phase == FmpShareDone) {
        fmp_d_text(c, FMP_TEXT_X, 13, fmp_send_text_lines[FmpSendReceived]);
        fmp_d_text(c, FMP_TEXT_X, 22, fmp_send_text_lines[FmpSendVerified]);
        snprintf(line, sizeof(line), "%u file(s) saved.", (unsigned)s->saved_count);
        fmp_d_fit(c, FMP_TEXT_X, 35, line, FMP_TEXT_COLS, 0);
    } else if(s->phase == FmpShareCancelled || s->phase == FmpShareError) {
        fmp_d_fit(
            c,
            FMP_TEXT_X,
            16,
            s->error[0] ? s->error :
                          (s->phase == FmpShareCancelled ? "Cancelled" : "Unknown error"),
            FMP_TEXT_COLS,
            0);
        if(s->phase == FmpShareError)
            fmp_d_text(c, FMP_TEXT_X, 28, fmp_send_text_lines[FmpSendUnchanged]);
    }
}

void fmp_ui_draw(FmpApp* app, Canvas* canvas) {
    canvas_set_color(canvas, ColorBlack);
    canvas_clear(canvas);
    if(!app) return;
    switch(app->screen) {
    case FmpScreenMenu:
        fmp_draw_menu(app, canvas);
        break;
    case FmpScreenBrowse:
        fmp_draw_browse(app, canvas);
        break;
    case FmpScreenActionMenu:
        fmp_draw_action_menu(app, canvas);
        break;
    case FmpScreenConfirm:
        fmp_draw_confirm(app, canvas);
        break;
    case FmpScreenMessage:
        fmp_draw_message(app, canvas);
        break;
    case FmpScreenQuick:
        fmp_draw_quick(app, canvas);
        break;
    case FmpScreenSearch:
        fmp_draw_search(app, canvas);
        break;
    case FmpScreenResults:
        fmp_draw_results(app, canvas);
        break;
    case FmpScreenStorage:
        fmp_draw_storage(app, canvas);
        break;
    case FmpScreenStorageFolders:
        fmp_draw_storage_folders(app, canvas);
        break;
    case FmpScreenStorageExts:
        fmp_draw_storage_exts(app, canvas);
        break;
    case FmpScreenLargest:
        fmp_draw_largest(app, canvas);
        break;
    case FmpScreenDupStats:
        fmp_draw_dup_stats(app, canvas);
        break;
    case FmpScreenDupGroup:
        fmp_draw_dup_group(app, canvas);
        break;
    case FmpScreenRecycle:
        fmp_draw_recycle(app, canvas);
        break;
    case FmpScreenInfo:
        fmp_draw_info(app, canvas);
        break;
    case FmpScreenText:
        fmp_draw_text(app, canvas);
        break;
    case FmpScreenEditor:
        fmp_draw_editor(app, canvas);
        break;
    case FmpScreenHex:
        fmp_draw_hex(app, canvas);
        break;
    case FmpScreenFavorites:
        fmp_draw_favorites(app, canvas);
        break;
    case FmpScreenRecent:
        fmp_draw_recent(app, canvas);
        break;
    case FmpScreenHistory:
        fmp_draw_history(app, canvas);
        break;
    case FmpScreenSettings:
        fmp_draw_settings(app, canvas);
        break;
    case FmpScreenAbout:
        fmp_draw_about(app, canvas);
        break;
    case FmpScreenProgress:
        fmp_draw_progress(app, canvas);
        break;
    case FmpScreenConflict:
        fmp_draw_conflict(app, canvas);
        break;
    case FmpScreenSend:
        fmp_draw_send(app, canvas);
        break;
    default:
        break;
    }
    canvas_set_color(canvas, ColorBlack);
    (void)fmp_slen;
    (void)fmp_d_fit_center;
    (void)fmp_action_label;
    (void)fmp_storage_row_text;
}
