#include "layout_choice.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

struct LayoutChoice {
    LayoutFolder* layout_folder;

    char in_use[LAYOUT_FOLDER_NAME_SIZE];
    char tried[LAYOUT_FOLDER_NAME_SIZE];
    char nearest[LAYOUT_FOLDER_NAME_SIZE];
};

/* Above zero where name stands past other. */
typedef int (*LayoutChoiceOrder)(const char* name, const char* other);

static int layout_choice_ascending(const char* name, const char* other) {
    return strcmp(name, other);
}

static int layout_choice_descending(const char* name, const char* other) {
    return strcmp(other, name);
}

/* A pass per name keeps three names in memory however many files there are, and the folder is
 * closed before a read, since an open one holds its next opener (storage_external_api.c:351).
 * An empty tried stands before every name in either order.
 * A name opening with a dot is macOS's: it keeps a file's metadata in a `._` file beside it
 * (ditto(1), --rsrc). */
static bool layout_choice_nearest_past(LayoutChoice* layout_choice, LayoutChoiceOrder order) {
    bool found = false;

    layout_folder_open(layout_choice->layout_folder);

    const char* name = NULL;

    while((name = layout_folder_next(layout_choice->layout_folder)) != NULL) {
        bool candidate = name[0] != '.' && strlen(name) < LAYOUT_FOLDER_NAME_SIZE;
        bool past = layout_choice->tried[0] == '\0' || order(name, layout_choice->tried) > 0;
        bool nearer = past && (!found || order(name, layout_choice->nearest) < 0);

        if(candidate && nearer) {
            strcpy(layout_choice->nearest, name);
            found = true;
        }
    }

    layout_folder_close(layout_choice->layout_folder);

    return found;
}

/* The kept file, read last, must not hide a mistake of a file before it by name. */
static void layout_choice_note(
    const LayoutChoice* layout_choice,
    const Layout* layout,
    const LayoutRejection* rejection,
    LayoutNotice* notice) {
    if(rejection->reason == LayoutRejectionReasonNone) {
        return;
    }

    if(layout_notice_names_file(notice) && strcmp(notice->file, layout_choice->nearest) < 0) {
        return;
    }

    strcpy(notice->file, layout_choice->nearest);
    notice->loaded = layout != NULL;
    notice->rejection = *rejection;
}

static const Layout* layout_choice_read_nearest(
    LayoutChoice* layout_choice,
    const Layout* answer,
    LayoutNotice* notice) {
    LayoutRejection rejection;
    const Layout* layout =
        layout_folder_read(layout_choice->layout_folder, layout_choice->nearest, &rejection);
    layout_choice_note(layout_choice, layout, &rejection, notice);

    if(layout == NULL) {
        return answer;
    }

    strcpy(layout_choice->in_use, layout_choice->nearest);

    return layout;
}

/* A NULL end reads to the last name in the order; the end is never read itself. */
static const Layout* layout_choice_read_until(
    LayoutChoice* layout_choice,
    LayoutChoiceOrder order,
    const char* end) {
    LayoutRejection rejection;

    while(layout_choice_nearest_past(layout_choice, order) &&
          (end == NULL || order(layout_choice->nearest, end) < 0)) {
        const Layout* layout =
            layout_folder_read(layout_choice->layout_folder, layout_choice->nearest, &rejection);

        if(layout != NULL) {
            strcpy(layout_choice->in_use, layout_choice->nearest);

            return layout;
        }

        strcpy(layout_choice->tried, layout_choice->nearest);
    }

    return NULL;
}

/* The names wrap from the last in the order to the first, up to the one in use; from the
 * fallback, whose name is empty, the first pass has read them all. */
static const Layout*
    layout_choice_past_in_use(LayoutChoice* layout_choice, LayoutChoiceOrder order) {
    strcpy(layout_choice->tried, layout_choice->in_use);

    const Layout* layout = layout_choice_read_until(layout_choice, order, NULL);

    if(layout != NULL || layout_choice->in_use[0] == '\0') {
        return layout;
    }

    layout_choice->tried[0] = '\0';

    return layout_choice_read_until(layout_choice, order, layout_choice->in_use);
}

LayoutChoice* layout_choice_alloc(LayoutFolder* layout_folder) {
    LayoutChoice* layout_choice = malloc(sizeof(LayoutChoice));
    layout_choice->layout_folder = layout_folder;
    layout_choice->in_use[0] = '\0';
    layout_choice->tried[0] = '\0';
    layout_choice->nearest[0] = '\0';

    return layout_choice;
}

void layout_choice_free(LayoutChoice* layout_choice) {
    free(layout_choice);
}

/* Downward, since a layout lives until the read after the next layout's: the first by name that
 * gives one, read last, stands. The kept file is read after the pass, so where it gives no layout
 * the first by name still stands; a kept name the pass does not meet is not read, since a missing
 * file would bring a notice. */
const Layout* layout_choice_first(
    LayoutChoice* layout_choice,
    const char* kept,
    const Layout* fallback,
    LayoutNotice* notice) {
    layout_choice->tried[0] = '\0';
    layout_choice->in_use[0] = '\0';
    notice->file[0] = '\0';

    const Layout* answer = fallback;
    bool kept_listed = false;

    while(layout_choice_nearest_past(layout_choice, layout_choice_descending)) {
        if(strcmp(layout_choice->nearest, kept) == 0) {
            kept_listed = true;
        } else {
            answer = layout_choice_read_nearest(layout_choice, answer, notice);
        }

        strcpy(layout_choice->tried, layout_choice->nearest);
    }

    if(kept_listed) {
        strcpy(layout_choice->nearest, kept);
        answer = layout_choice_read_nearest(layout_choice, answer, notice);
    }

    return answer;
}

const char* layout_choice_in_use(const LayoutChoice* layout_choice) {
    return layout_choice->in_use;
}

const Layout* layout_choice_next(LayoutChoice* layout_choice, Action action) {
    switch(action) {
    case ActionNextLayout:
        return layout_choice_past_in_use(layout_choice, layout_choice_ascending);
    case ActionPreviousLayout:
        return layout_choice_past_in_use(layout_choice, layout_choice_descending);
    case ActionNone:
    case ActionSend:
    case ActionVoiceStart:
    case ActionVoiceStop:
    case ActionExit:
    case ActionGiveUp:
    case ActionStartOver:
        break;
    }

    return NULL;
}
