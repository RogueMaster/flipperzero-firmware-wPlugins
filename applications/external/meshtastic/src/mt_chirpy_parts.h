// Made by tools/gen_chirpy.py: where Chirpy's parts go, and his animations. Do not edit.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdint.h>

#define MT_CHIRPY_BODY_X       10
#define MT_CHIRPY_BODY_Y       12
#define MT_CHIRPY_BODY_BOTTOM  41
#define MT_CHIRPY_HAND_LEFT_X  0
#define MT_CHIRPY_HAND_LEFT_Y  16
#define MT_CHIRPY_HAND_RIGHT_X 33
#define MT_CHIRPY_HAND_RIGHT_Y 21
#define MT_CHIRPY_ANTENNA_X    22
#define MT_CHIRPY_ANTENNA_Y    0
#define MT_CHIRPY_HIP_LEFT     15
#define MT_CHIRPY_HIP_RIGHT    23
#define MT_CHIRPY_FEET_Y       57
#define MT_CHIRPY_FOOT_LEFT_X  8
#define MT_CHIRPY_FOOT_RIGHT_X 31

// One frame: the face, and how far each part is from where it stands (pixels; up is
// negative). A foot moves its leg's lower end; the hips go with the body.
typedef struct {
    uint8_t face; // MtChirpyFace
    int8_t body_y;
    int8_t left_hand_x, left_hand_y, right_hand_x, right_hand_y;
    int8_t left_foot_x, left_foot_y, right_foot_x, right_foot_y;
    int8_t antenna_x, antenna_y;
} MtChirpyFrame;

typedef enum {
    MtChirpyFaceStand,
    MtChirpyFaceBlink,
    MtChirpyFaceHappy,
    MtChirpyFaceDown,
    MtChirpyFaceLeft,
    MtChirpyFaceRight,
    MtChirpyFaceCount,
} MtChirpyFace;

static const MtChirpyFrame mt_chirpy_content[] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},   {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},   {0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0},
    {0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},   {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},   {0, 0, 0, 0, 1, -4, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 1, -9, 0, 0, 0, 0, 0, 0},  {0, 0, 0, 0, 3, -10, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, -10, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 3, -10, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, -10, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 1, -6, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},   {0, 0, 0, 0, 0, 0, 0, 0, 1, -2, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},   {0, 0, 0, 0, 0, 0, 0, 0, 1, -2, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},   {0, 0, 0, 0, 0, 0, 0, 0, 1, -2, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},   {4, 0, 0, 0, 0, 0, 0, 0, 0, 0, -1, 0},
    {4, 0, 0, 0, 0, 0, 0, 0, 0, 0, -1, 0},  {4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},   {5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0},
    {5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0},   {5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},   {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};

static const MtChirpyFrame mt_chirpy_excited[] = {
    {2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {2, -3, -1, -8, 1, -9, 1, -3, -1, -3, 0, 0},
    {2, -4, -1, -10, 1, -11, 1, -4, -1, -4, 0, -1},
    {2, -3, -1, -8, 1, -9, 1, -3, -1, -3, 0, 0},
    {2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, -6, 0, -7, 0, 0, 0, 0, -1, 0},
    {2, 0, 1, -7, -1, -6, 0, 0, 0, 0, 1, 0},
    {2, 0, 0, -6, 0, -7, 0, 0, 0, 0, -1, 0},
    {2, 0, 1, -7, -1, -6, 0, 0, 0, 0, 1, 0},
    {2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};

static const MtChirpyFrame mt_chirpy_asleep[] = {
    {1, 3, 1, 5, -1, 4, 0, 0, 0, 0, 2, 2},
    {1, 3, 1, 5, -1, 4, 0, 0, 0, 0, 2, 2},
    {1, 3, 1, 5, -1, 4, 0, 0, 0, 0, 2, 2},
    {1, 4, 1, 6, -1, 5, 0, 0, 0, 0, 2, 2},
    {1, 4, 1, 6, -1, 5, 0, 0, 0, 0, 2, 2},
    {1, 4, 1, 6, -1, 5, 0, 0, 0, 0, 2, 2},
    {1, 4, 1, 6, -1, 5, 0, 0, 0, 0, 2, 2},
    {1, 3, 1, 5, -1, 4, 0, 0, 0, 0, 2, 2},
};

static const MtChirpyFrame mt_chirpy_sulking[] = {
    {3, 1, 1, 5, -1, 4, 0, 0, 0, 0, 0, 0},
    {3, 1, 1, 5, -1, 4, 0, 0, 2, -1, 0, 0},
    {3, 1, 1, 5, -1, 4, 0, 0, 3, 0, 0, 0},
    {3, 1, 1, 5, -1, 4, 0, 0, 0, 0, 0, 0},
    {3, 1, 1, 5, -1, 4, 0, 0, 0, 0, 0, 0},
    {3, 1, 1, 5, -1, 4, 0, 0, 0, 0, 0, 0},
    {3, 1, 1, 5, -1, 4, 0, 0, 2, -1, 0, 0},
    {3, 1, 1, 5, -1, 4, 0, 0, 3, 0, 0, 0},
    {3, 1, 1, 5, -1, 4, 0, 0, 0, 0, 0, 0},
    {1, 1, 1, 5, -1, 4, 0, 0, 0, 0, 0, 0},
    {3, 1, 1, 5, -1, 4, 0, 0, 0, 0, 0, 0},
    {3, 1, 1, 5, -1, 4, 0, 0, 0, 0, 0, 0},
};

static const MtChirpyFrame mt_chirpy_walking[] = {
    {0, -1, 0, -3, 0, 3, 0, -3, 0, 0, 1, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, -1, 0, 3, 0, -3, 0, 0, 0, -3, -1, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, -1, 0, -3, 0, 3, 0, -3, 0, 0, 1, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, -1, 0, 3, 0, -3, 0, 0, 0, -3, -1, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};
