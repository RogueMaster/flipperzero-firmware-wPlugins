#pragma once

#include <storage/storage.h>
#include <toolbox/stream/stream.h>

/** Replace the file at path with data. Call playlist_save_recover first: this overwrites the .tmp
 *  copy. One good copy, old or new, is on the card at any moment: if this fails, it is in the file
 *  or next to it, with .tmp added to the name. False if the file isn't saved. */
bool playlist_save(Storage* storage, const char* path, Stream* data);

/** Finish a save that stopped halfway. Call before reading the file. False if that failed: the good
 *  copy stays next to the file, and the file must not be used. */
bool playlist_save_recover(Storage* storage, const char* path);
