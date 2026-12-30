#pragma once
#define STUDY_ASSET_HOST 1
#include <stdbool.h>
typedef struct {
    int unused;
} Storage;
typedef struct {
    int unused;
} File;
#define RECORD_STORAGE            0
#define RECORD_GUI                0
#define FSAM_READ                 0
#define FSOM_OPEN_EXISTING        0
#define FSAM_WRITE                0
#define FSOM_CREATE_ALWAYS        0
#define storage_file_alloc(...)   ((File*)0)
#define storage_file_open(...)    (false)
#define storage_file_read(...)    (0)
#define storage_file_write(...)   (0)
#define storage_file_close(...)   ((void)0)
#define storage_file_free(...)    ((void)0)
#define storage_common_mkdir(...) ((void)0)
