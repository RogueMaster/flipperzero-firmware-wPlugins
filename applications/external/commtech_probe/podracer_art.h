/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
/* Frame table of the opening splash, generated together with files/splash.bin. Used by pod_decode.h. */
#pragma once
#include <stdint.h>
#define POD_FPS   8
#define POD_STEPS 72
static const uint16_t pod_offsets[POD_STEPS + 1] = {
    0,     818,   981,   1151,  1312,  1472,  1639,  1820,  1999,  2195,  2396,  2596,  2800,
    3222,  3654,  4051,  4462,  4652,  4834,  5201,  5400,  5592,  5765,  5953,  6143,  6344,
    6525,  6721,  6933,  7162,  7375,  7616,  7845,  8058,  8288,  8919,  9305,  9726,  10139,
    10323, 10492, 10651, 10808, 10966, 11122, 11398, 11693, 12031, 12362, 12633, 12999, 13363,
    13695, 13871, 13871, 13871, 13871, 13871, 13939, 13939, 13939, 13939, 13939, 13939, 13939,
    13939, 13939, 13939, 13939, 13939, 13939, 13939, 13939};
static const uint8_t pod_shift[] = {3, 7, 12, 17, 22, 27, 32};
#define POD_STREAM_SIZE \
    13939 /* pod_stream: files/splash.bin, loaded from the SD card for the splash only */
