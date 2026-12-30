#pragma once
/* Pinned ("favourite") meters: the set and the favourites.csv codec.
 * No furi includes, so the codec builds in the host tests. The SD file
 * I/O lives in favourites_file.c.
 *
 * favourites.csv: one `<MFR>,<ID hex>` per line, e.g. `ABC,12345678`.
 * `#` starts a comment; blank and malformed lines are ignored. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WMBUS_FAVOURITES_MAX 32 /* = WMBUS_MAX_METERS */

typedef struct {
    uint16_t m[WMBUS_FAVOURITES_MAX];
    uint32_t id[WMBUS_FAVOURITES_MAX];
    size_t n;
} WmbusFavourites;

void wmbus_favourites_clear(WmbusFavourites* f);
/* Its index in the set, or -1. */
int wmbus_favourites_find(const WmbusFavourites* f, uint16_t m, uint32_t id);
bool wmbus_favourites_contains(const WmbusFavourites* f, uint16_t m, uint32_t id);

/* Pin if not pinned, unpin if pinned. Returns false (and changes nothing)
 * only when pinning into a full set. */
bool wmbus_favourites_toggle(WmbusFavourites* f, uint16_t m, uint32_t id);

/* Write favourites.csv text into buf (NUL-terminated). Returns the length,
 * or 0 if buf is too small. */
size_t wmbus_favourites_format(const WmbusFavourites* f, char* buf, size_t n);

/* Add the entries of favourites.csv text to *f (duplicates and entries
 * past WMBUS_FAVOURITES_MAX are dropped). */
void wmbus_favourites_parse(const char* text, size_t len, WmbusFavourites* f);
