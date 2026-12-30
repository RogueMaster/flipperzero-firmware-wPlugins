/* The gift browser: game cartridges, then a card reader per language, then its gifts, a tab per way they were given out.
 *
 *   <root>/<game>/<language>/<way>/<gift>.udsp     packs lying loose at any level are listed as "Other Gifts"
 *
 * Not thread-safe: the caller locks around every call. */
#pragma once
#include <gui/canvas.h>
#include <input/input.h>
#include <storage/storage.h>

typedef enum {
    DexStay,
    DexOpen,
    DexExit
} DexAction;

typedef struct Dex Dex;

Dex* dex_alloc(Storage* storage, const char* root);
void dex_free(Dex* dex);
void dex_draw(Canvas* canvas, Dex* dex, uint32_t tick);
/* DexOpen: a gift was chosen, see dex_path. DexExit: Back on the first page. */
DexAction dex_input(Dex* dex, const InputEvent* event);
/* The chosen gift's file, and the way it was given out. */
void dex_path(Dex* dex, FuriString* path);
const char* dex_way(Dex* dex);

/* The white-on-black bar at the top, and a line of text; what is too long for the width scrolls. */
void draw_title(Canvas* canvas, const char* title, uint32_t tick, bool arrows);
void draw_text(Canvas* canvas, int x, int y, int width, const char* text, uint32_t tick);
