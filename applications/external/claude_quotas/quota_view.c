#include "quota_view.h"

#include <stdio.h>
#include <string.h>

static const char* pick(const QuotaState* state, const char* english, const char* french) {
    return state->french ? french : english;
}

static const char* error_text(const QuotaState* state) {
    switch(state->error) {
    case QuotaErrorBoardSetup:
        return pick(state, "Set up Devboard", "Devboard a regler");
    case QuotaErrorWifi:
        return pick(state, "No Wi-Fi", "Pas de Wi-Fi");
    case QuotaErrorClock:
        return pick(state, "No network time", "Heure absente");
    case QuotaErrorRelay:
        return pick(state, "Relay offline", "Relais absent");
    case QuotaErrorToken:
        return pick(state, "Token refused", "Jeton refuse");
    case QuotaErrorClaude:
        return pick(state, "Claude offline", "Claude absent");
    case QuotaErrorSignIn:
        return pick(state, "Sign in to Claude", "Connecte Claude");
    case QuotaErrorName:
        return pick(state, "DNS error", "Erreur DNS");
    case QuotaErrorCertificate:
        return pick(state, "Bad certificate", "Certificat refuse");
    case QuotaErrorAnswer:
        return pick(state, "Not a relay", "Pas un relais");
    default:
        return pick(state, "Relay error", "Erreur relais");
    }
}

static const char* status_text(const QuotaState* state) {
    if(!state->port_open) {
        return state->wifi ? pick(state, "GPIO busy", "GPIO occupe") :
                             pick(state, "Close qFlipper", "Ferme qFlipper");
    }
    if(!state->linked) {
        return state->wifi ? pick(state, "No Devboard", "Sans Devboard") :
                             pick(state, "Start PC relay", "Lance le relais");
    }
    if(state->error != QuotaErrorNone) return error_text(state);
    if(!state->has_reading || state->waiting) return pick(state, "Please wait...", "Patiente...");
    if(state->reading.demo) return pick(state, "Demo mode", "Mode demo");
    if(state->reading.windows[0].used_percent < 0 && state->reading.windows[1].used_percent < 0 &&
       state->reading.model_count == 0) {
        return pick(state, "No plan limits", "Aucun quota");
    }
    return state->wifi ? pick(state, "Live via Wi-Fi", "Direct Wi-Fi") :
                         pick(state, "Live via USB", "Direct USB");
}

static void format_age(char* buffer, size_t size, const QuotaState* state) {
    const uint32_t minutes = (state->elapsed + state->reading.age_seconds) / 60;
    char age[8];
    if(minutes >= 60 * 24) {
        snprintf(age, sizeof(age), "%s", state->french ? ">1j" : ">1d");
    } else if(minutes >= 60) {
        snprintf(age, sizeof(age), "%uh", (unsigned)(minutes / 60));
    } else if(minutes > 0) {
        snprintf(age, sizeof(age), "%um", (unsigned)minutes);
    } else {
        snprintf(age, sizeof(age), "<1m");
    }
    snprintf(buffer, size, state->french ? "il y a %s" : "%s ago", age);
}

static bool reset_passed(const QuotaState* state, const QuotaWindow* window) {
    return window->reset_seconds >= 0 && state->elapsed >= (uint32_t)window->reset_seconds;
}

static void
    format_reset(char* buffer, size_t size, const QuotaState* state, const QuotaWindow* window) {
    if(window->reset_seconds < 0) {
        snprintf(buffer, size, "--");
        return;
    }

    const uint32_t seconds = window->reset_seconds - state->elapsed;
    if(seconds < 60) {
        snprintf(buffer, size, "< 1 min");
        return;
    }
    // Rounded up: the limit is never announced as reset before it is.
    const unsigned minutes = (seconds + 59) / 60;
    const unsigned hours = minutes / 60;
    if(hours >= 24) {
        const char day = state->french ? 'j' : 'd';
        snprintf(buffer, size, "%u%c %uh %02u", hours / 24, day, hours % 24, minutes % 60);
    } else if(hours > 0) {
        snprintf(buffer, size, "%uh %02u", hours, minutes % 60);
    } else {
        snprintf(buffer, size, "%u min", minutes);
    }
}

static int visible_percent(const QuotaState* state, const QuotaWindow* window) {
    if(state->show_used) return window->used_percent;
    return window->used_percent >= 100 ? 0 : 100 - window->used_percent;
}

static void build_row(
    QuotaView* view,
    size_t row,
    const char* label,
    const QuotaState* state,
    const QuotaWindow* window) {
    char* value = view->rows[row].value;
    const size_t size = sizeof(view->rows[row].value);
    snprintf(view->rows[row].label, sizeof(view->rows[row].label), "%s", label);
    view->rows[row].show_bar = !state->details;

    if(!state->has_reading) {
        snprintf(value, size, "--");
    } else if(window->used_percent < 0) {
        snprintf(value, size, "%s", pick(state, "No data", "Inconnu"));
    } else if(reset_passed(state, window)) {
        // The percentage was for the previous period.
        snprintf(value, size, "%s", pick(state, "Checking", "A verifier"));
    } else if(state->details) {
        format_reset(value, size, state, window);
    } else {
        const int percent = visible_percent(state, window);
        snprintf(value, size, "%d%%", percent);
        view->rows[row].bar = ((percent > 100 ? 100 : percent) * QUOTA_BAR_WIDTH + 50) / 100;
    }
}

uint8_t quota_view_pages(const QuotaState* state) {
    if(!state->has_reading) return 1;
    return 1 + (state->reading.model_count + QUOTA_ROWS - 1) / QUOTA_ROWS;
}

void quota_view_build(QuotaView* view, const QuotaState* state) {
    const QuotaReading* reading = &state->reading;
    // Clears the bytes after each string too, so that views can be compared.
    memset(view, 0, sizeof(*view));

    view->pages = quota_view_pages(state);
    view->page = state->page < view->pages ? state->page : 0;
    snprintf(
        view->title,
        sizeof(view->title),
        "%s",
        view->page == 0 ? "Claude" : pick(state, "Models", "Modeles"));
    snprintf(
        view->mode,
        sizeof(view->mode),
        "%s",
        state->details   ? pick(state, "Resets in", "Reset dans") :
        state->show_used ? pick(state, "Used", "Utilise") :
                           pick(state, "Remaining", "Restant"));

    if(view->page == 0) {
        build_row(view, 0, pick(state, "5 h session", "Session 5 h"), state, &reading->windows[0]);
        build_row(view, 1, pick(state, "Weekly", "Semaine"), state, &reading->windows[1]);
    } else {
        for(size_t row = 0; row < QUOTA_ROWS; row++) {
            const size_t index = (view->page - 1) * QUOTA_ROWS + row;
            if(index >= reading->model_count) break;
            build_row(
                view, row, reading->models[index].name, state, &reading->models[index].window);
        }
    }

    const bool problem = !state->port_open || !state->linked || state->error != QuotaErrorNone;
    const bool waiting = !problem && (state->waiting || !state->has_reading);
    view->link = problem ? QuotaLinkProblem : waiting ? QuotaLinkWaiting : QuotaLinkLive;
    view->old = state->has_reading && view->link != QuotaLinkLive;
    snprintf(view->status, sizeof(view->status), "%s", status_text(state));
    if(view->old) {
        // Say how old the values are instead of showing the key hint.
        format_age(view->hint, sizeof(view->hint), state);
    } else {
        // What OK shows next.
        snprintf(
            view->hint,
            sizeof(view->hint),
            "OK %s",
            state->details   ? "Quota" :
            state->show_used ? "Reset" :
                               pick(state, "Used", "Utilise"));
    }
}

static void draw_pages(Canvas* canvas, const QuotaView* view) {
    // One square per page between two arrows, in the middle of the title bar.
    const int32_t left = 61 - view->pages * 3;
    for(int32_t i = 0; i < 3; i++) {
        canvas_draw_line(canvas, left - 4 + i, 5 - i, left - 4 + i, 5 + i);
        const int32_t right = left + view->pages * 6 + 3 - i;
        canvas_draw_line(canvas, right, 5 - i, right, 5 + i);
    }
    for(int32_t i = 0; i < view->pages; i++) {
        const int32_t x = left + i * 6 + 1;
        if(i == view->page) {
            canvas_draw_box(canvas, x, 3, 5, 5);
        } else {
            canvas_draw_box(canvas, x + 1, 4, 3, 3);
        }
    }
}

/* A long model name is cut rather than drawn over the value. */
static void draw_label(Canvas* canvas, int32_t y, const char* text, int32_t width) {
    char label[sizeof(((QuotaView*)0)->rows[0].label)];
    snprintf(label, sizeof(label), "%s", text);
    for(size_t length = strlen(label); length > 0 && canvas_string_width(canvas, label) > width;) {
        label[--length] = '\0';
    }
    canvas_draw_str(canvas, 4, y, label);
}

static void draw_bar(Canvas* canvas, int32_t y, uint8_t width, bool old) {
    canvas_draw_rframe(canvas, 4, y, QUOTA_BAR_WIDTH + 4, 7, 2);
    if(!old) {
        if(width > 0) canvas_draw_box(canvas, 6, y + 2, width, 3);
        return;
    }
    for(int32_t x = 0; x < width; x++) {
        for(int32_t line = x % 2; line < 3; line += 2) {
            canvas_draw_dot(canvas, 6 + x, y + 2 + line);
        }
    }
}

static void draw_link(Canvas* canvas, uint8_t link) {
    if(link == QuotaLinkProblem) {
        canvas_draw_box(canvas, 4, 55, 2, 4);
        canvas_draw_box(canvas, 4, 60, 2, 2);
    } else if(link == QuotaLinkWaiting) {
        canvas_draw_rframe(canvas, 3, 56, 5, 5, 1);
    } else {
        canvas_draw_box(canvas, 3, 56, 5, 5);
    }
}

void quota_view_draw(Canvas* canvas, const QuotaView* view) {
    canvas_clear(canvas);
    canvas_draw_box(canvas, 0, 0, 128, 12);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 4, 9, view->title);
    if(view->pages > 1) draw_pages(canvas, view);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 124, 9, AlignRight, AlignBottom, view->mode);
    canvas_set_color(canvas, ColorBlack);

    for(size_t i = 0; i < QUOTA_ROWS; i++) {
        if(view->rows[i].label[0] == '\0') continue;
        const int32_t y = i == 0 ? 21 : 41;
        canvas_set_font(canvas, FontPrimary);
        const int32_t value_width = canvas_string_width(canvas, view->rows[i].value);
        canvas_draw_str_aligned(canvas, 124, y, AlignRight, AlignBottom, view->rows[i].value);
        canvas_set_font(canvas, FontSecondary);
        draw_label(canvas, y, view->rows[i].label, 116 - value_width);
        if(view->rows[i].show_bar) {
            draw_bar(canvas, y + 3, view->rows[i].bar, view->old);
        } else {
            canvas_draw_line(canvas, 4, y + 5, 123, y + 5);
        }
    }

    canvas_draw_line(canvas, 0, 53, 127, 53);
    draw_link(canvas, view->link);
    canvas_draw_str(canvas, 11, 62, view->status);
    canvas_draw_str_aligned(canvas, 124, 62, AlignRight, AlignBottom, view->hint);
}
