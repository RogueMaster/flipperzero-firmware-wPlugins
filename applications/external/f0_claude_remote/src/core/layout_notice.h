#pragma once

#include <stdbool.h>

#include "layout_folder_name.h"
#include "layout_rejection.h"

/* An empty name tells of no file. */
typedef struct {
    char file[LAYOUT_FOLDER_NAME_SIZE];
    bool loaded;
    LayoutRejection rejection;
} LayoutNotice;

bool layout_notice_names_file(const LayoutNotice* notice);
