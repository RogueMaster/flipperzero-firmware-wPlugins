// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_chirpy.h"
#include "mt_view_header.h"

#include "mt_chirpy_parts.h"
#include "mt_icons.h"

// The picture is the design repository's (tools/gen_chirpy.py) and has one frame. The
// animation moves it and draws beside it; it never changes the picture itself.

// He is taller than the room under the header, so he stands on the bottom edge with his
// antenna up through the header's line; the header gives way (see the clear box below).
#define MT_CHIRPY_HEIGHT 58
#define MT_CHIRPY_TOP    (64 - MT_CHIRPY_HEIGHT - 1)
// The antenna's tip, in the picture.
#define MT_CHIRPY_TIP_X  27
#define MT_CHIRPY_TIP_Y  1

// Unit vectors x64 for the waves: from a little above straight right, down to steeply
// below it (up is the header, down-right is where there is room).
static const int8_t mt_chirpy_wave[][2] = {
    {63, -11},
    {64, 0},
    {63, 11},
    {60, 22},
    {55, 32},
    {49, 41},
    {41, 49},
    {32, 55},
};
static const uint8_t mt_chirpy_radius[] = {5, 9, 13};

MtChirpyMood mt_chirpy_mood = MtChirpyContent;
const MtChirpyMood* mt_chirpy_mood_from = NULL;

// A little rain cloud beside his antenna, outlined and puffy, raining on his head.
static const char* const mt_chirpy_cloud[] = {
    "....###......",
    "..##...##.##.",
    ".#.......#..#",
    "#...........#",
    "#...........#",
    ".###########.",
};

static void mt_view_chirpy_cloud(Canvas* canvas, int32_t x, uint32_t frame) {
    int32_t cx = x + 29, cy = 0;
    for(int32_t r = 0; r < (int32_t)COUNT_OF(mt_chirpy_cloud); r++) {
        for(int32_t c = 0; mt_chirpy_cloud[r][c]; c++) {
            if(mt_chirpy_cloud[r][c] == '#') canvas_draw_dot(canvas, cx + c, cy + r);
        }
    }
    // three drops, two pixels long, falling in turn
    static const int8_t drops[3] = {2, 6, 10};
    for(uint8_t i = 0; i < 3; i++) {
        int32_t fall = (int32_t)((frame + i * 2) % 5) * 2;
        int32_t dy = cy + 7 + fall;
        canvas_draw_line(canvas, cx + drops[i], dy, cx + drops[i], dy + 1);
    }
}

// Chirpy put together for one frame: his parts where the frame puts them, his legs drawn
// from his hips to his feet.
static void mt_view_chirpy_frame(Canvas* canvas, int32_t x, int32_t y, const MtChirpyFrame* f) {
    const Icon* const* p = mt_icon_chirpy_parts;
    if(!p[MtChirpyPartBody]) { // a plugin given no parts: the one picture
        if(mt_icon_chirpy) canvas_draw_icon(canvas, x, y, mt_icon_chirpy);
        return;
    }
    int32_t by = y + f->body_y;
    canvas_draw_icon(
        canvas,
        x + MT_CHIRPY_ANTENNA_X + f->antenna_x,
        by + MT_CHIRPY_ANTENNA_Y + f->antenna_y,
        p[MtChirpyPartAntenna]);
    canvas_draw_icon(
        canvas, x + MT_CHIRPY_BODY_X, by + MT_CHIRPY_BODY_Y, p[MtChirpyPartBody + f->face]);
    canvas_draw_icon(
        canvas,
        x + MT_CHIRPY_HAND_LEFT_X + f->left_hand_x,
        by + MT_CHIRPY_HAND_LEFT_Y + f->left_hand_y,
        p[MtChirpyPartHandLeft]);
    canvas_draw_icon(
        canvas,
        x + MT_CHIRPY_HAND_RIGHT_X + f->right_hand_x,
        by + MT_CHIRPY_HAND_RIGHT_Y + f->right_hand_y,
        p[MtChirpyPartHandRight]);
    // legs two pixels wide, feet a line out from them
    int32_t hip_y = by + MT_CHIRPY_BODY_BOTTOM + 1;
    int32_t lx = x + MT_CHIRPY_HIP_LEFT, ly = y + MT_CHIRPY_FEET_Y + f->left_foot_y;
    int32_t lfx = lx + f->left_foot_x;
    int32_t rx = x + MT_CHIRPY_HIP_RIGHT, ry = y + MT_CHIRPY_FEET_Y + f->right_foot_y;
    int32_t rfx = rx + f->right_foot_x;
    for(int32_t d = 0; d < 2; d++) {
        canvas_draw_line(canvas, lx + d, hip_y, lfx + d, ly);
        canvas_draw_line(canvas, rx + d, hip_y, rfx + d, ry);
    }
    canvas_draw_line(canvas, x + MT_CHIRPY_FOOT_LEFT_X + f->left_foot_x, ly, lfx + 1, ly);
    canvas_draw_line(canvas, rfx, ry, x + MT_CHIRPY_FOOT_RIGHT_X + f->right_foot_x, ry);
}

void mt_view_chirpy_draw(Canvas* canvas, int32_t x, bool chirping) {
    uint32_t frame = furi_get_tick() / MT_CHIRPY_FRAME_MS;
    MtChirpyMood mood = mt_chirpy_mood_from ? *mt_chirpy_mood_from : mt_chirpy_mood;
    // Content: a slow bob, two frames up, two down. Excited: a hop every other frame.
    // Asleep and sulking: still.
    int32_t y = MT_CHIRPY_TOP;
    const MtChirpyFrame* anim;
    size_t count;
    switch(mood) {
    case MtChirpyExcited:
        anim = mt_chirpy_excited;
        count = COUNT_OF(mt_chirpy_excited);
        break;
    case MtChirpyAsleep:
        anim = mt_chirpy_asleep;
        count = COUNT_OF(mt_chirpy_asleep);
        break;
    case MtChirpySulking:
        anim = mt_chirpy_sulking;
        count = COUNT_OF(mt_chirpy_sulking);
        break;
    default:
        // content: idling, or walking in place while something is on the air
        anim = chirping ? mt_chirpy_walking : mt_chirpy_content;
        count = chirping ? COUNT_OF(mt_chirpy_walking) : COUNT_OF(mt_chirpy_content);
        break;
    }
    const MtChirpyFrame* f = &anim[frame % count];

    // His column is his alone: the header's line and its right-hand text stop short of it.
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, x - 2, 0, 128 - (x - 2), 64);
    canvas_set_color(canvas, ColorBlack);
    mt_view_chirpy_frame(canvas, x, y, f);

    if(mood == MtChirpyAsleep) {
        // z and Z drifting up from beside his head, one after the other.
        canvas_set_font(canvas, FontSecondary);
        uint32_t step = (frame / 2) % 6; // at the old pace: frames are quicker now
        canvas_draw_str(canvas, x + 34, 22 - (int32_t)step, "z");
        if(step >= 3) canvas_draw_str(canvas, x + 37, 14 - (int32_t)(step - 3), "Z");
        return; // asleep: no waves, whatever is on the air
    }
    if(mood == MtChirpySulking) mt_view_chirpy_cloud(canvas, x, frame);

    if(!chirping) return;
    // Waves leave the antenna's tip (where this frame has it) one after the other, then a
    // pause: 0, 1, 2, 3 of them.
    int32_t tip_x = x + MT_CHIRPY_TIP_X + f->antenna_x;
    int32_t tip_y = y + MT_CHIRPY_TIP_Y + f->antenna_y + f->body_y;
    uint8_t waves = (frame / 2) % 4;
    for(uint8_t w = 0; w < waves; w++) {
        for(size_t i = 0; i < COUNT_OF(mt_chirpy_wave); i++) {
            int32_t px = tip_x + (mt_chirpy_wave[i][0] * mt_chirpy_radius[w] + 32) / 64;
            int32_t py = tip_y + (mt_chirpy_wave[i][1] * mt_chirpy_radius[w] + 32) / 64;
            if(py >= 0 && px < 128) canvas_draw_dot(canvas, px, py);
        }
    }
}
