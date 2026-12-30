#pragma once

#include "../ink/ink.h"

#ifdef __cplusplus
extern "C" {
#endif

// The app's screens as plain data and the one function that draws them. Nothing here knows the app,
// so every screen can also be drawn on a PC, with the renderer in the Ink repository.

#define MAGIC_TEXT_SIZE (40)
#define MAGIC_LIST_MAX  (8)
#define MAGIC_FORM_ROWS (3)
#define MAGIC_TEXT_ROW_H \
    (11) // the text screen's, tighter than a list's so that three fit over the keys

typedef enum {
    MagicScreenList, // rows to pick from
    MagicScreenCard, // asks for the card, message.head and message.line1 beside the picture
    MagicScreenMessage, // one verdict: a question or a result
    MagicScreenForm, // up to three rows about the file or the UID that is to be written
    MagicScreenProgress, // the work itself: counted once progress.total is known, else just busy
    MagicScreenKeySearch,
    MagicScreenText, // lines to scroll through
} MagicScreen;

typedef struct {
    const char* label;
    const char* value; // may be NULL
    InkGlyph glyph;
    uint8_t id; // what the view reports when the row is picked
} MagicListItem;

typedef enum {
    MagicFormRowNone,
    MagicFormRowFile, // text is a file name
    MagicFormRowFact, // text is the label, value is at the right
    MagicFormRowWarning, // text, and in value a second warning beside it
    MagicFormRowNote, // text
} MagicFormRowType;

typedef struct {
    MagicFormRowType type;
    char text[MAGIC_TEXT_SIZE];
    char value[MAGIC_TEXT_SIZE];
} MagicFormRow;

// The labels that are pointers aren't copied, so they must outlive the screen: use literals. One of a
// plugin is gone with that plugin, see nfc_magic_plugin_loader_load.
typedef struct {
    MagicScreen screen;
    const char* title;
    char info[MAGIC_TEXT_SIZE]; // a short fact at the right of the title

    // The keys that are drawn are the keys that work, and in a list OK, which picks the row. NULL leaves
    // one out.
    const char* left;
    const char* ok;
    const char* right;
    // Set this in place of the three above and hold_key has to be held; Left is then the way out.
    const char* hold_action;
    InputKey hold_key;
    InkHold hold;
    const char* footer; // a line in place of the keys

    uint32_t phase; // moves the busy bar

    struct {
        InkGlyph glyph;
        char head[MAGIC_TEXT_SIZE];
        char line1[MAGIC_TEXT_SIZE];
        char line2[MAGIC_TEXT_SIZE];
    } message;

    MagicFormRow form[MAGIC_FORM_ROWS];

    struct {
        MagicListItem items[MAGIC_LIST_MAX];
        uint16_t count;
        InkList position;
    } list;

    struct {
        uint16_t done;
        uint16_t total; // 0 until it is known
        const char* unit; // "blocks" or "pages"
    } progress;

    struct {
        uint8_t sector;
        bool reuse; // a key that was found is tried on the other sectors
        uint32_t key; // place in the list of keys
        uint32_t keys_listed;
        uint8_t keys_found;
        uint8_t sectors_read;
        uint8_t sectors_total;
    } search;

    struct {
        const char* lines; // each ends with a line feed, except maybe the last
        uint16_t count;
        InkList position;
    } text;
} MagicModel;

/** Rows of the list or the text that fit on the model's screen. */
uint8_t magic_draw_get_rows(const MagicModel* model);

/** Draws the whole screen. now_ms is furi_get_tick(), for the bar of a key that is held. */
void magic_draw(Canvas* canvas, const MagicModel* model, uint32_t now_ms);

void magic_model_set_message(
    MagicModel* model,
    InkGlyph glyph,
    const char* head,
    const char* line1,
    const char* line2);

/** value may be NULL. */
void magic_model_set_row(
    MagicModel* model,
    uint8_t row,
    MagicFormRowType type,
    const char* text,
    const char* value);

void magic_model_add_item(MagicModel* model, uint8_t id, const char* label, const char* value);

/** Puts the cursor on the item with this id, or leaves it on the first one. Call it last: how many rows
 *  fit depends on the keys and the footer. */
void magic_model_select_item(MagicModel* model, uint32_t id);

#ifdef __cplusplus
}
#endif
