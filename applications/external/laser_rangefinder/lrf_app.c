#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <expansion/expansion.h>
#include <notification/notification_messages.h>
#include <stdlib.h>
#include <math.h>
#include "lrf_config.h"
#include "services/lrf_settings.h"
#include "services/lrf_feedback.h"
#include "drivers/lrf_laser.h"
#include "views/lrf_menu.h"
#include "services/lrf_about_ndef.h"
#include "drivers/accel_i2c.h"
#include "views/lrf_ui.h"
#include "views/lrf_icons.h"
#include "measurement/tilt_math.h"

typedef enum {
    LrfViewMenu,
    LrfViewPage,
    LrfViewSettings,
    LrfViewPageWide
} LrfView;
typedef enum {
    LrfEventMeasure = 1,
    LrfEventAim,
    LrfEventPreview,
    LrfEventStop,
    LrfEventPointA,
    LrfEventPointB,
    LrfEventExit,
    LrfEventCalibrate,
    LrfEventAboutPrev,
    LrfEventAboutNext,
    LrfEventSettingPrevBase = 200,
    LrfEventSettingNextBase = 220,
    LrfEventOpenBase = 100,
} LrfEvent;

typedef struct {
    ViewDispatcher* dispatcher;
    View* menu;
    View* page;
    View* wide_page;
    View* settings;
    Gui* gui;
    NotificationApp* notification;
    Expansion* expansion;
    LrfLaser laser;
    AccelI2c accel;
    AbTracker tracker;
    uint32_t last_ui, preview_start;
    AbStream stream;
    uint8_t menu_count;
    LrfAboutNdef about_ndef;
    LrfUiModel state;
    LrfView current_view;
    LrfSettings preferences;
    bool settings_save_failed;
    float screen_gravity[3], shot_gravity[3], shot_angle;
    bool shot_moved, shot_flat, page_wide;
    bool cal_flat;
    uint8_t cal_edge;
    float cal_sum[3], cal_min[3], cal_max[3];
    uint8_t cal_count;
    bool calibrating, level_notified;
    uint8_t level_led;
    uint32_t cal_started, level_since;
    uint32_t requested, last_accel, last_angle, last_vibration;
} LrfApp;

/* 只有绘图使用View模型；硬件与菜单事件均由dispatcher应用线程串行处理。 */
static void publish(LrfApp* app) {
    bool wide = (app->state.page == LrfPageLevel && !app->state.level_flat) ||
                (app->state.page == LrfPageHeight &&
                 !(app->state.height.stage == HeightLevelShot ? app->state.level_flat :
                                                                app->state.height.flat_mode));
    bool rotated = app->page_wide != wide;
    app->page_wide = wide;
    View* views[2] = {app->page, app->wide_page};
    for(unsigned i = 0; i < 2; ++i) {
        LrfUiModel* model = view_get_model(views[i]);
        *model = app->state;
        view_commit_model(views[i], app->current_view == LrfViewPage && (i == (unsigned)wide));
    }
    if(rotated && app->current_view == LrfViewPage) {
        /* Distinct, fixed-orientation Views: never mutate the active View
         * orientation and never hide/re-enter the dispatcher through VIEW_NONE. */
        view_dispatcher_switch_to_view(app->dispatcher, wide ? LrfViewPageWide : LrfViewPage);
    }
}

static void stop_measure(LrfApp* app) {
    LrfUiModel* s = &app->state;
    bool active = s->busy || s->scan_enabled || s->aim;
    if(s->serial_ok && active) {
        zb_uart_stop(&app->laser.uart);
        zb_uart_aim(&app->laser.uart, false);
    }
    if(active && app->notification) {
        notification_message(app->notification, &sequence_reset_rgb);
    }
    s->busy = false;
    s->scan_enabled = false;
    app->stream = AbOff;
    s->height.stream = HeightOff;
    s->aim = false;
    s->result_stale = s->have_distance;
    s->status = "Stopped";
}

static ZbMeasureMode speed_to_measure_mode(LrfSpeed speed) {
    switch(speed) {
    case LrfSpeedSlow:
        return ZbMeasureSingleSlow;
    case LrfSpeedFast:
        return ZbMeasureSingleFast;
    default:
        return ZbMeasureSingleAuto;
    }
}

static bool is_transient_optical_error(uint16_t status) {
    return (status >= 0x0005 && status <= 0x0009) || status == 0x000F;
}

/* 单次和每秒扫描共用单次命令，始终只有一笔在途请求。 */
static void start_measure(LrfApp* app) {
    ZbFrame discarded;
    for(unsigned i = 0; i < 32 && zb_uart_poll(&app->laser.uart, &discarded); ++i) {
    }
    app->laser.uart.parser.used = 0;
    zb_uart_measure_mode(&app->laser.uart, speed_to_measure_mode(app->state.speed));
    app->requested = furi_get_tick();
    app->state.busy = true;
    app->state.result_stale = app->state.have_distance;
    app->state.aim = false;
    app->state.status = "Measuring";
    if(!app->state.scan_enabled) {
        notification_message(app->notification, &sequence_set_only_blue_255);
    }
}

/* Keep the laser module asleep outside range pages; UART ownership follows
 * the same lifetime as PWREN. Re-entering a range page repeats baud sync. */
static void suspend_laser(LrfApp* app) {
    lrf_laser_sleep(&app->laser);
    app->state.serial_ok = false;
    app->state.ready = false;
}

static void wake_laser(LrfApp* app) {
    uint32_t now = furi_get_tick();
    app->state.serial_ok = lrf_laser_wake(&app->laser, LRF_UART_BAUD, now);
    app->state.ready = false;
    app->requested = now;
    app->state.status = app->state.serial_ok ? "Starting" : "UART unavailable";
}

static void suspend_accel(LrfApp* app) {
    if(!accel_i2c_deinit(&app->accel)) {
        FURI_LOG_W("FlipperLRF", "Accelerometer power-down not confirmed");
    }
    app->state.accel_initialized = false;
    app->state.accel_valid = false;
    app->last_angle = 0;
    app->calibrating = false;
}

static void reset_ab(LrfApp* app) {
    stop_measure(app);
    app->stream = AbAuto;
    app->state.have_distance = false;
    app->state.status = "Ready";
    if(app->accel.gyro_enabled && ab_restart(&app->tracker, &app->state.ab, furi_get_tick()))
        return;
    app->state.accel_initialized = accel_i2c_init_gyro(&app->accel);
    app->state.who_am_i = app->accel.who_am_i;
    ab_reset(&app->tracker, &app->state.ab, furi_get_tick());
}

static void probe_accel(LrfApp* app) {
    app->state.accel_valid = false;
    app->state.accel_initialized = accel_i2c_init(&app->accel, LRF_ALLOW_SC7A20_CANDIDATE);
    app->state.who_am_i = app->accel.who_am_i;
    FURI_LOG_I(
        "FlipperLRF",
        "Accel probe: WHO_AM_I=0x%02X, initialized=%u",
        (unsigned)app->state.who_am_i,
        (unsigned)app->state.accel_initialized);
    app->state.status = app->state.accel_initialized ? "Waiting for tilt" : "Sensor not found";
    app->last_angle = 0;
}

static void height_snapshot(LrfApp* app) {
    memcpy(app->shot_gravity, app->screen_gravity, sizeof(app->shot_gravity));
    app->shot_angle = app->state.height_angle;
    app->shot_flat = tilt_is_flat(app->screen_gravity, false);
    app->shot_moved = false;
}

/* First shot defines the physical flat reference; subsequent shots retain it. */
static const char* height_gate(const LrfApp* app) {
    const LrfUiModel* s = &app->state;
    if(!s->accel_valid || furi_get_tick() - app->last_angle > furi_ms_to_ticks(300))
        return "Need fresh tilt";
    if(s->height.stage == HeightLevelShot)
        return NULL; /* User establishes the horizontal beam in either physical pose. */
    return isfinite(s->height_angle) && fabsf(s->height_angle) < 85 ? NULL : "Angle out of range";
}

static bool height_accept(LrfApp* app, uint32_t distance) {
    LrfUiModel* s = &app->state;
    HeightReading* h = &s->height;
    const char* error = height_gate(app);
    if(error || !distance || app->shot_moved) {
        s->status = error ? error : (app->shot_moved ? "Moved - retry" : "Zero range - retry");
        return false;
    }
    bool first = h->stage == HeightLevelShot;
    if(first) h->flat_mode = app->shot_flat;
    if(!height_record(h, distance, app->shot_angle, app->shot_gravity)) {
        s->status = "Invalid tilt - retry";
        return false;
    }
    if(first) {
        s->height_angle = tilt_relative_signed(h->baseline, app->screen_gravity, h->flat_mode);
        s->status = "Lift left; hold still";
    } else {
        s->status = "OK: measure again";
    }
    return true;
}

static void menu_commit(LrfApp* app, uint8_t slot) {
    LrfMenuModel* model = view_get_model(app->menu);
    model->slot = slot;
    model->count = app->menu_count;
    view_commit_model(app->menu, true);
}

/* 横屏为2x2宫格，竖屏为单列逐行列表（一行显示一个）。 */
static bool menu_input(InputEvent* event, void* context) {
    LrfApp* app = context;
    if(event->type == InputTypeLong && event->key == InputKeyBack) {
        view_dispatcher_send_custom_event(app->dispatcher, LrfEventExit);
        return true;
    }
    if(event->type != InputTypeShort) return true;
    if(event->key == InputKeyBack) return false;
    LrfMenuModel* model = view_get_model(app->menu);
    uint8_t slot = model->slot, count = model->count;
    view_commit_model(app->menu, false);
    if(event->key == InputKeyOk) {
        const LrfMenuItem* item = lrf_menu_item(slot, count);
        if(item) view_dispatcher_send_custom_event(app->dispatcher, LrfEventOpenBase + item->page);
        return true;
    }
    if(app->state.orient != LrfOrientHoriz) {
        if(event->key == InputKeyUp) {
            slot = (uint8_t)((slot + count - 1U) % count);
        } else if(event->key == InputKeyDown) {
            slot = (uint8_t)((slot + 1U) % count);
        } else {
            return true;
        }
        menu_commit(app, slot);
        return true;
    }
    uint8_t row = slot / 2, col = slot % 2, rows = (count + 1) / 2;
    if(event->key == InputKeyUp) {
        row = (row + rows - 1) % rows;
    } else if(event->key == InputKeyDown) {
        row = (row + 1) % rows;
    } else if(event->key == InputKeyLeft) {
        col = 0;
    } else if(event->key == InputKeyRight) {
        col = 1;
    } else {
        return true;
    }
    if(row * 2 + col >= count) col = 0;
    menu_commit(app, (uint8_t)(row * 2 + col));
    return true;
}

static void calibration_sample(LrfApp* app, const float g[3]) {
    if(!app->calibrating) return;
    float norm = hypotf(hypotf(g[0], g[1]), g[2]);
    if(norm < 0.5f || norm > 2.0f) {
        app->calibrating = false;
        app->state.status = "Bad sample - retry";
        lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackError);
        return;
    }
    for(unsigned i = 0; i < 3; ++i) {
        app->cal_sum[i] += g[i];
        app->cal_min[i] = fminf(app->cal_min[i], g[i]);
        app->cal_max[i] = fmaxf(app->cal_max[i], g[i]);
    }
    if(++app->cal_count < 40) return;
    app->calibrating = false;
    for(unsigned i = 0; i < 3; ++i) {
        if(app->cal_max[i] - app->cal_min[i] > 0.04f) {
            app->state.status = "Moved - hold OK again";
            lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackError);
            return;
        }
    }
    norm = hypotf(hypotf(app->cal_sum[0], app->cal_sum[1]), app->cal_sum[2]);
    float previous[3], previous_edges[4];
    memcpy(previous, app->preferences.reference, sizeof(previous));
    memcpy(previous_edges, app->preferences.edge_zero, sizeof(previous_edges));
    float mean[3];
    for(unsigned i = 0; i < 3; ++i)
        mean[i] = app->cal_sum[i] / norm;
    if(app->cal_flat) {
        if(!tilt_reference_valid(mean)) {
            app->state.status = "Pose changed - retry";
            lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackError);
            return;
        }
        memcpy(app->preferences.reference, mean, sizeof(mean));
        memset(app->preferences.edge_zero, 0, sizeof(app->preferences.edge_zero));
    } else {
        float corrected[3];
        tilt_rotate(app->preferences.reference, mean, corrected);
        unsigned axis = app->cal_edge / 2;
        unsigned edge = (fabsf(corrected[0]) > fabsf(corrected[1]) ? 0 : 2);
        edge += corrected[edge / 2] < 0;
        if(edge != app->cal_edge || fabsf(corrected[axis]) < 0.7f) {
            app->state.status = "Pose changed - retry";
            lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackError);
            return;
        }
        app->preferences.edge_zero[edge] = -tilt_edge_angle(corrected, axis == 0);
    }
    if(!lrf_settings_save(&app->preferences)) {
        memcpy(app->preferences.reference, previous, sizeof(previous));
        memcpy(app->preferences.edge_zero, previous_edges, sizeof(previous_edges));
        app->state.status = "Save failed - retry";
        lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackError);
        return;
    }
    app->state.status = "Saved";
    lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackSuccess);
}

static void level_feedback(LrfApp* app, uint32_t now) {
    LrfUiModel* s = &app->state;
    if(!app->calibrating && s->status && strcmp(s->status, "Saved") == 0 &&
       now - app->cal_started > furi_ms_to_ticks(4500))
        s->status = "Ready";
    bool height_first = s->page == LrfPageHeight && s->height.stage == HeightLevelShot;
    bool active = app->current_view == LrfViewPage && (s->page == LrfPageLevel || height_first) &&
                  s->accel_valid;
    bool centered = false;
    if(s->accel_valid) s->level_flat = tilt_is_flat(app->screen_gravity, s->level_flat);
    if(active) {
        /* The beam is always the left/right X axis. Do not swap axes at
         * 45 degrees: that made an upright protractor jump while lifting. */
        s->level_along_x = false;
        float g[3] = {s->accel.x_g, s->accel.y_g, s->accel.z_g};
        unsigned edge = s->level_along_x ? 0 : 2;
        edge += g[edge / 2] < 0;
        s->level_angle = -tilt_edge_angle(g, s->level_along_x) - app->preferences.edge_zero[edge];
        /* Height's first-stage marker follows beam pitch only, in both views.
         * Use that same angle for feedback instead of Level's two-axis bubble. */
        float error =
            height_first  ? fabsf(s->level_flat ? s->accel.pitch_deg : s->level_angle) :
            s->level_flat ? hypotf(s->accel.pitch_deg, atan2f(g[1], fabsf(g[2])) * 57.2957795f) :
                            fabsf(s->level_angle);
        float norm = hypotf(hypotf(g[0], g[1]), g[2]);
        centered = norm > 0.5f && norm < 2.0f &&
                   error <= (!height_first && s->level_centered ? 1.2f : 0.7f);
    }
    s->calibrating = app->calibrating;
    if(app->calibrating) centered = false;
    s->level_centered = centered;
    if(!centered) {
        app->level_since = 0;
        app->level_notified = false;
    } else {
        if(!app->level_since) app->level_since = now;
        if(!height_first && !app->level_notified &&
           now - app->level_since >= furi_ms_to_ticks(300)) {
            lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackLevel);
            app->level_notified = true;
        }
    }
    /* Colour follows the displayed centre state; only the tone is debounced. */
    bool aiming_height = s->page == LrfPageHeight && s->scan_enabled;
    uint8_t led = aiming_height && !height_first ? 3 : active ? (centered ? 2 : 1) : 0;
    if(led != app->level_led) {
        notification_message(
            app->notification,
            led == 3 ? &sequence_set_only_red_255 :
            led == 2 ? &sequence_set_only_green_255 :
                       (led == 1 ? &sequence_set_only_blue_255 : &sequence_reset_rgb));
        app->level_led = led;
    }
}

/* 原生设置列表处理左右键；设置回调只提交事件，不直接访问硬件。 */
static void settings_publish(LrfApp* app) {
    LrfSettingsModel* m = view_get_model(app->settings);
    m->values = app->preferences;
    m->save_failed = app->settings_save_failed;
    view_commit_model(app->settings, true);
}

static bool settings_input(InputEvent* event, void* context) {
    LrfApp* app = context;
    if(event->key == InputKeyBack && event->type == InputTypeLong) {
        view_dispatcher_send_custom_event(app->dispatcher, LrfEventExit);
        return true;
    }
    if(event->key == InputKeyBack && event->type == InputTypeShort) return false;
    if(event->type != InputTypeShort) return true;
    LrfSettingsModel* m = view_get_model(app->settings);
    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        m->selected =
            (m->selected + (event->key == InputKeyUp ? LrfSettingCount - 1 : 1)) % LrfSettingCount;
        view_commit_model(app->settings, true);
        return true;
    }
    uint8_t selected = m->selected;
    view_commit_model(app->settings, false);
    if(event->key == InputKeyLeft || event->key == InputKeyRight || event->key == InputKeyOk) {
        view_dispatcher_send_custom_event(
            app->dispatcher,
            (event->key == InputKeyLeft ? LrfEventSettingPrevBase : LrfEventSettingNextBase) +
                selected);
    }
    return true;
}

static void apply_orientation(LrfApp* app, LrfOrient orient) {
    if(orient == LrfOrientHoriz) orient = LrfOrientVert;
    app->state.orient = orient;
    ViewOrientation vo = ViewOrientationVertical;
    if(orient == LrfOrientVert)
        vo = ViewOrientationVertical;
    else if(orient == LrfOrientVertFlip)
        vo = ViewOrientationVerticalFlip;
    view_set_orientation(app->menu, vo);
    view_set_orientation(app->page, vo);
    view_set_orientation(
        app->wide_page,
        orient == LrfOrientVertFlip ? ViewOrientationHorizontalFlip : ViewOrientationHorizontal);
    view_set_orientation(app->settings, ViewOrientationVertical);
    app->page_wide = false;
}

static bool navigate_back(void* context) {
    LrfApp* app = context;
    stop_measure(app);
    app->calibrating = false;
    if(app->current_view == LrfViewPage && app->state.page == LrfPageHeight &&
       app->state.height.stage != HeightLevelShot) {
        app->state.height = (HeightReading){0};
        app->state.height_angle = 0;
        app->state.have_distance = false;
        app->state.status = "Lay flat; measure D";
        publish(app);
        return true;
    }
    app->state.height = (HeightReading){0};
    suspend_accel(app);
    suspend_laser(app);
    lrf_about_ndef_stop(&app->about_ndef, app->notification);
    if(app->current_view == LrfViewMenu) {
        view_dispatcher_stop(app->dispatcher);
    } else {
        app->current_view = LrfViewMenu;
        view_dispatcher_switch_to_view(app->dispatcher, LrfViewMenu);
    }
    return true;
}

static bool page_input(InputEvent* event, void* context) {
    LrfApp* app = context;
    /* 交给dispatcher的原生Back导航：停测后返回主菜单。 */
    if(event->key == InputKeyBack && event->type == InputTypeShort) return false;
    if(event->type == InputTypeLong && event->key == InputKeyBack) {
        view_dispatcher_send_custom_event(app->dispatcher, LrfEventExit);

    } else if(
        (app->state.page == LrfPageAB || app->state.page == LrfPageHeight) &&
        event->key != InputKeyOk) {
        /* The vertical view already rotates key events into screen coordinates. */
        if(event->key == InputKeyDown && event->type == InputTypePress)
            view_dispatcher_send_custom_event(app->dispatcher, LrfEventStop);
        if(event->type != InputTypeShort) return true;
        if(event->key == InputKeyUp)
            view_dispatcher_send_custom_event(app->dispatcher, LrfEventPreview);
        if(app->state.page == LrfPageHeight) return true;
        if(event->key == InputKeyLeft)
            view_dispatcher_send_custom_event(app->dispatcher, LrfEventPointA);
        if(event->key == InputKeyRight)
            view_dispatcher_send_custom_event(app->dispatcher, LrfEventPointB);
    } else if(app->state.page == LrfPageAbout) {
        if(event->type != InputTypeShort) return true;
        if(event->key == InputKeyRight)
            view_dispatcher_send_custom_event(app->dispatcher, LrfEventAboutNext);
        else if(event->key == InputKeyLeft || event->key == InputKeyUp)
            view_dispatcher_send_custom_event(app->dispatcher, LrfEventAboutPrev);
        return true;
    } else if(event->key == InputKeyOk && event->type == InputTypeShort) {
        view_dispatcher_send_custom_event(app->dispatcher, LrfEventMeasure);
    } else if(event->key == InputKeyOk && event->type == InputTypeLong) {
        view_dispatcher_send_custom_event(
            app->dispatcher, app->state.page == LrfPageLevel ? LrfEventCalibrate : LrfEventAim);
    }
    return true;
}

static bool custom_event(void* context, uint32_t event) {
    LrfApp* app = context;
    LrfUiModel* s = &app->state;
    if(app->current_view == LrfViewPage && s->page == LrfPageHeight &&
       (event == LrfEventMeasure || event == LrfEventStop || event == LrfEventPreview ||
        event == LrfEventAim)) {
        if(event == LrfEventStop || (event == LrfEventAim && s->height.stream != HeightOff)) {
            stop_measure(app);
        } else if(s->height.stream == HeightOff) {
            if(!s->serial_ok) wake_laser(app);
            if(!s->accel_valid) probe_accel(app);
            app->preview_start = furi_get_tick();
            s->height.stream = HeightArmed;
        } else if(
            event == LrfEventMeasure && s->height.stage != HeightLevelShot &&
            s->height.stream == HeightPreview) {
            const char* error = height_gate(app);
            if(error) {
                s->status = error;
                lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackError);
            } else {
                height_snapshot(app);
                height_trigger(&s->height, false, 0, true);
            }
        }
        publish(app);
        return true;
    }
    if(app->current_view == LrfViewPage && s->page == LrfPageAB) {
        bool preview = s->scan_enabled;
        bool aiming = s->ab.stage == AbAimA || s->ab.stage == AbAimB;
        if(event == LrfEventStop || (preview && event == LrfEventAim)) {
            stop_measure(app);
            publish(app);
            return true;
        }
        if(event == LrfEventPreview) {
            if(aiming && !preview && !s->busy && s->ready) {
                stop_measure(app);
                app->stream = AbAuto;
            }
            return true;
        }
        if(event == LrfEventPointA || event == LrfEventPointB) {
            if(!aiming || (s->busy && !preview)) return true;
            if(!ab_point_matches(s->ab.stage, event == LrfEventPointA)) {
                s->status = s->ab.stage == AbAimA ? "Need A" : "Need B";
                lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackError);
                publish(app);
                return true;
            }
            event = LrfEventMeasure;
        }
        if(preview && event == LrfEventMeasure) {
            if(app->stream != AbPreview) return true;
            app->stream = AbDrain;
            s->status = "...";
            publish(app);
            return true;
        }
    }
    if(event >= LrfEventOpenBase && event < LrfEventOpenBase + LrfPageCount) {
        uint32_t index = event - LrfEventOpenBase;
        stop_measure(app);
        suspend_accel(app);
        suspend_laser(app);
        if(index == LrfPageSetup) {
            settings_publish(app);
            app->current_view = LrfViewSettings;
            view_dispatcher_switch_to_view(app->dispatcher, LrfViewSettings);
        } else {
            s->page = (LrfPage)index;
            s->have_distance = false;
            s->result_stale = false;
            s->height = (HeightReading){0};
            s->about_page = 0;
            s->nfc_active = false;
            s->status = "Ready";
            if(lrf_page_uses_laser(s->page)) wake_laser(app);
            if(s->page == LrfPageAB)
                reset_ab(app);
            else if(lrf_page_uses_accel(s->page))
                probe_accel(app);
            if(s->page == LrfPageHeight) {
                app->preview_start = furi_get_tick();
                s->height.stream = HeightArmed;
            }
            app->current_view = LrfViewPage;
            publish(app);
            view_dispatcher_switch_to_view(
                app->dispatcher, app->page_wide ? LrfViewPageWide : LrfViewPage);
        }
    } else if(
        event == LrfEventCalibrate && app->current_view == LrfViewPage &&
        s->page == LrfPageLevel) {
        if(!s->accel_valid) {
            probe_accel(app);
            s->status = "Wait for data; hold OK";
        } else {
            stop_measure(app);
            app->cal_flat = s->level_flat;
            app->cal_edge = s->level_along_x ? 0 : 2;
            app->cal_edge += (s->level_along_x ? s->accel.x_g : s->accel.y_g) < 0;
            app->calibrating = true;
            app->cal_started = furi_get_tick();
            app->cal_count = 0;
            for(unsigned i = 0; i < 3; ++i) {
                app->cal_sum[i] = 0;
                app->cal_min[i] = 2;
                app->cal_max[i] = -2;
            }
            s->status = "Hold still...";
        }
        publish(app);
    } else if(event == LrfEventExit) {
        stop_measure(app);
        view_dispatcher_stop(app->dispatcher);
    } else if(event == LrfEventAboutPrev && s->page == LrfPageAbout) {
        if(s->about_page) {
            s->about_page = 0;
            s->nfc_active = false;
            lrf_about_ndef_stop(&app->about_ndef, app->notification);
            publish(app);
        }
    } else if(event == LrfEventAboutNext && s->page == LrfPageAbout) {
        if(!s->about_page) {
            s->about_page = 1;
            s->nfc_active = lrf_about_ndef_start(&app->about_ndef, app->notification);
            publish(app);
        }
    } else if(
        app->current_view == LrfViewSettings &&
        ((event >= LrfEventSettingPrevBase && event < LrfEventSettingPrevBase + LrfSettingCount) ||
         (event >= LrfEventSettingNextBase && event < LrfEventSettingNextBase + LrfSettingCount))) {
        bool next = event >= LrfEventSettingNextBase;
        LrfSetting setting =
            (LrfSetting)(event - (next ? LrfEventSettingNextBase : LrfEventSettingPrevBase));
        LrfSettings previous = app->preferences;
        lrf_settings_step(&app->preferences, setting, next ? 1 : -1);
        app->settings_save_failed = !lrf_settings_save(&app->preferences);
        if(app->settings_save_failed) app->preferences = previous;
        s->speed = app->preferences.speed;
        s->unit = app->preferences.unit;
        settings_publish(app);
    } else if(app->current_view == LrfViewPage && event == LrfEventMeasure) {
        if(lrf_page_uses_laser(s->page) && (s->busy || s->scan_enabled)) {
            stop_measure(app);
        } else if(s->page == LrfPageAB) {
            if(!s->accel_initialized || s->ab.stage == AbDone || s->ab.stage == AbLost) {
                if(!s->serial_ok) wake_laser(app);
                reset_ab(app);
            } else if(!s->serial_ok) {
                wake_laser(app);
            } else if(s->ready && ab_begin(&app->tracker, &s->ab, furi_get_tick())) {
                app->stream = AbOff;
                start_measure(app);
            }
        } else if(s->page == LrfPageLevel && !s->accel_valid) {
            probe_accel(app);
        } else if(s->page == LrfPageLevel) {
            /* Short OK is intentionally idle; long OK calibrates. */
        } else if(!s->serial_ok || !s->ready) {
            s->status = s->serial_ok ? "Starting" : "UART unavailable";
        } else {
            s->scan_enabled = s->page == LrfPageScan;
            start_measure(app);
        }
        publish(app);
    } else if(app->current_view == LrfViewPage && event == LrfEventAim) {
        bool range_stage = lrf_page_uses_laser(s->page);
        if(s->page == LrfPageAB && s->ab.stage != AbAimA && s->ab.stage != AbAimB) return true;
        if(range_stage && s->serial_ok && s->ready) {
            bool enabled = !s->aim;
            stop_measure(app);
            zb_uart_aim(&app->laser.uart, enabled);
            s->aim = enabled;
            s->status = enabled ? "Aiming" : "Ready";
            notification_message(
                app->notification, enabled ? &sequence_set_only_red_255 : &sequence_reset_rgb);
            publish(app);
        }
    } else
        return false;
    return true;
}

static void tick(void* context) {
    LrfApp* app = context;
    LrfUiModel* s = &app->state;
    uint32_t now = furi_get_tick();
    if(app->current_view == LrfViewPage && s->page == LrfPageAB && s->accel_initialized &&
       s->ab.stage != AbDone && s->ab.stage != AbLost) {
        float dps[3];
        bool fresh = accel_i2c_read_gyro(&app->accel, dps);
        now = furi_get_tick(); /* Flipper RTOS uses a 1 ms tick. */
        ab_update(
            &app->tracker,
            &s->ab,
            now,
            fresh ? dps : NULL,
            s->busy && (!s->scan_enabled || app->stream == AbCapture));
        if(s->ab.stage == AbLost) {
            stop_measure(app);
            lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackError);
            accel_i2c_deinit(&app->accel);
        }
    }
    if(s->page == LrfPageAB && s->ab.stage == AbDone && app->accel.gyro_enabled &&
       now - app->tracker.last >= furi_ms_to_ticks(30000))
        accel_i2c_deinit(&app->accel);
    if(now - app->last_ui < furi_ms_to_ticks(20)) return;
    app->last_ui = now;
    if(lrf_laser_tick(&app->laser, now, s->busy || s->scan_enabled)) {
        s->ready = true;
        s->status = "Ready";
    }
    if(s->page != LrfPageAB && s->accel_initialized &&
       now - app->last_accel >= furi_ms_to_ticks(40)) {
        app->last_accel = now;
        if(accel_i2c_read(&app->accel, &s->accel)) {
            if(!s->accel_valid) {
                FURI_LOG_I(
                    "FlipperLRF",
                    "Accel raw: %d %d %d",
                    s->accel.raw_x,
                    s->accel.raw_y,
                    s->accel.raw_z);
            }
            float raw[3] = {s->accel.x_g, s->accel.y_g, s->accel.z_g}, corrected[3];
            float sensor[3];
            memcpy(sensor, raw, sizeof(sensor));
            if(s->who_am_i == ACCEL_QMI8658C_ID)
                tilt_qmi_screen_frame(sensor, raw);
            else
                tilt_screen_frame(sensor, raw);
            memcpy(app->screen_gravity, raw, sizeof(raw));
            calibration_sample(app, raw);
            tilt_rotate(app->preferences.reference, raw, corrected);
            s->accel.x_g = corrected[0];
            s->accel.y_g = corrected[1];
            s->accel.z_g = corrected[2];
            s->accel.pitch_deg = tilt_pitch(corrected);
            s->accel.roll_deg = tilt_roll(corrected);
            app->last_angle = now;
            s->accel_valid = true;
            if(s->page == LrfPageLevel && s->status && strcmp(s->status, "Waiting for tilt") == 0)
                s->status = "Ready";
            if(s->height.stage == HeightResult && s->height.stream == HeightOff)
                s->height_angle = s->height.elevation_deg;
            else if(s->height.stage != HeightLevelShot)
                s->height_angle = tilt_relative_signed(
                    s->height.baseline, app->screen_gravity, s->height.flat_mode);
            else
                s->height_angle = 0;
            if((s->height.stream == HeightDrain || s->height.stream == HeightCapture) &&
               tilt_between(app->shot_gravity, app->screen_gravity) > 2.0f)
                app->shot_moved = true;
        } else if(now - app->last_angle > furi_ms_to_ticks(300)) {
            s->accel_valid = false;
        }
    }
    if(app->calibrating && now - app->cal_started > furi_ms_to_ticks(4000)) {
        app->calibrating = false;
        app->state.status = "No data - retry";
    }
    level_feedback(app, now);
    bool height = s->page == LrfPageHeight;
    if(app->current_view == LrfViewPage && (s->page == LrfPageAB || height)) {
        bool ready = s->accel_initialized && s->ready && s->serial_ok && !s->busy && !s->aim;
        if(height && s->height.stream == HeightArmed &&
           (!s->accel_initialized || !s->serial_ok ||
            now - app->preview_start >= furi_ms_to_ticks(6000)))
            stop_measure(app);
        if(height && s->scan_enabled && !s->accel_valid) stop_measure(app);
        bool pending = height ? ready && s->accel_valid && s->height.stream == HeightArmed :
                                ab_auto_ready(app->stream, s->ab.stage, ready);
        ZbMeasureMode mode = s->speed == LrfSpeedSlow ? ZbMeasureContSlow :
                             s->speed == LrfSpeedFast ? ZbMeasureContFast :
                                                        ZbMeasureContAuto;
        if(pending && lrf_laser_start_preview(&app->laser, now, mode)) {
            app->requested = app->preview_start = now;
            if(height) {
                s->height.stream = HeightPreview;
                app->level_since = now;
            } else
                app->stream = AbPreview;
            s->scan_enabled = s->busy = true;
            s->status = "Ready";
            notification_message(app->notification, &sequence_set_only_red_255);
        }
        if(s->scan_enabled && now - app->preview_start >= furi_ms_to_ticks(30000)) {
            stop_measure(app);
        }
        if(height && s->scan_enabled && s->height.stage == HeightLevelShot) {
            HeightStream previous = s->height.stream;
            height_trigger(&s->height, s->level_centered, now - app->level_since, false);
            if(previous == HeightPreview && s->height.stream == HeightDrain) height_snapshot(app);
        }
    }
    /* 先判断超时，再解析回包；过期的结果不会重启自动扫描。 */
    if(s->busy && now - app->requested >= furi_ms_to_ticks(LRF_MEASURE_TIMEOUT_MS)) {
        stop_measure(app);
        s->status = "Measurement timeout";
        lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackError);
    }
    ZbFrame frame;
    for(unsigned i = 0; s->serial_ok && i < 32 && zb_uart_poll(&app->laser.uart, &frame); ++i) {
        s->last_reg = frame.reg;
        uint16_t status_code = 0;
        uint16_t voltage_mv = 0;
        if(zb_frame_error(&frame, &status_code)) {
            s->status = zb_status_text(status_code);
            if(s->busy) {
                if((height || s->page == LrfPageAB) && s->scan_enabled) {
                    if(is_transient_optical_error(status_code)) {
                        if(height ? (s->height.stage != HeightLevelShot &&
                                     s->height.stream != HeightPreview) :
                                    app->stream != AbPreview)
                            lrf_feedback_send(
                                app->notification, &app->preferences, LrfFeedbackError);
                        if(height)
                            s->height.stream = HeightPreview;
                        else
                            app->stream = AbPreview;
                        app->requested = now;
                    } else {
                        stop_measure(app);
                        s->status = zb_status_text(status_code);
                        lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackError);
                    }
                    continue;
                }
                bool was_scan = s->scan_enabled;
                bool fatal = was_scan && !is_transient_optical_error(status_code);
                s->busy = false;
                s->aim = false;
                s->result_stale = s->have_distance;
                if(fatal) s->scan_enabled = false;
                if(was_scan && !fatal)
                    notification_message(app->notification, &sequence_blink_red_10);
                else
                    lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackError);
            }
            continue;
        }
        if(zb_frame_status(&frame, &status_code)) {
            continue;
        }
        if(frame.head == 0xAA && frame.address == 0x80 && frame.words == 1) {
            if(frame.reg == 0x000A) {
                s->hardware = ((uint16_t)frame.data[0] << 8) | frame.data[1];

            } else if(frame.reg == 0x000C) {
                s->software = ((uint16_t)frame.data[0] << 8) | frame.data[1];
            } else if(zb_frame_voltage_mv(&frame, &voltage_mv)) {
                s->voltage_mv = voltage_mv;
                s->have_voltage = true;
            }
            continue;
        }
        uint32_t mm;
        uint16_t quality;
        if(zb_frame_distance(&frame, &mm, &quality) && s->busy) {
            bool streaming = (height || s->page == LrfPageAB) && s->scan_enabled;
            if(height && streaming) {
                app->requested = now;
                if(!height_frame(&s->height)) continue;
            } else if(streaming) {
                app->requested = now;
                AbStream previous = app->stream;
                app->stream = ab_next_frame(previous);
                if(previous == AbPreview) {
                    s->status = "Ready";
                    continue;
                }
                if(previous == AbDrain) {
                    if(!ab_begin(&app->tracker, &s->ab, now)) stop_measure(app);
                    continue;
                }
                if(previous != AbCapture) continue;
            }
            uint64_t corrected = (uint64_t)mm + (s->rear ? LRF_REAR_OFFSET_MM : 0);
            if(corrected > UINT32_MAX) {
                stop_measure(app);
                s->status = "Distance overflow";
                lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackError);
                continue;
            }
            s->busy = streaming;
            s->aim = false;
            if(s->page == LrfPageHeight && (!mm || !height_accept(app, (uint32_t)corrected))) {
                if(!mm) s->status = "Zero range - retry";
                lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackError);
                continue;
            }
            if(height && streaming) {
                if(s->height.stage == HeightResult)
                    stop_measure(app);
                else
                    app->preview_start = now;
            }
            if(s->page == LrfPageAB) {
                if(!mm || !ab_accept(&app->tracker, &s->ab, now, (uint32_t)corrected)) {
                    s->status = mm ? "Off target" : "Zero range";
                    lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackError);
                    continue;
                }
            }
            s->distance = corrected;
            s->quality = quality;
            s->have_distance = true;
            s->result_stale = false;
            s->samples++;
            if(s->page != LrfPageHeight) s->status = s->scan_enabled ? "Scanning" : "Measured";
            if(height) {
                lrf_feedback_send(
                    app->notification,
                    &app->preferences,
                    s->scan_enabled ? LrfFeedbackScan : LrfFeedbackPointB);
            } else if(s->page == LrfPageAB) {
                bool first = s->ab.stage == AbAimB;
                if(streaming && !first) stop_measure(app);
                if(first) app->preview_start = now;
                s->result_stale = false;
                s->status = first ? "Ready" : "Measured";
                notification_message(app->notification, &sequence_reset_rgb);
                lrf_feedback_send(
                    app->notification,
                    &app->preferences,
                    first ? LrfFeedbackScan : LrfFeedbackPointB);
                if(first && streaming)
                    notification_message(app->notification, &sequence_set_only_red_255);
            } else if(now - app->last_vibration > furi_ms_to_ticks(400)) {
                if(s->scan_enabled) {
                    lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackScan);
                } else {
                    lrf_feedback_send(app->notification, &app->preferences, LrfFeedbackSuccess);
                }
                app->last_vibration = now;
            } else if(!s->scan_enabled) {
                notification_message(app->notification, &sequence_reset_rgb);
            }
        }
    }
    if(app->current_view == LrfViewPage && s->page == LrfPageScan && s->scan_enabled && !s->busy &&
       now - app->requested >=
           furi_ms_to_ticks(lrf_settings_scan_interval_ms(&app->preferences))) {
        start_measure(app);
    }
    s->tx = app->laser.uart.tx_bytes;
    s->rx = app->laser.uart.rx_bytes;
    s->frames = app->laser.uart.parser.frames;
    s->bad = app->laser.uart.parser.bad_checksum + app->laser.uart.parser.bad_length;
    s->dropped = app->laser.uart.dropped;
    s->errors = app->laser.uart.uart_errors;
    if(app->current_view == LrfViewPage) publish(app);
}

int32_t lrf_app(void* context) {
    UNUSED(context);
    LrfApp* app = calloc(1, sizeof(LrfApp));
    app->state.orient = LrfOrientVert;
    app->state.level_flat = true;
    app->gui = furi_record_open(RECORD_GUI);
    app->notification = furi_record_open(RECORD_NOTIFICATION);
    app->expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(app->expansion);
    lrf_laser_init(&app->laser);
    lrf_about_ndef_init(&app->about_ndef);
    /* Sensors and laser are acquired only by the pages that need them.
     * In particular, startup does not briefly enable accelerometer sampling. */
    app->state.status = "Standby";
    lrf_settings_load(&app->preferences);
    app->state.speed = app->preferences.speed;
    app->state.unit = app->preferences.unit;
    lrf_feedback_init();

    app->dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->dispatcher, custom_event);
    view_dispatcher_set_navigation_event_callback(app->dispatcher, navigate_back);
    view_dispatcher_set_tick_event_callback(app->dispatcher, tick, furi_ms_to_ticks(5));
    app->menu = view_alloc();
    view_allocate_model(app->menu, ViewModelTypeLocking, sizeof(LrfMenuModel));
    view_set_context(app->menu, app);
    view_set_draw_callback(app->menu, lrf_ui_draw_menu);
    view_set_input_callback(app->menu, menu_input);
    app->menu_count = LRF_MENU_ITEM_COUNT - (accel_i2c_has_qmi() ? 0 : 1);
    menu_commit(app, 0);
    app->page = view_alloc();
    view_allocate_model(app->page, ViewModelTypeLocking, sizeof(LrfUiModel));
    view_set_context(app->page, app);
    view_set_draw_callback(app->page, lrf_ui_draw);
    view_set_input_callback(app->page, page_input);
    app->wide_page = view_alloc();
    view_allocate_model(app->wide_page, ViewModelTypeLocking, sizeof(LrfUiModel));
    view_set_context(app->wide_page, app);
    view_set_draw_callback(app->wide_page, lrf_ui_draw);
    view_set_input_callback(app->wide_page, page_input);
    app->settings = view_alloc();
    view_allocate_model(app->settings, ViewModelTypeLocking, sizeof(LrfSettingsModel));
    view_set_context(app->settings, app);
    view_set_draw_callback(app->settings, lrf_ui_draw_settings);
    view_set_input_callback(app->settings, settings_input);
    settings_publish(app);
    apply_orientation(app, LrfOrientVert);
    view_dispatcher_add_view(app->dispatcher, LrfViewMenu, app->menu);
    view_dispatcher_add_view(app->dispatcher, LrfViewPage, app->page);
    view_dispatcher_add_view(app->dispatcher, LrfViewPageWide, app->wide_page);
    view_dispatcher_add_view(app->dispatcher, LrfViewSettings, app->settings);
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    app->current_view = LrfViewMenu;
    view_dispatcher_switch_to_view(app->dispatcher, LrfViewMenu);
    view_dispatcher_run(app->dispatcher);

    /* 退出事件循环后先关激光与LED，再卸载视图，最后释放上下文。 */
    notification_message(app->notification, &sequence_reset_rgb);
    suspend_accel(app);
    suspend_laser(app);
    lrf_about_ndef_stop(&app->about_ndef, app->notification);
    lrf_feedback_finish(app->notification);
    expansion_enable(app->expansion);
    view_dispatcher_remove_view(app->dispatcher, LrfViewPage);
    view_dispatcher_remove_view(app->dispatcher, LrfViewPageWide);
    view_dispatcher_remove_view(app->dispatcher, LrfViewSettings);
    view_dispatcher_remove_view(app->dispatcher, LrfViewMenu);
    view_free(app->page);
    view_free(app->wide_page);
    view_free(app->settings);
    view_free(app->menu);
    view_dispatcher_free(app->dispatcher);
    lrf_about_ndef_deinit(&app->about_ndef);
    furi_record_close(RECORD_EXPANSION);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
