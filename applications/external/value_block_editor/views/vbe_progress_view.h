#pragma once

#include <gui/view.h>

/** "Apply card to the back" and then the reading progress. Back is left to the scene manager. */

typedef struct VbeProgressView VbeProgressView;

VbeProgressView* vbe_progress_view_alloc(void);
void vbe_progress_view_free(VbeProgressView* v);
View* vbe_progress_view_get_view(VbeProgressView* v);

/** Back to the waiting screen. `key_file` is the name shown on the progress screen. */
void vbe_progress_view_reset(VbeProgressView* v, const char* key_file);

void vbe_progress_view_set_progress(
    VbeProgressView* v,
    const char* uid,
    uint8_t sector,
    uint8_t keys_found);

/** "Apply the same card, UID X" while waiting for the card to write. */
void vbe_progress_view_set_tap(VbeProgressView* v, const char* uid);

/** Write progress: "Block i of n", the label, a bar and "Hold card still". */
void vbe_progress_view_set_write(
    VbeProgressView* v,
    uint8_t index,
    uint8_t total,
    bool verifying,
    const char* label);
