#pragma once

#include <furi.h>

#include <storage/storage.h>
#include <flipper_format/flipper_format.h>

/** Read the path of the next file. False at the end of the playlist or on a read error. */
bool playlist_read_item(FlipperFormat* format, FuriString* path);

/** Copy the start of a .sub file, with everything up to its data, to head: a format made with
 *  flipper_format_string_alloc. False if it can't be read. */
bool playlist_read_head(Storage* storage, const char* path, FlipperFormat* head, size_t* file_size);

/** The number of files in the playlist, negative if it can't be read. */
int playlist_count_playlist_items(Storage* storage, const char* file_path);
