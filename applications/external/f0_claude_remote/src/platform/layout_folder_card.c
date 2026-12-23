#include "layout_folder_card.h"

#include <furi.h>
#include <storage/storage.h>

#include "../core/layout_reader.h"
#include "layout_source_file.h"

struct LayoutFolder {
    Storage* storage;

    File* directory;
    bool listing;
    char name[LAYOUT_FOLDER_NAME_SIZE];

    /* A read goes into the spare, so the layout in use stands while the next is tried. */
    LayoutReader* kept;
    LayoutReader* spare;
};

static const char* const layout_folder_card_path = APP_DATA_PATH("layout");

/* The readers are allocated for the folder's life, so one path runs whatever the card holds. */
LayoutFolder* layout_folder_card_alloc(void) {
    LayoutFolder* layout_folder = malloc(sizeof(LayoutFolder));
    layout_folder->storage = furi_record_open(RECORD_STORAGE);
    layout_folder->directory = storage_file_alloc(layout_folder->storage);
    layout_folder->listing = false;
    layout_folder->kept = layout_reader_alloc();
    layout_folder->spare = layout_reader_alloc();

    return layout_folder;
}

void layout_folder_card_free(LayoutFolder* layout_folder) {
    layout_reader_free(layout_folder->spare);
    layout_reader_free(layout_folder->kept);
    storage_file_free(layout_folder->directory);
    furi_record_close(RECORD_STORAGE);
    free(layout_folder);
}

void layout_folder_open(LayoutFolder* layout_folder) {
    layout_folder->listing = storage_dir_open(layout_folder->directory, layout_folder_card_path);
}

/* The folder is closed whatever the open answered (storage.h:219). */
void layout_folder_close(LayoutFolder* layout_folder) {
    storage_dir_close(layout_folder->directory);
    layout_folder->listing = false;
}

/* A listing hands a folder as it does a file, flagged in its FileInfo (storage.h:235-247). */
const char* layout_folder_next(LayoutFolder* layout_folder) {
    if(!layout_folder->listing) {
        return NULL;
    }

    FileInfo info;

    do {
        if(!storage_dir_read(
               layout_folder->directory, &info, layout_folder->name, LAYOUT_FOLDER_NAME_SIZE)) {
            return NULL;
        }
    } while(file_info_is_dir(&info));

    return layout_folder->name;
}

const Layout*
    layout_folder_read(LayoutFolder* layout_folder, const char* name, LayoutRejection* rejection) {
    FuriString* path = furi_string_alloc_printf("%s/%s", layout_folder_card_path, name);
    LayoutSource* source =
        layout_source_file_alloc(layout_folder->storage, furi_string_get_cstr(path));
    const Layout* layout = layout_reader_read(layout_folder->spare, source, rejection);
    layout_source_file_free(source);
    furi_string_free(path);

    if(layout != NULL) {
        LayoutReader* kept = layout_folder->kept;

        layout_folder->kept = layout_folder->spare;
        layout_folder->spare = kept;
    }

    return layout;
}
