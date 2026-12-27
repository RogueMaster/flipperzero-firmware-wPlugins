#include "mp3_player.h"
#include "audio_pwm.h"
#include "mp3_decoder.h"
#include "playlist.h"
#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <dialogs/dialogs.h>
#include <furi.h>
#include <furi_hal_random.h>
#include <gui/gui.h>
#include <input/input.h>

typedef enum {
    AppEventTypeInput = 0,
    AppEventTypeAudio = 1,
    AppEventTypeTick = 2,
} AppEventType;

typedef struct {
    AppEventType type;
    union {
        InputEvent input;
        AudioEvent audio;
    } data;
} AppEvent;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* event_queue;
    FuriTimer* ui_timer;
    FuriMutex* mutex;

    PlayerSettings settings;
    Playlist playlist;
    AudioPwm audio;
    Mp3Decoder* decoder;

    PlayerView view;
    bool running;
    bool browse_requested;
    uint32_t ui_tick;
    char status_msg[32];
    uint32_t status_msg_until_tick;
} Mp3PlayerApp;

static void show_status(Mp3PlayerApp* app, const char* msg, uint32_t ticks) {
    strlcpy(app->status_msg, msg, sizeof(app->status_msg));
    app->status_msg_until_tick = app->ui_tick + ticks;
}

static void format_time(uint32_t sec, char* out, size_t out_size) {
    uint32_t m = sec / 60U;
    uint32_t s = sec % 60U;
    if(m > 99U) {
        m = 99U;
        s = 59U;
    }
    snprintf(out, out_size, "%02lu:%02lu", (unsigned long)m, (unsigned long)s);
}

static void strip_mp3_ext(const char* name, char* out, size_t out_size) {
    if(!name || out_size == 0) {
        if(out_size > 0) out[0] = '\0';
        return;
    }
    size_t len = strlen(name);
    if(playlist_is_mp3_filename(name) && len > 4) {
        len -= 4;
    }
    if(len >= out_size) {
        len = out_size - 1;
    }
    memcpy(out, name, len);
    out[len] = '\0';
}

static const char* folder_basename(const char* path) {
    if(!path || path[0] == '\0') {
        return "music";
    }
    const char* slash = strrchr(path, '/');
    if(!slash || slash[1] == '\0') {
        return path;
    }
    return slash + 1;
}

static void draw_tiny_play(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_line(canvas, x, y, x, y + 4);
    canvas_draw_line(canvas, x + 1, y + 1, x + 1, y + 3);
    canvas_draw_dot(canvas, x + 2, y + 2);
}

static void draw_tiny_pause(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_box(canvas, x, y, 2, 5);
    canvas_draw_box(canvas, x + 3, y, 2, 5);
}

static void draw_mode_badges(Canvas* canvas, const Playlist* pl, int32_t right_x, int32_t y) {
    char badge[16];
    const char* rep = "OFF";
    if(pl->repeat_mode == RepeatModeAll) {
        rep = "ALL";
    } else if(pl->repeat_mode == RepeatModeOne) {
        rep = "1";
    }
    snprintf(badge, sizeof(badge), "%sR:%s", pl->shuffle ? "S " : "", rep);
    canvas_draw_str_aligned(canvas, right_x, y, AlignRight, AlignTop, badge);
}

static void draw_list_view(Canvas* canvas, Mp3PlayerApp* app) {
    const Playlist* pl = &app->playlist;

    /* Inverted top bar */
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, 128, 11);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);

    char header_left[24];
    snprintf(header_left, sizeof(header_left), "/%.12s", folder_basename(pl->base_dir));
    canvas_draw_str(canvas, 2, 9, header_left);
    draw_mode_badges(canvas, pl, 126, 2);

    canvas_set_color(canvas, ColorBlack);

    if(pl->count == 0) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 24, AlignCenter, AlignCenter, "No MP3 Files");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas, 64, 36, AlignCenter, AlignCenter, "Copy .mp3 to /ext/music");
        canvas_draw_str_aligned(
            canvas, 64, 47, AlignCenter, AlignCenter, "Hold [>] Browse  Hold [OK] Scan");
    } else {
        uint16_t visible = MP3_VISIBLE_ROWS;
        bool has_scrollbar = (pl->count > visible);
        int32_t row_width = has_scrollbar ? 123 : 128;

        for(uint16_t row = 0; row < visible; row++) {
            uint16_t idx = (uint16_t)(pl->scroll_offset + row);
            if(idx >= pl->count) {
                break;
            }
            int32_t y_top = 12 + (int32_t)row * 9;
            bool selected = (idx == pl->cursor);
            bool is_current = (idx == pl->current_index);

            if(selected) {
                canvas_set_color(canvas, ColorBlack);
                canvas_draw_rbox(canvas, 0, y_top, (size_t)row_width, 9, 1);
                canvas_set_color(canvas, ColorWhite);
            } else {
                canvas_set_color(canvas, ColorBlack);
            }

            if(is_current) {
                draw_tiny_play(canvas, 3, y_top + 2);
            }

            char title[MP3_MAX_NAME_LEN];
            strip_mp3_ext(pl->names[idx], title, sizeof(title));

            /* Truncate neatly to fit ~20 chars */
            size_t max_chars = has_scrollbar ? 20 : 21;
            if(strlen(title) > max_chars) {
                title[max_chars - 2] = '.';
                title[max_chars - 1] = '.';
                title[max_chars] = '\0';
            }

            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, is_current ? 9 : 3, y_top + 7, title);
        }

        if(has_scrollbar) {
            canvas_set_color(canvas, ColorBlack);
            int32_t bar_h = 44;
            int32_t thumb_h = (bar_h * (int32_t)visible) / (int32_t)pl->count;
            if(thumb_h < 6) thumb_h = 6;
            int32_t max_scroll = (int32_t)(pl->count - visible);
            int32_t thumb_y = 12 + (((bar_h - thumb_h) * (int32_t)pl->scroll_offset) / max_scroll);
            canvas_draw_line(canvas, 126, 12, 126, 55);
            canvas_draw_box(canvas, 125, thumb_y, 3, (size_t)thumb_h);
        }
    }

    /* Footer bar */
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, 0, 56, 127, 56);
    canvas_set_font(canvas, FontSecondary);
    if(app->status_msg[0] != '\0' && app->ui_tick < app->status_msg_until_tick) {
        canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, app->status_msg);
    } else if(pl->count > 0) {
        char footer[48];
        snprintf(
            footer,
            sizeof(footer),
            "%u/%u  OK:Play  >:Now  Hold>:Dir",
            (unsigned)(pl->cursor + 1U),
            (unsigned)pl->count);
        canvas_draw_str(canvas, 1, 63, footer);
    } else {
        canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "Back: Exit");
    }
}

static void draw_player_view(Canvas* canvas, Mp3PlayerApp* app) {
    const Playlist* pl = &app->playlist;
    Mp3TrackInfo info;
    memset(&info, 0, sizeof(info));
    if(app->decoder) {
        mp3_decoder_get_info(app->decoder, &info);
    }
    PlaybackState state = app->decoder ? mp3_decoder_get_state(app->decoder) :
                                         PlaybackStateStopped;

    /* Inverted header bar */
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, 128, 11);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);

    char idx_str[16];
    if(pl->count > 0 && pl->current_index < pl->count) {
        snprintf(
            idx_str,
            sizeof(idx_str),
            "%u/%u",
            (unsigned)(pl->current_index + 1U),
            (unsigned)pl->count);
    } else {
        strlcpy(idx_str, "0/0", sizeof(idx_str));
    }
    canvas_draw_str(canvas, 2, 9, idx_str);
    draw_mode_badges(canvas, pl, 126, 2);

    /* Track title with marquee scrolling if long */
    canvas_set_color(canvas, ColorBlack);
    char title[MP3_MAX_NAME_LEN];
    if(pl->current_index < pl->count) {
        strip_mp3_ext(pl->names[pl->current_index], title, sizeof(title));
    } else {
        strlcpy(title, "No Track Selected", sizeof(title));
    }

    canvas_set_font(canvas, FontPrimary);
    uint16_t text_w = canvas_string_width(canvas, title);
    if(text_w <= 122) {
        canvas_draw_str_aligned(canvas, 64, 23, AlignCenter, AlignCenter, title);
    } else {
        /* Scroll horizontally with gentle pause at start */
        int32_t overflow = (int32_t)text_w - 120;
        int32_t cycle = overflow + 24;
        int32_t pos = (int32_t)(app->ui_tick % (uint32_t)cycle);
        int32_t offset = (pos > 12) ? (pos - 12) : 0;
        if(offset > overflow) offset = overflow;
        canvas_draw_str(canvas, 3 - offset, 26, title);
        /* Mask edge margins cleanly */
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 0, 14, 2, 14);
        canvas_draw_box(canvas, 126, 14, 2, 14);
        canvas_set_color(canvas, ColorBlack);
    }

    /* Codec & live mini level meter */
    canvas_set_font(canvas, FontSecondary);
    char meta[32];
    if(app->status_msg[0] != '\0' && app->ui_tick < app->status_msg_until_tick) {
        strlcpy(meta, app->status_msg, sizeof(meta));
    } else if(state == PlaybackStateError) {
        strlcpy(meta, "OPEN/DECODE ERROR", sizeof(meta));
    } else if(state == PlaybackStatePaused) {
        strlcpy(meta, "PAUSED", sizeof(meta));
    } else if(info.sample_rate_hz > 0) {
        snprintf(
            meta,
            sizeof(meta),
            "%luk %lukHz %s",
            (unsigned long)info.bitrate_kbps,
            (unsigned long)(info.sample_rate_hz / 1000U),
            info.channels >= 2 ? "ST" : "MO");
    } else {
        strlcpy(meta, "READY", sizeof(meta));
    }
    canvas_draw_str(canvas, 3, 36, meta);

    /* 5-bar mini VU meter on right side of codec line */
    uint8_t active_bars =
        (state == PlaybackStatePlaying) ? (uint8_t)((info.peak_level + 15U) / 20U) : 0U;
    if(active_bars > 5U) active_bars = 5U;
    for(uint8_t b = 0; b < 5U; b++) {
        int32_t bx = 104 + (int32_t)b * 4;
        int32_t bh = 2 + (int32_t)b;
        if(b < active_bars) {
            canvas_draw_box(canvas, bx, 36 - bh, 3, (size_t)bh);
        } else {
            canvas_draw_line(canvas, bx, 35, bx + 2, 35);
        }
    }

    /* Progress bar */
    canvas_draw_rframe(canvas, 2, 39, 124, 5, 1);
    if(info.duration_sec > 0) {
        uint32_t elapsed = info.elapsed_sec;
        if(elapsed > info.duration_sec) elapsed = info.duration_sec;
        uint32_t fill_w = (elapsed * 120U) / info.duration_sec;
        if(fill_w > 0) {
            canvas_draw_box(canvas, 4, 41, (size_t)fill_w, 1);
        }
    }

    char t_elapsed[12];
    char t_total[12];
    format_time(info.elapsed_sec, t_elapsed, sizeof(t_elapsed));
    format_time(info.duration_sec, t_total, sizeof(t_total));
    canvas_draw_str(canvas, 2, 52, t_elapsed);
    canvas_draw_str_aligned(canvas, 126, 45, AlignRight, AlignTop, t_total);

    /* Bottom transport & volume bar */
    canvas_draw_line(canvas, 0, 54, 127, 54);

    /* Transport symbols: |<  Play/Pause  >| */
    canvas_draw_line(canvas, 4, 57, 4, 61);
    canvas_draw_dot(canvas, 6, 59);
    canvas_draw_line(canvas, 7, 58, 7, 60);

    if(state == PlaybackStatePlaying) {
        draw_tiny_pause(canvas, 16, 57);
    } else {
        draw_tiny_play(canvas, 17, 57);
    }

    canvas_draw_line(canvas, 28, 58, 28, 60);
    canvas_draw_dot(canvas, 29, 59);
    canvas_draw_line(canvas, 31, 57, 31, 61);

    /* Volume bar + percentage */
    canvas_draw_str(canvas, 50, 63, "VOL");
    canvas_draw_frame(canvas, 69, 57, 34, 5);
    uint32_t vol_w = ((uint32_t)app->settings.volume * 30U) / 100U;
    if(vol_w > 0) {
        canvas_draw_box(canvas, 71, 59, (size_t)vol_w, 1);
    }
    char vol_str[8];
    snprintf(vol_str, sizeof(vol_str), "%u%%", (unsigned)app->settings.volume);
    canvas_draw_str_aligned(canvas, 126, 56, AlignRight, AlignTop, vol_str);
}

static void render_callback(Canvas* canvas, void* context) {
    Mp3PlayerApp* app = (Mp3PlayerApp*)context;
    if(furi_mutex_acquire(app->mutex, 25) != FuriStatusOk) {
        return;
    }

    canvas_clear(canvas);
    if(app->view == PlayerViewList) {
        draw_list_view(canvas, app);
    } else {
        draw_player_view(canvas, app);
    }

    furi_mutex_release(app->mutex);
}

static void input_callback(InputEvent* input_event, void* context) {
    Mp3PlayerApp* app = (Mp3PlayerApp*)context;
    AppEvent event;
    event.type = AppEventTypeInput;
    event.data.input = *input_event;
    furi_message_queue_put(app->event_queue, &event, 0);
}

static void timer_callback(void* context) {
    Mp3PlayerApp* app = (Mp3PlayerApp*)context;
    AppEvent event;
    event.type = AppEventTypeTick;
    furi_message_queue_put(app->event_queue, &event, 0);
}

static void decoder_event_callback(AudioEvent audio_event, void* context) {
    Mp3PlayerApp* app = (Mp3PlayerApp*)context;
    AppEvent event;
    event.type = AppEventTypeAudio;
    event.data.audio = audio_event;
    furi_message_queue_put(app->event_queue, &event, 0);
}

static bool play_track_index(Mp3PlayerApp* app, uint16_t index) {
    char path[MP3_MAX_PATH_LEN];
    if(!playlist_select_track(&app->playlist, index)) {
        return false;
    }
    if(!playlist_get_full_path(&app->playlist, index, path, sizeof(path))) {
        return false;
    }
    mp3_decoder_set_volume(app->decoder, app->settings.volume);
    return mp3_decoder_play_file(app->decoder, path);
}

static void adjust_volume(Mp3PlayerApp* app, int32_t delta) {
    int32_t v = (int32_t)app->settings.volume + delta;
    if(v < 0) v = 0;
    if(v > 100) v = 100;
    app->settings.volume = (uint8_t)v;
    mp3_decoder_set_volume(app->decoder, app->settings.volume);

    char msg[20];
    snprintf(msg, sizeof(msg), "Volume: %u%%", (unsigned)app->settings.volume);
    show_status(app, msg, 6);
}

static void cycle_repeat(Mp3PlayerApp* app) {
    RepeatMode m = playlist_cycle_repeat(&app->playlist);
    app->settings.repeat_mode = m;
    char msg[24];
    snprintf(msg, sizeof(msg), "Repeat: %s", playlist_repeat_label(m));
    show_status(app, msg, 8);
}

static void toggle_shuffle(Mp3PlayerApp* app) {
    bool on = playlist_toggle_shuffle(&app->playlist);
    app->settings.shuffle = on;
    show_status(app, on ? "Shuffle: ON" : "Shuffle: OFF", 8);
}

static void open_momentum_file_browser(Mp3PlayerApp* app) {
    view_port_enabled_set(app->view_port, false);

    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    FuriString* selected = furi_string_alloc_set(app->playlist.base_dir);
    FuriString* start_dir = furi_string_alloc_set(app->playlist.base_dir);

    DialogsFileBrowserOptions opts;
    dialog_file_browser_set_basic_options(&opts, ".mp3", NULL);
    opts.base_path = "/ext";
    opts.hide_ext = false;
    opts.skip_assets = true;

    bool chosen = dialog_file_browser_show(dialogs, selected, start_dir, &opts);
    furi_record_close(RECORD_DIALOGS);

    if(chosen) {
        const char* full = furi_string_get_cstr(selected);
        char dir[MP3_MAX_DIR_LEN];
        char base[MP3_MAX_NAME_LEN];
        const char* slash = strrchr(full, '/');
        if(slash && slash != full) {
            size_t dir_len = (size_t)(slash - full);
            if(dir_len >= sizeof(dir)) dir_len = sizeof(dir) - 1;
            memcpy(dir, full, dir_len);
            dir[dir_len] = '\0';
            strlcpy(base, slash + 1, sizeof(base));
        } else {
            strlcpy(dir, "/", sizeof(dir));
            strlcpy(base, slash ? (slash + 1) : full, sizeof(base));
        }

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        playlist_scan_dir(&app->playlist, dir);
        strlcpy(app->settings.music_dir, app->playlist.base_dir, sizeof(app->settings.music_dir));
        PlayerSettings snapshot = app->settings;

        uint16_t found = UINT16_MAX;
        for(uint16_t i = 0; i < app->playlist.count; i++) {
            if(strcmp(app->playlist.names[i], base) == 0) {
                found = i;
                break;
            }
        }
        if(found < app->playlist.count) {
            play_track_index(app, found);
            app->view = PlayerViewNowPlaying;
        }
        furi_mutex_release(app->mutex);

        settings_save(&snapshot);
    }

    furi_string_free(selected);
    furi_string_free(start_dir);
    view_port_enabled_set(app->view_port, true);
}

static void handle_list_input(Mp3PlayerApp* app, const InputEvent* ev) {
    if(ev->type == InputTypeShort || ev->type == InputTypeRepeat) {
        switch(ev->key) {
        case InputKeyUp:
            playlist_move_cursor(&app->playlist, -1);
            break;
        case InputKeyDown:
            playlist_move_cursor(&app->playlist, 1);
            break;
        case InputKeyOk:
            if(ev->type == InputTypeShort && app->playlist.count > 0) {
                if(play_track_index(app, app->playlist.cursor)) {
                    app->view = PlayerViewNowPlaying;
                }
            }
            break;
        case InputKeyRight:
            if(ev->type == InputTypeShort) {
                app->view = PlayerViewNowPlaying;
            }
            break;
        case InputKeyLeft:
            if(ev->type == InputTypeShort) {
                cycle_repeat(app);
            }
            break;
        case InputKeyBack:
            if(ev->type == InputTypeShort) {
                app->running = false;
            }
            break;
        default:
            break;
        }
    } else if(ev->type == InputTypeLong) {
        switch(ev->key) {
        case InputKeyLeft:
            toggle_shuffle(app);
            break;
        case InputKeyRight:
            app->browse_requested = true;
            break;
        case InputKeyOk: {
            int32_t n = playlist_scan_dir(&app->playlist, app->playlist.base_dir);
            char msg[24];
            if(n >= 0) {
                snprintf(msg, sizeof(msg), "Scanned: %ld MP3", (long)n);
            } else {
                strlcpy(msg, "Scan failed", sizeof(msg));
            }
            show_status(app, msg, 10);
            break;
        }
        case InputKeyBack:
            app->running = false;
            break;
        default:
            break;
        }
    }
}

static void handle_player_input(Mp3PlayerApp* app, const InputEvent* ev) {
    if(ev->type == InputTypeShort || ev->type == InputTypeRepeat) {
        switch(ev->key) {
        case InputKeyUp:
            adjust_volume(app, MP3_VOLUME_STEP);
            break;
        case InputKeyDown:
            adjust_volume(app, -MP3_VOLUME_STEP);
            break;
        case InputKeyOk:
            if(ev->type == InputTypeShort) {
                PlaybackState st = mp3_decoder_get_state(app->decoder);
                if(st == PlaybackStatePlaying) {
                    mp3_decoder_set_paused(app->decoder, true);
                } else if(st == PlaybackStatePaused) {
                    mp3_decoder_set_paused(app->decoder, false);
                } else if(app->playlist.count > 0) {
                    uint16_t idx = (app->playlist.current_index < app->playlist.count) ?
                                       app->playlist.current_index :
                                       app->playlist.cursor;
                    play_track_index(app, idx);
                }
            }
            break;
        case InputKeyRight:
            if(ev->type == InputTypeShort) {
                uint16_t next_idx = 0;
                if(playlist_next(&app->playlist, false, &next_idx)) {
                    play_track_index(app, next_idx);
                }
            }
            break;
        case InputKeyLeft:
            if(ev->type == InputTypeShort) {
                Mp3TrackInfo info;
                mp3_decoder_get_info(app->decoder, &info);
                if(info.elapsed_sec >= 3U && app->playlist.current_index < app->playlist.count) {
                    play_track_index(app, app->playlist.current_index);
                } else {
                    uint16_t prev_idx = 0;
                    if(playlist_prev(&app->playlist, &prev_idx)) {
                        play_track_index(app, prev_idx);
                    }
                }
            }
            break;
        case InputKeyBack:
            if(ev->type == InputTypeShort) {
                app->view = PlayerViewList;
            }
            break;
        default:
            break;
        }
    } else if(ev->type == InputTypeLong) {
        switch(ev->key) {
        case InputKeyRight:
            mp3_decoder_seek_relative_sec(app->decoder, 5);
            show_status(app, "Seek +5s", 5);
            break;
        case InputKeyLeft:
            mp3_decoder_seek_relative_sec(app->decoder, -5);
            show_status(app, "Seek -5s", 5);
            break;
        case InputKeyOk:
            cycle_repeat(app);
            break;
        case InputKeyUp:
            toggle_shuffle(app);
            break;
        case InputKeyBack:
            app->running = false;
            break;
        default:
            break;
        }
    }
}

static void handle_audio_event(Mp3PlayerApp* app, AudioEvent ev) {
    if(ev == AudioEventTrackEnded) {
        uint16_t next_idx = 0;
        if(playlist_next(&app->playlist, true, &next_idx)) {
            play_track_index(app, next_idx);
        } else {
            mp3_decoder_stop(app->decoder);
            show_status(app, "Playlist finished", 12);
        }
    } else if(ev == AudioEventOpenError) {
        show_status(app, "Cannot open MP3", 12);
    } else if(ev == AudioEventDecodeError) {
        show_status(app, "Decode error", 12);
    }
}

int32_t mp3_player_app(void* p) {
    UNUSED(p);

    Mp3PlayerApp* app = malloc(sizeof(Mp3PlayerApp));
    if(!app) {
        return -1;
    }
    memset(app, 0, sizeof(*app));
    app->running = true;
    app->view = PlayerViewList;

    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->event_queue = furi_message_queue_alloc(16, sizeof(AppEvent));

    settings_load(&app->settings);
    playlist_init(&app->playlist, furi_hal_random_get());
    playlist_set_shuffle(&app->playlist, app->settings.shuffle);
    app->playlist.repeat_mode = app->settings.repeat_mode;

    if(playlist_scan_dir(&app->playlist, app->settings.music_dir) < 0 &&
       strcmp(app->settings.music_dir, MP3_DEFAULT_MUSIC_DIR) != 0) {
        playlist_scan_dir(&app->playlist, MP3_DEFAULT_MUSIC_DIR);
        strlcpy(app->settings.music_dir, MP3_DEFAULT_MUSIC_DIR, sizeof(app->settings.music_dir));
    }

    audio_pwm_init(&app->audio);
    app->decoder = mp3_decoder_alloc(&app->audio, decoder_event_callback, app);
    if(!app->decoder) {
        FURI_LOG_E(MP3_PLAYER_TAG, "Out of memory allocating decoder");
        playlist_free(&app->playlist);
        furi_message_queue_free(app->event_queue);
        furi_mutex_free(app->mutex);
        free(app);
        return -1;
    }
    mp3_decoder_set_volume(app->decoder, app->settings.volume);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, render_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    app->ui_timer = furi_timer_alloc(timer_callback, FuriTimerTypePeriodic, app);
    furi_timer_start(app->ui_timer, furi_ms_to_ticks(200));

    AppEvent event;
    while(app->running) {
        if(furi_message_queue_get(app->event_queue, &event, 100) == FuriStatusOk) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            if(event.type == AppEventTypeInput) {
                if(app->view == PlayerViewList) {
                    handle_list_input(app, &event.data.input);
                } else {
                    handle_player_input(app, &event.data.input);
                }
            } else if(event.type == AppEventTypeAudio) {
                handle_audio_event(app, event.data.audio);
            } else if(event.type == AppEventTypeTick) {
                app->ui_tick++;
            }
            bool do_browse = app->browse_requested;
            app->browse_requested = false;
            furi_mutex_release(app->mutex);

            if(do_browse) {
                open_momentum_file_browser(app);
            }

            view_port_update(app->view_port);
        }
    }

    /* Persist settings and clean up in strict reverse order */
    settings_save(&app->settings);

    furi_timer_stop(app->ui_timer);
    furi_timer_free(app->ui_timer);

    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);

    mp3_decoder_stop(app->decoder);
    mp3_decoder_free(app->decoder);
    audio_pwm_stop(&app->audio);

    playlist_free(&app->playlist);
    furi_message_queue_free(app->event_queue);
    furi_mutex_free(app->mutex);
    free(app);

    return 0;
}
