#include "app_clock.h"
#include "input_router.h"

#define BUTTON_THROTTLE_MS 200

static uint32_t last_button_press_tick;
static uint32_t accepted_button_mask;
static bool has_button_press;

void input_router_reset(void) {
    last_button_press_tick = 0;
    accepted_button_mask = 0;
    has_button_press = false;
}

bool input_router_filter(const InputEvent* event, uint32_t now) {
    if (event->key >= InputKeyMAX) return false;

    InputType type = event->type;
    if (type != InputTypePress && type != InputTypeRelease && type != InputTypeRepeat) {
        return false;
    }

    uint32_t button_bit = 1u << event->key;

    if (type == InputTypePress) {
        accepted_button_mask &= ~button_bit;

        if (has_button_press &&
            (now - last_button_press_tick) < app_clock_ms_to_ticks(BUTTON_THROTTLE_MS)) {
            return false;
        }

        last_button_press_tick = now;
        has_button_press = true;
        accepted_button_mask |= button_bit;
        return true;
    }

    // Ignore releases and repeats for presses that were throttled out.
    if ((accepted_button_mask & button_bit) == 0) return false;

    if (type == InputTypeRelease) accepted_button_mask &= ~button_bit;
    return true;
}
