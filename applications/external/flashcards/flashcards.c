/* Flashcards: Karteikarten auf dem Flipper Zero. */
#include "deck.h"
#include "lang.h"
#include "qr.h"
#include "srs.h"
#include "text.h"

#include <dialogs/dialogs.h>
#include <furi.h>
#include <furi_hal_random.h>
#include <furi_hal_rtc.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SETTINGS_PATH  FLASHCARDS_DIR "/einstellungen.bin"
#define SETTINGS_MAGIC 0x3153424D /* "MBS1" */

/* Vor dem 1.1.2026 gab es diese App nicht: Dann ist die Uhr des Flippers nicht gestellt. */
#define CLOCK_EARLIEST 1767225600

#define MAX_DECKS  208 /* mit den drei Menuezeilen muss die Liste in uint8_t passen */
#define DECKS_STEP 16
#define DECKS_HEAP (40 * 1024) /* bleibt fuer den geoeffneten Stapel frei */
#define MAX_LINES  160
#define TEXT_SIZE  (2 * DECK_FIELD_MAX + 16)

#define SCREEN_W    128
#define SCREEN_H    64
#define BODY_TOP    4
#define BAR_H       11
#define BODY_BOTTOM (SCREEN_H - BAR_H - 1)

typedef enum {
    ScreenLoading,
    ScreenLanguage,
    ScreenList,
    ScreenGet,
    ScreenOverview,
    ScreenMenu,
    ScreenStats,
    ScreenSettings,
    ScreenCard,
    ScreenDone,
    ScreenMessage,
    ScreenConfirm,
} Screen;

typedef enum {
    ActionNone,
    ActionReset,
    ActionDelete,
    ActionReplace,
} Action;

typedef struct {
    char file[DECK_FILE_MAX];
    char title[DECK_TITLE_MAX];
} DeckEntry;

typedef struct {
    uint32_t magic;
    uint16_t new_per_day;
    uint8_t swap_sides;
    uint8_t bold;
    uint8_t keep_light;
    uint8_t language; /* Language */
    uint8_t reserved[2];
} Settings;

typedef struct {
    bool available;
    uint32_t index;
    Srs srs;
    DayStats stats;
    uint16_t answered;
    uint16_t correct;
} Undo;

typedef struct {
    FuriMutex* mutex; /* schuetzt alles, was der Draw-Callback liest */
    FuriMessageQueue* queue;
    Gui* gui;
    ViewPort* view_port;
    Storage* storage;
    DialogsApp* dialogs;
    NotificationApp* notifications;

    Screen screen;
    bool running;
    volatile bool exit_requested; /* von aussen beendet */
    Settings settings;
    TextStyle ui; /* Menues */
    TextStyle body; /* Kartentext */

    DeckEntry* entries;
    uint8_t entry_count;
    uint8_t entry_room; /* so viele passen in entries */
    bool entries_cut; /* nicht alle Stapel passten in die Liste */
    bool cut_shown;
    uint8_t selected;
    uint8_t menu_selected;

    Deck* deck;
    DeckCounts counts;
    DeckStats deck_stats;

    char* text;
    size_t answer_at;
    TextLine* lines;
    uint16_t line_count;
    uint16_t scroll;
    bool layout_ready;
    bool revealed;
    int32_t card;
    Grade grade;
    uint16_t answered;
    uint16_t correct;
    Undo undo;

    const char* message_title;
    char message[160];
    Screen message_return;
    Action action;
    char import_path[256];
} App;

/* ---------- Zeichnen ---------- */

static void draw_text(Canvas* c, App* app, int32_t x, int32_t y, const char* s, bool inverted) {
    text_draw(c, &app->ui, x, y, s, strlen(s), inverted);
}

static void
    draw_centered(Canvas* c, App* app, int32_t x, int32_t y, const char* s, bool inverted) {
    draw_text(c, app, x - text_width(&app->ui, s, strlen(s)) / 2, y, s, inverted);
}

/* Kuerzt mit "..." auf die angegebene Breite. */
static void draw_fitted(
    Canvas* c,
    App* app,
    int32_t x,
    int32_t y,
    const char* s,
    uint16_t width,
    bool inverted) {
    const size_t len = strlen(s);
    if(text_width(&app->ui, s, len) <= width) {
        text_draw(c, &app->ui, x, y, s, len, inverted);
        return;
    }
    const uint16_t dots = text_width(&app->ui, "...", 3);
    const char* p = s;
    const char* fit = s;
    while(*p) {
        text_next(&p, s + len);
        if(text_width(&app->ui, s, (size_t)(p - s)) + dots > width) break;
        fit = p;
    }
    const size_t n = (size_t)(fit - s);
    text_draw(c, &app->ui, x, y, s, n, inverted);
    draw_text(c, app, x + text_width(&app->ui, s, n), y, "...", inverted);
}

static void draw_title(Canvas* c, App* app, const char* title) {
    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, 0, 0, SCREEN_W, 13);
    draw_fitted(c, app, 4, 10, title, SCREEN_W - 8, true);
}

static void
    draw_row(Canvas* c, App* app, uint8_t row, const char* label, const char* value, bool on) {
    const int32_t top = 15 + row * 12;
    uint16_t room = SCREEN_W - 12;
    if(on) {
        canvas_set_color(c, ColorBlack);
        canvas_draw_rbox(c, 0, top, SCREEN_W - 4, 12, 2);
    }
    if(value) {
        const uint16_t w = text_width(&app->ui, value, strlen(value));
        draw_text(c, app, SCREEN_W - 8 - w, top + 9, value, on);
        room = (uint16_t)(room - w - 4);
    }
    draw_fitted(c, app, 4, top + 9, label, room, on);
    canvas_set_color(c, ColorBlack);
}

static uint8_t first_row(uint8_t selected, uint8_t count) {
    if(count <= 4 || selected < 2) return 0;
    const uint8_t last = count - 4;
    const uint8_t first = selected - 1;
    return first > last ? last : first;
}

static void draw_scrollbar(Canvas* c, int32_t top, int32_t bottom, uint16_t pos, uint16_t total) {
    if(total < 2) return;
    const int32_t track = bottom - top;
    int32_t size = track / total;
    if(size < 6) size = 6;
    const int32_t y = top + (track - size) * pos / (total - 1);
    canvas_set_color(c, ColorBlack);
    for(int32_t i = top; i < bottom; i += 3)
        canvas_draw_dot(c, SCREEN_W - 2, i);
    canvas_draw_box(c, SCREEN_W - 3, y, 3, (size_t)size);
}

static uint8_t list_size(const App* app) {
    return app->entry_count + 3;
}

static void draw_list(Canvas* c, App* app) {
    draw_title(c, app, app->entry_count ? "Flashcards" : tr(StrTitleEmpty));
    const uint8_t total = list_size(app);
    const uint8_t first = first_row(app->selected, total);
    for(uint8_t row = 0; row < 4 && first + row < total; row++) {
        const uint8_t i = first + row;
        const char* label = i < app->entry_count ? app->entries[i].title :
                                                   tr((StrId)(StrRowGet + i - app->entry_count));
        draw_row(c, app, row, label, NULL, i == app->selected);
    }
    if(total > 4) draw_scrollbar(c, 15, 63, app->selected, total);
}

static void draw_bar(Canvas* c, App* app, const char* left, const char* right) {
    canvas_set_color(c, ColorBlack);
    canvas_draw_line(c, 0, SCREEN_H - BAR_H, SCREEN_W - 1, SCREEN_H - BAR_H);
    if(left) draw_text(c, app, 2, SCREEN_H - 2, left, false);
    if(right) {
        const uint16_t w = text_width(&app->ui, right, strlen(right));
        draw_text(c, app, SCREEN_W - 2 - w, SCREEN_H - 2, right, false);
    }
}

static void draw_overview(Canvas* c, App* app) {
    const char* const labels[3] = {tr(StrNew), tr(StrLearn), tr(StrDue)};
    const uint16_t values[3] = {app->counts.fresh, app->counts.learning, app->counts.review};
    char buf[32];
    draw_title(c, app, app->deck->title);
    for(uint8_t i = 0; i < 3; i++) {
        const int32_t x = 1 + i * 43;
        canvas_set_color(c, ColorBlack);
        canvas_draw_rframe(c, x, 17, 40, 32, 3);
        snprintf(buf, sizeof(buf), "%u", values[i]);
        canvas_set_font(c, FontBigNumbers);
        canvas_draw_str_aligned(c, x + 20, 20, AlignCenter, AlignTop, buf);
        canvas_set_font(c, FontSecondary);
        draw_centered(c, app, x + 20, 46, labels[i], false);
    }
    const bool work = app->counts.fresh || app->counts.learning || app->counts.review;
    draw_bar(c, app, tr(work ? StrBarStudy : StrBarDoneToday), tr(StrBarMore));
}

#define MENU_ROWS 3

static void draw_menu(Canvas* c, App* app) {
    draw_title(c, app, app->deck->title);
    for(uint8_t i = 0; i < MENU_ROWS; i++)
        draw_row(c, app, i, tr((StrId)(StrRowStats + i)), NULL, i == app->menu_selected);
}

static void draw_stats(Canvas* c, App* app) {
    const DeckStats* s = &app->deck_stats;
    const uint32_t values[5] = {s->fresh, s->learning, s->mature, s->tomorrow, s->week};
    char buf[32];
    snprintf(buf, sizeof(buf), tr(StrBarCards), (unsigned long)app->deck->count);
    draw_title(c, app, buf);
    canvas_set_color(c, ColorBlack);
    for(uint8_t i = 0; i < 5; i++) {
        const int32_t y = 22 + i * 10;
        draw_text(c, app, 4, y, tr((StrId)(StrStatNew + i)), false);
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)values[i]);
        draw_text(c, app, SCREEN_W - 4 - text_width(&app->ui, buf, strlen(buf)), y, buf, false);
    }
}

/* Links die Schritte, rechts der QR-Code zur Webseite des Konverters. */
static void draw_get(Canvas* c, App* app) {
    const int32_t size = QR_SIZE * 2;
    const int32_t left = SCREEN_W - size - 3;
    const int32_t top = (SCREEN_H - size) / 2;
    TextLine lines[7];
    const char* steps = tr(StrGetSteps);
    const size_t n = text_layout(&app->ui, steps, (uint8_t)(left - 6), lines, 7);
    for(size_t i = 0; i < n; i++)
        text_draw(c, &app->ui, 1, 8 + (int32_t)i * 9, steps + lines[i].start, lines[i].len, false);
    canvas_set_color(c, ColorBlack);
    for(int32_t y = 0; y < QR_SIZE; y++) {
        for(int32_t x = 0; x < QR_SIZE; x++) {
            if((qr_rows[y] >> x) & 1) canvas_draw_box(c, left + x * 2, top + y * 2, 2, 2);
        }
    }
}

static void draw_language(Canvas* c, App* app) {
    draw_title(c, app, "Language / Sprache");
    draw_row(c, app, 0, "English", NULL, app->menu_selected == 0);
    draw_row(c, app, 1, "Deutsch", NULL, app->menu_selected == 1);
}

#define SETTINGS_ROWS 5

static void draw_settings(Canvas* c, App* app) {
    char number[8];
    snprintf(number, sizeof(number), "%u", app->settings.new_per_day);
    const char* const values[SETTINGS_ROWS] = {
        number,
        tr(app->settings.swap_sides ? StrBackFront : StrFrontBack),
        tr(app->settings.bold ? StrFontBold : StrFontNormal),
        tr(app->settings.keep_light ? StrLightOn : StrLightAuto),
        tr(StrLanguageName),
    };
    draw_title(c, app, tr(StrRowSettings));
    const uint8_t first = first_row(app->menu_selected, SETTINGS_ROWS);
    for(uint8_t row = 0; row < 4; row++) {
        const uint8_t i = first + row;
        draw_row(c, app, row, tr((StrId)(StrRowPerDay + i)), values[i], i == app->menu_selected);
    }
    draw_scrollbar(c, 15, 63, app->menu_selected, SETTINGS_ROWS);
}

static void format_wait(const Srs* before, Grade grade, SrsClock now, char* out, size_t size) {
    Srs s = *before;
    srs_answer(&s, grade, now, 0);
    if(srs_is_learning(&s)) {
        snprintf(out, size, tr(StrWaitMinutes), srs_learning_wait(&s, now));
    } else if(s.ivl < 60) {
        snprintf(out, size, tr(StrWaitDays), s.ivl);
    } else if(s.ivl < 365) {
        snprintf(out, size, tr(StrWaitMonths), (s.ivl + 15) / 30);
    } else {
        const unsigned tenths = (s.ivl * 10U + 182) / 365;
        snprintf(out, size, tr(StrWaitYears), tenths / 10, tenths % 10);
    }
}

static SrsClock clock_now(void) {
    return srs_clock(furi_hal_rtc_get_timestamp());
}

static void draw_grade_icon(Canvas* c, Grade grade, int32_t x, int32_t y) {
    switch(grade) {
    case GradeAgain:
        canvas_draw_line(c, x, y, x + 4, y + 4);
        canvas_draw_line(c, x, y + 4, x + 4, y);
        break;
    case GradeHard:
        canvas_draw_line(c, x, y + 3, x + 1, y + 2);
        canvas_draw_line(c, x + 2, y + 3, x + 3, y + 3);
        canvas_draw_line(c, x + 4, y + 2, x + 4, y + 2);
        break;
    default:
        for(int32_t i = 0; i < (grade == GradeEasy ? 2 : 1); i++) {
            const int32_t left = x + i * 5 - (grade == GradeEasy ? 3 : 0);
            canvas_draw_line(c, left, y + 2, left + 1, y + 4);
            canvas_draw_line(c, left + 1, y + 4, left + 4, y);
        }
    }
}

static void draw_grades(Canvas* c, App* app) {
    const int32_t top = SCREEN_H - BAR_H;
    char wait[16];
    char label[32];
    int32_t x = 0;
    canvas_set_color(c, ColorBlack);
    canvas_draw_line(c, 0, top, SCREEN_W - 1, top);
    format_wait(
        &deck_card(app->deck, app->card)->srs, app->grade, clock_now(), wait, sizeof(wait));
    for(uint8_t g = 0; g < GradeCount; g++) {
        const bool on = g == app->grade;
        const int32_t w = on ? 65 : 21;
        canvas_set_color(c, ColorBlack);
        if(on) {
            canvas_draw_box(c, x, top, w, BAR_H);
            snprintf(label, sizeof(label), "%s: %s", tr((StrId)(StrAgain + g)), wait);
            draw_centered(c, app, x + w / 2, SCREEN_H - 2, label, true);
        } else {
            draw_grade_icon(c, (Grade)g, x + 8, top + 4);
        }
        x += w;
    }
}

static uint16_t max_scroll(const App* app) {
    int32_t room = BODY_BOTTOM - BODY_TOP;
    uint16_t first = app->line_count;
    while(first > 0 && room >= app->lines[first - 1].height) {
        room -= app->lines[first - 1].height;
        first--;
    }
    /* Eine Zeile muss immer sichtbar bleiben. */
    return first == app->line_count && first ? first - 1 : first;
}

static void layout_card(App* app) {
    const char cut = app->text[app->answer_at];
    if(!app->revealed) app->text[app->answer_at] = '\0';
    app->line_count =
        (uint16_t)text_layout(&app->body, app->text, SCREEN_W - 6, app->lines, MAX_LINES);
    app->text[app->answer_at] = cut;
    app->scroll = 0;
    if(app->revealed) {
        /* Passt nicht alles auf den Schirm, dann direkt zur Antwort springen. */
        const uint16_t last = max_scroll(app);
        uint16_t line = 0;
        while(line < app->line_count && !app->lines[line].separator)
            line++;
        app->scroll = line < last ? line : last;
    }
    app->layout_ready = true;
}

static void draw_card(Canvas* c, App* app) {
    text_style_prepare(&app->body, c, app->settings.bold);
    if(!app->layout_ready) layout_card(app);

    int32_t y = BODY_TOP;
    for(uint16_t i = app->scroll; i < app->line_count; i++) {
        const TextLine* line = &app->lines[i];
        if(y + line->height > BODY_BOTTOM + 1) break;
        if(line->separator) {
            canvas_set_color(c, ColorBlack);
            for(int32_t x = 2; x < SCREEN_W - 6; x += 4)
                canvas_draw_line(c, x, y + 2, x + 1, y + 2);
        } else {
            const int32_t base = y + (line->height == 17 ? 14 : line->height - 2);
            text_draw(c, &app->body, 2, base, app->text + line->start, line->len, false);
        }
        y += line->height;
    }
    const uint16_t last = max_scroll(app);
    if(last) draw_scrollbar(c, BODY_TOP + 1, BODY_BOTTOM, app->scroll, last + 1);

    /* Fortschritt des Lerntags als Balken am oberen Rand */
    canvas_set_font(c, FontSecondary);
    canvas_set_color(c, ColorBlack);
    const uint32_t left = (uint32_t)app->counts.fresh + app->counts.learning + app->counts.review;
    const uint32_t total = left + app->answered;
    canvas_draw_line(c, 0, 0, SCREEN_W - 1, 0);
    if(total) canvas_draw_box(c, 0, 0, SCREEN_W * app->answered / total, 3);

    if(app->revealed) {
        draw_grades(c, app);
    } else {
        char buf[24];
        snprintf(buf, sizeof(buf), tr(StrBarLeft), (unsigned long)left);
        draw_bar(c, app, buf, tr(StrBarAnswer));
    }
}

static void draw_done(Canvas* c, App* app) {
    char buf[48];
    draw_title(c, app, app->deck->title);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, 19, AlignCenter, AlignTop, tr(StrWellDone));
    canvas_set_font(c, FontSecondary);
    if(app->answered) {
        snprintf(
            buf, sizeof(buf), tr(StrResult), app->answered, app->correct * 100U / app->answered);
    }
    draw_centered(c, app, 64, 42, app->answered ? buf : tr(StrNothingDue), false);
    draw_bar(c, app, app->undo.available ? tr(StrBarUndo) : NULL, tr(StrBarFinish));
}

static void draw_message(Canvas* c, App* app) {
    TextLine lines[4];
    draw_title(c, app, app->message_title);
    const size_t n = text_layout(&app->ui, app->message, SCREEN_W - 8, lines, 4);
    for(size_t i = 0; i < n; i++)
        text_draw(
            c,
            &app->ui,
            4,
            22 + (int32_t)i * 9,
            app->message + lines[i].start,
            lines[i].len,
            false);
    if(app->screen == ScreenConfirm) {
        draw_bar(c, app, tr(StrBarCancel), tr(StrBarYes));
    } else {
        draw_bar(c, app, NULL, tr(StrBarOk));
    }
}

static void draw_callback(Canvas* c, void* context) {
    App* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(c);
    text_style_prepare(&app->ui, c, false);
    switch(app->screen) {
    case ScreenLoading:
        draw_centered(c, app, 64, 36, tr(StrLoading), false);
        break;
    case ScreenLanguage:
        draw_language(c, app);
        break;
    case ScreenList:
        draw_list(c, app);
        break;
    case ScreenGet:
        draw_get(c, app);
        break;
    case ScreenOverview:
        draw_overview(c, app);
        break;
    case ScreenMenu:
        draw_menu(c, app);
        break;
    case ScreenStats:
        draw_stats(c, app);
        break;
    case ScreenSettings:
        draw_settings(c, app);
        break;
    case ScreenCard:
        draw_card(c, app);
        break;
    case ScreenDone:
        draw_done(c, app);
        break;
    case ScreenMessage:
    case ScreenConfirm:
        draw_message(c, app);
        break;
    }
    furi_mutex_release(app->mutex);
}

static void input_callback(InputEvent* event, void* context) {
    App* app = context;
    if(event->type == InputTypeShort || event->type == InputTypeRepeat ||
       event->type == InputTypeLong) {
        furi_message_queue_put(app->queue, event, 0);
    }
}

/* Ein anderes Programm (Handy-App, PC) will die App schliessen. Der Lernstand ist nach
   jeder Antwort gespeichert, also reicht es, die Hauptschleife zu wecken. */
static bool signal_callback(uint32_t signal, void* arg, void* context) {
    UNUSED(arg);
    if(signal != FuriSignalExit) return false;
    App* app = context;
    const InputEvent wake = {.type = InputTypeRelease};
    app->exit_requested = true;
    furi_message_queue_put(app->queue, &wake, 0);
    return true;
}

/* ---------- Zustandswechsel (Haupt-Thread) ---------- */

/* Nie mit gehaltenem Mutex aufrufen: Der Draw-Callback wartet sonst auf uns
   und view_port_update auf ihn. */
static void show(App* app, Screen screen) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->screen = screen;
    furi_mutex_release(app->mutex);
    view_port_update(app->view_port);
}

static void show_text(App* app, const char* title, const char* text, Screen next) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->message_title = title;
    strlcpy(app->message, text, sizeof(app->message));
    app->message_return = next;
    furi_mutex_release(app->mutex);
    show(app, ScreenMessage);
}

static void show_message(App* app, StrId title, StrId text, Screen next) {
    show_text(app, tr(title), tr(text), next);
}

static void ask(App* app, StrId title, StrId text, Action action, Screen back) {
    app->action = action;
    show_message(app, title, text, back);
    show(app, ScreenConfirm);
}

static void settings_load(App* app) {
    File* file = storage_file_alloc(app->storage);
    Settings s;
    app->settings = (Settings){.magic = SETTINGS_MAGIC, .new_per_day = 20};
    if(storage_file_open(file, SETTINGS_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_read(file, &s, sizeof(s)) == sizeof(s) && s.magic == SETTINGS_MAGIC) {
        app->settings = s;
        if(app->settings.language >= LanguageCount) app->settings.language = LanguageUnset;
    }
    storage_file_close(file);
    storage_file_free(file);
    strings_set_language(app->settings.language);
}

static void settings_save(App* app) {
    File* file = storage_file_alloc(app->storage);
    if(storage_file_open(file, SETTINGS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS))
        storage_file_write(file, &app->settings, sizeof(Settings));
    storage_file_close(file);
    storage_file_free(file);
}

static bool reserve_entry(App* app) {
    if(app->entry_count < app->entry_room) return true;
    const size_t need = (app->entry_room + DECKS_STEP) * sizeof(DeckEntry);
    if(app->entry_room + DECKS_STEP > MAX_DECKS) return false;
    if(app->entry_room && memmgr_get_free_heap() < need + DECKS_HEAP) return false;
    app->entries = realloc(app->entries, need);
    app->entry_room += DECKS_STEP;
    return true;
}

/* Nur auf ScreenLoading aufrufen, denn hier wird ohne Mutex geschrieben. */
static void scan_decks(App* app) {
    char name[DECK_FILE_MAX + 1];
    FileInfo info;
    app->entry_count = 0;
    app->entries_cut = false;
    File* dir = storage_file_alloc(app->storage);
    if(storage_dir_open(dir, FLASHCARDS_DIR)) {
        while(storage_dir_read(dir, &info, name, sizeof(name))) {
            if((info.flags & FSF_DIRECTORY) || strlen(name) >= DECK_FILE_MAX) continue;
            if(!deck_is_supported(name)) continue;
            if(!reserve_entry(app)) {
                app->entries_cut = true;
                break;
            }
            strlcpy(app->entries[app->entry_count++].file, name, DECK_FILE_MAX);
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);

    for(uint8_t i = 0; i < app->entry_count; i++) {
        DeckEntry* e = &app->entries[i];
        deck_read_title(app->storage, e->file, e->title, sizeof(e->title));
    }
    for(uint8_t i = 1; i < app->entry_count; i++) {
        for(uint8_t j = i; j > 0; j--) {
            if(strcasecmp(app->entries[j - 1].title, app->entries[j].title) <= 0) break;
            const DeckEntry swap = app->entries[j];
            app->entries[j] = app->entries[j - 1];
            app->entries[j - 1] = swap;
        }
    }
    if(app->selected >= list_size(app)) app->selected = 0;
}

static void go_to_list(App* app) {
    show(app, ScreenLoading);
    if(app->deck) {
        app->body.extra = NULL;
        deck_free(app->deck);
        app->deck = NULL;
    }
    scan_decks(app);
    if(app->entries_cut && !app->cut_shown) {
        char text[128];
        app->cut_shown = true;
        snprintf(text, sizeof(text), tr(StrMsgManyDecks), app->entry_count);
        show_text(app, tr(StrManyDecks), text, ScreenList);
    } else {
        show(app, ScreenList);
    }
}

static void go_to_overview(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->counts = deck_counts(app->deck, clock_now(), app->settings.new_per_day);
    furi_mutex_release(app->mutex);
    show(app, ScreenOverview);
}

static void open_deck(App* app, const char* file_name) {
    show(app, ScreenLoading);
    app->deck = deck_alloc(app->storage);
    const DeckError error = deck_open(app->deck, file_name, clock_now());
    if(error != DeckOk) {
        deck_free(app->deck);
        app->deck = NULL;
        show_message(
            app,
            StrFailed,
            error == DeckErrorOpen  ? StrMsgOpen :
            error == DeckErrorEmpty ? StrMsgEmpty :
                                      StrMsgSave,
            ScreenList);
        return;
    }
    app->body.extra = &app->deck->glyphs;
    app->answered = 0;
    app->correct = 0;
    app->undo.available = false;
    go_to_overview(app);
    if(app->deck->truncated) {
        char text[128];
        snprintf(text, sizeof(text), tr(StrMsgTruncated), (unsigned long)app->deck->count);
        show_text(app, tr(StrBigDeck), text, ScreenOverview);
    }
}

static void show_card(App* app, int32_t index) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->card = index;
    deck_read_card(
        app->deck,
        (uint32_t)index,
        app->settings.swap_sides,
        app->text,
        TEXT_SIZE,
        &app->answer_at);
    app->revealed = false;
    app->grade = GradeGood;
    app->layout_ready = false;
    furi_mutex_release(app->mutex);
    show(app, ScreenCard);
}

static void next_card(App* app) {
    const SrsClock now = clock_now();
    const int32_t index =
        deck_pick(app->deck, now, app->settings.new_per_day, furi_hal_random_get());
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->counts = deck_counts(app->deck, now, app->settings.new_per_day);
    furi_mutex_release(app->mutex);
    if(index < 0) {
        show(app, ScreenDone);
    } else {
        show_card(app, index);
    }
}

static void answer_card(App* app) {
    Card* card = deck_card(app->deck, (uint32_t)app->card);
    DayStats* stats = &app->deck->stats;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->undo = (Undo){
        .available = true,
        .index = (uint32_t)app->card,
        .srs = card->srs,
        .stats = *stats,
        .answered = app->answered,
        .correct = app->correct,
    };
    if(card->srs.state == CardNew) stats->new_done++;
    if(card->srs.state == CardReview) stats->reviews_done++;
    srs_answer(&card->srs, app->grade, clock_now(), furi_hal_random_get() | 1);
    app->answered++;
    if(app->grade != GradeAgain) app->correct++;
    furi_mutex_release(app->mutex);

    if(!deck_save_card(app->deck, (uint32_t)app->card)) {
        show_message(app, StrNotSaved, StrMsgNotSaved, ScreenOverview);
        return;
    }
    next_card(app);
}

static void undo_answer(App* app) {
    if(!app->undo.available) return;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    deck_card(app->deck, app->undo.index)->srs = app->undo.srs;
    app->deck->stats = app->undo.stats;
    app->answered = app->undo.answered;
    app->correct = app->undo.correct;
    app->undo.available = false;
    app->counts = deck_counts(app->deck, clock_now(), app->settings.new_per_day);
    furi_mutex_release(app->mutex);
    deck_save_card(app->deck, app->undo.index);
    show_card(app, (int32_t)app->undo.index);
}

/* ---------- Import ---------- */

static const char* base_name(const char* path) {
    const char* slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static void import_copy(App* app) {
    char target[DECK_PATH_MAX];
    char temp[DECK_PATH_MAX + 4];
    const char* name = base_name(app->import_path);
    show(app, ScreenLoading);
    snprintf(target, sizeof(target), "%s/%.95s", FLASHCARDS_DIR, name);
    snprintf(temp, sizeof(temp), "%s.neu", target);
    /* Erst vollstaendig danebenkopieren: Scheitert es, bleibt der alte Stapel erhalten. */
    storage_common_remove(app->storage, temp);
    bool ok = storage_common_copy(app->storage, app->import_path, temp) == FSE_OK;
    if(ok) {
        storage_common_remove(app->storage, target);
        ok = storage_common_rename(app->storage, temp, target) == FSE_OK;
    } else {
        storage_common_remove(app->storage, temp);
    }
    scan_decks(app);
    for(uint8_t i = 0; i < app->entry_count; i++) {
        if(strcmp(app->entries[i].file, name) == 0) app->selected = i;
    }
    if(ok) {
        show_message(app, StrImported, StrMsgImported, ScreenList);
    } else {
        show_message(app, StrFailed, StrMsgCopy, ScreenList);
    }
}

static void import_file(App* app) {
    char target[DECK_PATH_MAX];
    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, "*", NULL);
    options.base_path = STORAGE_EXT_PATH_PREFIX;
    FuriString* path = furi_string_alloc_set_str(STORAGE_EXT_PATH_PREFIX);
    const bool chosen = dialog_file_browser_show(app->dialogs, path, path, &options);
    strlcpy(app->import_path, furi_string_get_cstr(path), sizeof(app->import_path));
    furi_string_free(path);
    if(!chosen) return;

    const char* name = base_name(app->import_path);
    const char* dot = strrchr(name, '.');
    if(dot && (strcasecmp(dot, ".apkg") == 0 || strcasecmp(dot, ".colpkg") == 0)) {
        show_message(app, StrConvertFirst, StrMsgConvert, ScreenList);
        return;
    }
    if(!deck_is_supported(name) || strlen(name) >= DECK_FILE_MAX) {
        show_message(app, StrFailed, StrMsgType, ScreenList);
        return;
    }
    snprintf(target, sizeof(target), "%s/%.95s", FLASHCARDS_DIR, name);
    if(strcmp(target, app->import_path) == 0) {
        show_message(app, StrAlreadyThere, StrMsgAlready, ScreenList);
    } else if(storage_file_exists(app->storage, target)) {
        ask(app, StrAskReplace, StrMsgReplace, ActionReplace, ScreenList);
    } else {
        import_copy(app);
    }
}

/* ---------- Erster Start ---------- */

static void write_sample_deck(App* app) {
    char path[DECK_PATH_MAX];
    const char* text = sample_deck_text();
    snprintf(path, sizeof(path), "%s/%s", FLASHCARDS_DIR, sample_deck_file());
    File* file = storage_file_alloc(app->storage);
    if(storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS))
        storage_file_write(file, text, strlen(text));
    storage_file_close(file);
    storage_file_free(file);
}

/* Liste zeigen, bei verstellter Uhr mit einem Hinweis davor. */
static void start(App* app) {
    go_to_list(app);
    if(furi_hal_rtc_get_timestamp() < CLOCK_EARLIEST)
        show_message(app, StrCheckClock, StrMsgClock, ScreenList);
}

static void choose_language(App* app) {
    app->settings.language = app->menu_selected ? LanguageGerman : LanguageEnglish;
    strings_set_language(app->settings.language);
    settings_save(app);
    show(app, ScreenLoading);
    scan_decks(app);
    if(app->entry_count == 0) write_sample_deck(app);
    start(app);
}

/* ---------- Eingaben ---------- */

static uint8_t step(uint8_t value, uint8_t count, InputKey key) {
    if(key == InputKeyUp) return value ? value - 1 : count - 1;
    if(key == InputKeyDown) return value + 1 < count ? value + 1 : 0;
    return value;
}

static void change_setting(App* app, int8_t direction) {
    static const uint16_t limits[] = {0, 5, 10, 15, 20, 30, 50, 100, 999};
    const uint8_t count = sizeof(limits) / sizeof(limits[0]);
    Settings* s = &app->settings;
    switch(app->menu_selected) {
    case 0: {
        uint8_t i = 0;
        while(i + 1 < count && limits[i] < s->new_per_day)
            i++;
        s->new_per_day = limits[(i + count + direction) % count];
        break;
    }
    case 1:
        s->swap_sides = !s->swap_sides;
        break;
    case 2:
        s->bold = !s->bold;
        break;
    case 3:
        s->keep_light = !s->keep_light;
        notification_message(
            app->notifications,
            s->keep_light ? &sequence_display_backlight_enforce_on :
                            &sequence_display_backlight_enforce_auto);
        break;
    default:
        s->language = s->language == LanguageGerman ? LanguageEnglish : LanguageGerman;
        strings_set_language(s->language);
    }
}

static void confirm_action(App* app) {
    switch(app->action) {
    case ActionReset:
        show(app, ScreenLoading);
        if(deck_reset_progress(app->deck)) {
            app->undo.available = false;
            go_to_overview(app);
        } else {
            show_message(app, StrFailed, StrMsgSave, ScreenOverview);
        }
        break;
    case ActionDelete:
        show(app, ScreenLoading);
        deck_delete(app->deck);
        app->selected = 0;
        go_to_list(app);
        break;
    case ActionReplace:
        import_copy(app);
        break;
    default:
        break;
    }
}

static void handle_card_key(App* app, const InputEvent* e) {
    const bool press = e->type != InputTypeRepeat;
    if(e->key == InputKeyUp || e->key == InputKeyDown) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(app->layout_ready) {
            if(e->key == InputKeyUp && app->scroll) app->scroll--;
            if(e->key == InputKeyDown && app->scroll < max_scroll(app)) app->scroll++;
        }
        furi_mutex_release(app->mutex);
        view_port_update(app->view_port);
    } else if(e->key == InputKeyBack && press) {
        go_to_overview(app);
    } else if(!app->revealed) {
        if(e->key == InputKeyOk && press) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->revealed = true;
            app->layout_ready = false;
            furi_mutex_release(app->mutex);
            view_port_update(app->view_port);
        } else if(e->key == InputKeyLeft && press) {
            undo_answer(app);
        }
    } else if(e->key == InputKeyOk && press) {
        answer_card(app);
    } else if((e->key == InputKeyLeft || e->key == InputKeyRight) && press) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(e->type == InputTypeLong) {
            app->grade = e->key == InputKeyLeft ? GradeAgain : GradeEasy;
        } else if(e->key == InputKeyLeft && app->grade > GradeAgain) {
            app->grade--;
        } else if(e->key == InputKeyRight && app->grade < GradeEasy) {
            app->grade++;
        }
        furi_mutex_release(app->mutex);
        view_port_update(app->view_port);
    }
}

static void handle_key(App* app, const InputEvent* e) {
    const bool press = e->type == InputTypeShort;
    const bool ok = press && e->key == InputKeyOk;
    const bool back = press && e->key == InputKeyBack;
    const bool move = e->type != InputTypeLong && (e->key == InputKeyUp || e->key == InputKeyDown);

    switch(app->screen) {
    case ScreenLanguage:
        if(move) {
            app->menu_selected = step(app->menu_selected, 2, e->key);
            view_port_update(app->view_port);
        } else if(ok) {
            choose_language(app);
        } else if(back) {
            app->running = false;
        }
        break;
    case ScreenGet:
        /* Neu einlesen: Inzwischen kann ein Stapel hochgeladen worden sein. */
        if(ok || back) go_to_list(app);
        break;
    case ScreenList:
        if(move) {
            app->selected = step(app->selected, list_size(app), e->key);
            view_port_update(app->view_port);
        } else if(back) {
            app->running = false;
        } else if(ok && app->selected < app->entry_count) {
            open_deck(app, app->entries[app->selected].file);
        } else if(ok && app->selected == app->entry_count) {
            show(app, ScreenGet);
        } else if(ok && app->selected == app->entry_count + 1) {
            import_file(app);
        } else if(ok) {
            app->menu_selected = 0;
            show(app, ScreenSettings);
        }
        break;
    case ScreenOverview:
        if(ok) {
            next_card(app);
        } else if(back) {
            go_to_list(app);
        } else if(press && e->key == InputKeyRight) {
            app->menu_selected = 0;
            show(app, ScreenMenu);
        }
        break;
    case ScreenMenu:
        if(move) {
            app->menu_selected = step(app->menu_selected, MENU_ROWS, e->key);
            view_port_update(app->view_port);
        } else if(back) {
            show(app, ScreenOverview);
        } else if(ok && app->menu_selected == 0) {
            app->deck_stats = deck_stats(app->deck, clock_now());
            show(app, ScreenStats);
        } else if(ok && app->menu_selected == 1) {
            ask(app, StrAskReset, StrMsgReset, ActionReset, ScreenMenu);
        } else if(ok) {
            ask(app, StrAskDelete, StrMsgDelete, ActionDelete, ScreenMenu);
        }
        break;
    case ScreenStats:
        if(ok || back) show(app, ScreenMenu);
        break;
    case ScreenSettings:
        if(move) {
            app->menu_selected = step(app->menu_selected, SETTINGS_ROWS, e->key);
            view_port_update(app->view_port);
        } else if(back) {
            settings_save(app);
            show(app, ScreenList);
        } else if(ok || (press && (e->key == InputKeyLeft || e->key == InputKeyRight))) {
            change_setting(app, e->key == InputKeyLeft ? -1 : 1);
            view_port_update(app->view_port);
        }
        break;
    case ScreenCard:
        handle_card_key(app, e);
        break;
    case ScreenDone:
        if(ok || back) {
            go_to_overview(app);
        } else if(press && e->key == InputKeyLeft) {
            undo_answer(app);
        }
        break;
    case ScreenMessage:
        if(ok || back) show(app, app->message_return);
        break;
    case ScreenConfirm:
        if(ok) {
            confirm_action(app);
        } else if(back || (press && e->key == InputKeyLeft)) {
            show(app, app->message_return);
        }
        break;
    case ScreenLoading:
        break;
    }
}

/* ---------- Start und Ende ---------- */

int32_t flashcards_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->running = true;
    app->screen = ScreenLoading;
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->lines = malloc(MAX_LINES * sizeof(TextLine));
    app->text = malloc(TEXT_SIZE);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->dialogs = furi_record_open(RECORD_DIALOGS);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->gui = furi_record_open(RECORD_GUI);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    storage_common_mkdir(app->storage, EXT_PATH("apps_data"));
    storage_common_mkdir(app->storage, FLASHCARDS_DIR);
    storage_common_mkdir(app->storage, FLASHCARDS_PROGRESS_DIR);
    settings_load(app);
    if(app->settings.keep_light)
        notification_message(app->notifications, &sequence_display_backlight_enforce_on);
    furi_thread_set_signal_callback(furi_thread_get_current(), signal_callback, app);
    if(app->settings.language == LanguageUnset) {
        show(app, ScreenLanguage);
    } else {
        start(app);
    }

    InputEvent event;
    while(app->running && !app->exit_requested) {
        if(furi_message_queue_get(app->queue, &event, FuriWaitForever) == FuriStatusOk &&
           !app->exit_requested)
            handle_key(app, &event);
    }
    furi_thread_set_signal_callback(furi_thread_get_current(), NULL, NULL);
    if(app->screen == ScreenSettings) settings_save(app);

    if(app->settings.keep_light)
        notification_message(app->notifications, &sequence_display_backlight_enforce_auto);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    if(app->deck) deck_free(app->deck);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_DIALOGS);
    furi_record_close(RECORD_STORAGE);
    free(app->text);
    free(app->lines);
    free(app->entries);
    furi_message_queue_free(app->queue);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
