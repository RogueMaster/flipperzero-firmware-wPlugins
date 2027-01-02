// StayLit shared definitions
#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>

// brightness sweep timing, in ms. holding an arrow steps the light one
// percent per step and the gap between steps gets shorter every step, so
// the sweep starts slow for fine control and picks up speed as it goes.
#define HOLD_THRESHOLD_MS 250 // a shorter press is a tap and only steps once
#define RAMP_START_MS     100 // first gap between sweep steps
#define RAMP_DEC_MS       8 // each step shortens the gap by this much
#define RAMP_FLOOR_MS     12 // the fastest the sweep gets

#define CENTER_HOLD_MS 250 // holding center this long hides the hint
#define BACK_HOLD_MS   500 // holding back this long starts the goodbye note
#define SLIDER_MS      1200 // how long the brightness slider stays up
#define REDRAW_MS      100 // redraw cadence while sweeping, keeps it from flicker
#define TIP_MS         2000 // how long the startup tip stays up
#define GOODBYE_MS     2000 // how long the goodbye note stays up
#define KEEPALIVE_MS   10000 // poke the service before its 30 second off timer fires

typedef struct {
    FuriMessageQueue* queue; // keys come in from the gui thread
    NotificationApp* notification;
    ViewPort* view_port;
    Gui* gui;

    bool on; // light is on
    uint8_t level; // brightness percent 1..100
    float saved_brightness; // the display setting we found on entry

    bool up_held; // arrow keys being held
    bool down_held;
    uint32_t ramp_next; // tick for the next sweep step
    uint32_t ramp_interval; // gap between sweep steps, shrinks every step
    uint32_t redraw_at; // screen redraws are held off until this tick

    bool ok_held; // center button being held
    uint32_t hold_start; // when center was pressed
    bool hold_done; // the center hold already flipped the hint
    bool hint_hidden; // holding center toggles the hint

    bool back_held; // back button being held
    uint32_t back_start; // when back was pressed

    bool leaving; // goodbye note is up, the app closes when it ends
    uint32_t goodbye_until; // when the goodbye note comes off
    uint32_t keepalive_at; // when to poke the service again

    uint32_t slider_until; // keep the brightness slider drawn until this tick
    bool slider_drawn; // the last frame had the slider
    uint32_t tip_until; // keep the startup tip drawn until this tick
    bool tip_drawn; // the last frame had the tip
} StayLit;

// stay_lit_light.c, the backlight and the notification service
void stay_lit_backlight_remember(StayLit* app);
void stay_lit_backlight_lock(StayLit* app);
void stay_lit_backlight_unlock(StayLit* app);
void stay_lit_backlight_set(StayLit* app, uint8_t level);
void stay_lit_backlight_off(StayLit* app);
void stay_lit_backlight_restore(StayLit* app);

// stay_lit_draw.c, the screen
void stay_lit_draw(Canvas* canvas, void* ctx);
