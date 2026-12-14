#pragma once

#include <furi.h>

// Convert a text playlist into a new .qpl in the current Quac folder.
bool playlist_convert_text(void* context, FuriString* source, FuriString* error);
