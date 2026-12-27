#include "layout_folder_fake.h"

#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

struct LayoutFolder {
    const LayoutFolderFakeFile* files;
    size_t count;

    bool listing;
    size_t next;
    char* name;

    char** read_names;
    size_t read_count;
};

/* Each name is a copy freed at the next call, so the sanitizers stop a choice that kept one. */
static void layout_folder_fake_drop_name(LayoutFolder* layout_folder) {
    free(layout_folder->name);
    layout_folder->name = NULL;
}

LayoutFolder* layout_folder_fake_alloc(const LayoutFolderFakeFile* files, size_t count) {
    LayoutFolder* layout_folder = malloc(sizeof(LayoutFolder));
    assert(layout_folder);
    layout_folder->files = files;
    layout_folder->count = count;
    layout_folder->listing = false;
    layout_folder->next = 0;
    layout_folder->name = NULL;
    layout_folder->read_names = NULL;
    layout_folder->read_count = 0;

    return layout_folder;
}

void layout_folder_fake_free(LayoutFolder* layout_folder) {
    assert(!layout_folder->listing);

    for(size_t i = 0; i < layout_folder->read_count; i++) {
        free(layout_folder->read_names[i]);
    }

    free(layout_folder->read_names);
    free(layout_folder);
}

size_t layout_folder_fake_read_count(const LayoutFolder* layout_folder) {
    return layout_folder->read_count;
}

const char* layout_folder_fake_read_name(const LayoutFolder* layout_folder, size_t index) {
    assert(index < layout_folder->read_count);

    return layout_folder->read_names[index];
}

void layout_folder_open(LayoutFolder* layout_folder) {
    assert(!layout_folder->listing);
    layout_folder->listing = true;
    layout_folder->next = 0;
}

void layout_folder_close(LayoutFolder* layout_folder) {
    assert(layout_folder->listing);
    layout_folder_fake_drop_name(layout_folder);
    layout_folder->listing = false;
}

const char* layout_folder_next(LayoutFolder* layout_folder) {
    assert(layout_folder->listing);
    layout_folder_fake_drop_name(layout_folder);

    if(layout_folder->next == layout_folder->count) {
        return NULL;
    }

    layout_folder->name = strdup(layout_folder->files[layout_folder->next].name);
    assert(layout_folder->name);
    layout_folder->next++;

    return layout_folder->name;
}

const Layout*
    layout_folder_read(LayoutFolder* layout_folder, const char* name, LayoutRejection* rejection) {
    assert(!layout_folder->listing);

    char** read_names =
        realloc(layout_folder->read_names, (layout_folder->read_count + 1) * sizeof(char*));
    assert(read_names);
    layout_folder->read_names = read_names;
    read_names[layout_folder->read_count] = strdup(name);
    assert(read_names[layout_folder->read_count]);
    layout_folder->read_count++;

    for(size_t i = 0; i < layout_folder->count; i++) {
        const LayoutFolderFakeFile* file = &layout_folder->files[i];

        if(strcmp(file->name, name) == 0) {
            *rejection = file->rejection;

            return file->layout;
        }
    }

    assert(false);

    return NULL;
}
