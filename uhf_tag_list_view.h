#pragma once

#include <gui/view.h>
#include "uhf_tag_list.h"

// Live list of the tags found by a multi-read, with a Save All button in the corner.
// A Submenu can't be used here: it ignores the Right key.

typedef enum {
    UHFTagListViewEventSelect, // OK on the highlighted tag
    UHFTagListViewEventSave, // Right, only sent when the list has tags
} UHFTagListViewEvent;

/** index is the highlighted tag's position in the tag list. */
typedef void (*UHFTagListViewCallback)(UHFTagListViewEvent event, size_t index, void* ctx);

typedef struct UHFTagListView UHFTagListView;

/** The tag list must outlive the view. */
UHFTagListView* uhf_tag_list_view_alloc(UHFTagList* tag_list);
void uhf_tag_list_view_free(UHFTagListView* list_view);
View* uhf_tag_list_view_get_view(UHFTagListView* list_view);
void uhf_tag_list_view_set_callback(
    UHFTagListView* list_view,
    UHFTagListViewCallback callback,
    void* ctx);

/** Show how many tags have had all of their banks read. */
void uhf_tag_list_view_set_show_progress(UHFTagListView* list_view, bool show_progress);

/** Move the highlight back to the first tag. */
void uhf_tag_list_view_reset(UHFTagListView* list_view);

/** Redraw with the tag list's current contents. */
void uhf_tag_list_view_refresh(UHFTagListView* list_view);
