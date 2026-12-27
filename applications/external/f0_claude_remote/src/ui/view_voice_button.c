#include "view_voice_button.h"

#include <f0_claude_remote_icons.h>

#include "view_line.h"

static const int32_t view_voice_button_gap = 3;

/* OK's row is left empty, as its hint keeps the word, and Back's, as its hold starts no voice. */
static const Icon* const view_voice_button_arrows[ButtonMAX] = {
    [ButtonUp] = &I_up,
    [ButtonDown] = &I_down,
    [ButtonLeft] = &I_left,
    [ButtonRight] = &I_right,
};

void view_voice_button_draw_hint(
    Canvas* canvas,
    int32_t top,
    const ViewVoiceButtonHint* hint,
    Button button) {
    const Icon* arrow = view_voice_button_arrows[button];

    if(arrow == NULL) {
        view_line_draw_str(canvas, hint->ok_x, top, hint->ok_text);

        return;
    }

    view_line_draw_str(canvas, hint->x, top, hint->before);
    view_line_draw_mark(canvas, hint->arrow_x, top, arrow);

    if(hint->after != NULL) {
        view_line_draw_str(
            canvas,
            hint->arrow_x + icon_get_width(arrow) + view_voice_button_gap,
            top,
            hint->after);
    }
}
