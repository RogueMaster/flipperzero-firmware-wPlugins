/* Keys scene — read-only browser of the AES-128 key store.
 *
 * Keys come from two places: a key typed on the device ([OK Key] on a
 * locked meter's Data page, view_key_entry.c), which is appended to
 * keys.csv, and the file itself, edited on a computer:
 *
 *     /ext/apps_data/wmbuster/keys.csv
 *     # MAN,IDHEX,KEY32HEX
 *     TCH,00000001,000102030405060708090A0B0C0D0E0F
 *
 * The app reads this file at startup. This scene shows the entries
 * that are currently loaded so the user can verify their additions
 * landed correctly. */

#include "../app/wmbus_app_i.h"
#include "../app/key_store.h"
#include "../protocol/wmbus_manuf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KEYS_TEXT_CAP 1024

/* Allocated while the scene is open, so it costs no RAM the rest of the
 * time. The text box keeps a pointer to it until _exit resets the box. */
static char* s_keys_text;

/* With what the text box copies of it for the lines on screen. Measured with
 * 32 keys: 1168 bytes. */
#define KEYS_HEAP (KEYS_TEXT_CAP + 256)

typedef struct {
    char* out;
    size_t pos;
    size_t cap;
    size_t count;
} BuildCtx;

static void build_cb(uint16_t m, uint32_t id, const uint8_t key[16], void* ctx) {
    BuildCtx* b = ctx;
    if(b->pos >= b->cap) return;
    char mc[4];
    wmbus_manuf_decode(m, mc);
    /* Show the first 4 and last 2 bytes of the key as a fingerprint —
     * full key is sensitive, fingerprint lets the user confirm the
     * right value loaded without exposing the whole secret on screen. */
    int n = snprintf(
        b->out + b->pos,
        b->cap - b->pos,
        "%s %08lX\n  %02X%02X%02X%02X.."
        "%02X%02X\n",
        mc,
        (unsigned long)id,
        key[0],
        key[1],
        key[2],
        key[3],
        key[14],
        key[15]);
    if(n > 0) {
        b->pos += (size_t)n;
        b->count++;
    }
}

void wmbus_view_keys_enter(void* ctx) {
    WmbusApp* app = ctx;
    if(!wmbus_heap_make_room(app, WMBUS_RARE_VIEW_HEAP + KEYS_HEAP)) {
        wmbus_no_memory_show(app);
        return;
    }
    if(!s_keys_text) s_keys_text = malloc(KEYS_TEXT_CAP);
    BuildCtx b = {s_keys_text, 0, KEYS_TEXT_CAP, 0};
    s_keys_text[0] = 0;
    if(app->key_store) key_store_iter(app->key_store, build_cb, &b);

    wmbus_rare_view_open(app, WmbusViewDetail);
    if(b.count == 0) {
        snprintf(
            s_keys_text,
            KEYS_TEXT_CAP,
            "No keys loaded.\n\n"
            "Enter one: open a locked\n"
            "meter, Data page, OK Key.\n\n"
            "Or put keys.csv at:\n"
            "/ext/apps_data/wmbuster/keys.csv\n"
            "Format (one line each):\n"
            "MAN,IDHEX,KEY32HEX\n"
            "Restart the app after\n"
            "editing the file.");
    }
    text_box_set_font(app->text_box, TextBoxFontText);
    text_box_set_text(app->text_box, s_keys_text);
    view_dispatcher_switch_to_view(app->view_dispatcher, WmbusViewDetail);
}

bool wmbus_view_keys_event(void* ctx, SceneManagerEvent ev) {
    return wmbus_no_memory_event(ctx, ev);
}

void wmbus_view_keys_exit(void* ctx) {
    WmbusApp* app = ctx;
    if(app->rare_view == WmbusViewDetail) text_box_reset(app->text_box);
    free(s_keys_text);
    s_keys_text = NULL;
    wmbus_no_memory_hide(app);
}
