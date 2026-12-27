// The app's two pictures, the logo and Chirpy, behind pointers: in the app they are its
// own assets, in a plugin (which has none) the app's, handed over at load.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <gui/icon.h>

extern const Icon* mt_icon_logo;
extern const Icon* mt_icon_chirpy;
// A smaller Chirpy, whole (the home screen's); the app's only, not handed to plugins.
extern const Icon* mt_icon_chirpy_small;

// Chirpy's parts (tools/gen_chirpy.py), for his animation (mt_chirpy_parts.h says where
// they go): his body with each face, his hands, his antenna.
typedef enum {
    MtChirpyPartBody, // the faces follow, in MtChirpyFace's order
    MtChirpyPartHandLeft = MtChirpyPartBody + 6,
    MtChirpyPartHandRight,
    MtChirpyPartAntenna,
    MtChirpyPartCount,
} MtChirpyPart;

extern const Icon* mt_icon_chirpy_parts[MtChirpyPartCount];
