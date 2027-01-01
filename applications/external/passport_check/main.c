#include <furi.h>
#include <gui/gui.h>
#include <dialogs/dialogs.h>
#include <storage/storage.h>
#include <stdio.h>
#include <string.h>
#include "reader.h"

typedef enum {
    Home,
    Entry,
    Review,
    Scan,
    Result,
    Details,
    Failure,
    About,
    LinkResult
} Page;

typedef struct {
    Page page;
    unsigned menu, step, pos, key, row;
    bool edit, bad_date, active, type_b;
    bool probe, linked;
    unsigned percent;
    char fields[21];
    char draft[9];
    CheckResult result;
    ReadInfo info;
    LinkReport report;
    const char* error;
    const char* tip;
} Screen;

typedef struct {
    Screen visible;
    FuriMutex* mutex;
    FuriMessageQueue* events;
    ViewPort* port;
    Reader* reader;
} App;

static const char keys[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ<";
static const unsigned offsets[] = {0, 9, 15};
static const unsigned widths[] = {9, 6, 6};
static const char* const labels[] = {"Passport no.", "Birth YYMMDD", "Expiry YYMMDD"};

static void center(Canvas* c, int y, const char* line) {
    canvas_draw_str_aligned(c, 64, y, AlignCenter, AlignBottom, line);
}

static void title(Canvas* c, const char* label, const char* right) {
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 10, label);
    canvas_set_font(c, FontSecondary);
    if(right) canvas_draw_str_aligned(c, 126, 10, AlignRight, AlignBottom, right);
    canvas_draw_line(c, 0, 13, 127, 13);
}

static void highlight(Canvas* c, int y, bool selected) {
    if(selected) {
        canvas_draw_rbox(c, 1, y, 126, 12, 3);
        canvas_set_color(c, ColorWhite);
    }
}

static void home_draw(Canvas* c, const Screen* s) {
    // Biometric passport mark
    canvas_draw_rframe(c, 3, 2, 18, 12, 2);
    canvas_draw_circle(c, 12, 8, 3);
    canvas_draw_line(c, 3, 8, 9, 8);
    canvas_draw_line(c, 15, 8, 20, 8);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 26, 12, "Passport Check");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str_aligned(c, 126, 12, AlignRight, AlignBottom, "1.3");
    canvas_draw_line(c, 0, 15, 127, 15);
    static const char* const menu[] = {
        "Read passport", "Test NFC link", "Open SOD / DSC file", "About this list"};
    for(unsigned i = 0; i < 4; i++) {
        int y = 16 + 12 * i;
        highlight(c, y, s->menu == i);
        canvas_draw_str(c, 6, y + 9, menu[i]);
        if(s->menu == i) canvas_draw_str(c, 116, y + 9, ">");
        canvas_set_color(c, ColorBlack);
    }
}

static void entry_draw(Canvas* c, const Screen* s) {
    char field[10] = {0};
    unsigned step = s->step;
    unsigned width = widths[step];
    memset(field, '_', width);
    memcpy(field, s->draft, s->pos);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 8, labels[step]);
    canvas_draw_str_aligned(
        c,
        125,
        8,
        AlignRight,
        AlignBottom,
        step == 0 ? "1 / 3" :
        step == 1 ? "2 / 3" :
                    "3 / 3");
    canvas_set_font(c, FontKeyboard);
    center(c, 19, field);
    wipe(field, sizeof(field));
    canvas_draw_line(c, 0, 21, 127, 21);
    int columns = step ? 5 : 10;
    int dx = step ? 24 : 12;
    for(unsigned i = 0; i < (step ? 10U : 37U); i++) {
        int x = 10 + (i % columns) * dx + (step ? 6 : 0);
        int y = 23 + (i / columns) * (step ? 13 : 10);
        char key[] = {keys[i], 0};
        if(s->key == i) {
            canvas_draw_rbox(c, x - dx / 2 + 1, y, dx - 1, 10, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str_aligned(c, x, y + 9, AlignCenter, AlignBottom, key);
        canvas_set_color(c, ColorBlack);
    }
    canvas_set_font(c, FontSecondary);
    if(step)
        center(c, 61, s->bad_date ? "Invalid date. Try again" : "Back to erase");
    else
        canvas_draw_str(c, 91, 61, "9 chars");
}

static void review_draw(Canvas* c, const Screen* s) {
    title(c, "Check MRZ", "positions");
    static const char* const names[] = {"No.", "Birth", "Expiry"};
    static const char* const positions[] = {"10", "20", "28"};
    for(unsigned i = 0; i < 3; i++) {
        int y = 14 + 12 * i;
        highlight(c, y, i == s->row);
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 4, y + 9, names[i]);
        canvas_draw_str(c, 99, y + 9, positions[i]);
        canvas_set_font(c, FontKeyboard);
        char value[10] = {0};
        memcpy(value, s->fields + offsets[i], widths[i]);
        char digit[] = {check_digit(value, widths[i]), 0};
        canvas_draw_str(c, 35, y + 9, value);
        canvas_draw_str(c, 117, y + 9, digit);
        wipe(value, sizeof(value));
        canvas_set_color(c, ColorBlack);
    }
    canvas_set_font(c, FontSecondary);
    highlight(c, 51, s->row == 3);
    center(c, 60, s->row == 3 ? "OK  Read via NFC" : "OK  Edit field");
    canvas_set_color(c, ColorBlack);
}

static void result_draw(Canvas* c, const CheckResult* result) {
    const char* heading;
    const char* text;
    switch(result->status) {
    case CheckIncident:
        heading = "2026 match";
        text = "DSC fingerprint on list";
        break;
    case CheckOtherRevoked:
        heading = "Other CRL hit";
        text = "Outside the 58 signers";
        break;
    case CheckNotListed:
        heading = "No match";
        text = "Outside this snapshot";
        break;
    case CheckConflict:
        heading = "Inconclusive";
        text = "Serial hit, hash differs";
        break;
    default:
        heading = "Out of scope";
        text = "Different issuer";
        break;
    }
    title(c, heading, "CN");
    center(c, 26, text);
    if(strlen(result->serial) <= 18) {
        canvas_set_font(c, FontKeyboard);
        center(c, 39, result->serial);
        canvas_set_font(c, FontSecondary);
    } else
        center(c, 39, "Long DSC serial");
    center(c, 51, snapshot_date());
    center(c, 63, "OK  Hash   Back  Menu");
}

static void link_result(Canvas* c, const Screen* s) {
    title(c, "NFC test only", s->active ? (s->type_b ? "NFC B" : "NFC A") : NULL);
    if(!s->active) {
        center(c, 27, "No A/B reply");
        center(c, 40, "Move on back cover");
    } else if(!s->type_b) {
        center(c, 27, s->linked ? "ISO 14443-4A ready" : "A reply / no 4A link");
        center(c, 40, "ATQA received");
    } else {
        center(c, 27, s->linked ? "ISO 14443-4B ready" : "B reply / no 4B link");
        switch(s->report.b_status) {
        case BReady:
        case BWrongCid: {
            char note[24];
            snprintf(
                note,
                sizeof(note),
                "ATTRIB %02X  CID %u",
                (unsigned)s->report.attrib,
                (unsigned)(s->report.attrib & 15));
            center(c, 40, note);
            break;
        }
        case BNoIsoDep:
            center(c, 40, "No ISO-DEP flag");
            break;
        case BNoAttrib:
            center(c, 40, "No ATTRIB reply");
            break;
        default:
            center(c, 40, "Check ATQB format");
            break;
        }
    }
    center(c, 60, s->linked ? "OK  Read passport" : "OK  Retry   Back  Menu");
}

static void draw(Canvas* c, void* context) {
    App* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const Screen* s = &app->visible;
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontSecondary);
    switch(s->page) {
    case Home:
        home_draw(c, s);
        break;
    case Entry:
        entry_draw(c, s);
        break;
    case Review:
        review_draw(c, s);
        break;
    case Scan:
        title(c, s->probe ? "Test NFC link" : "Read passport", s->type_b ? "NFC B" : "NFC A");
        if(s->probe) {
            center(c, 27, s->active ? "Chip detected" : "Try inside back cover");
            center(c, 40, s->active ? "Hold still for ISO-DEP" : "Hold 5s, then move");
            center(c, 60, "Back  Cancel");
            break;
        }
        center(
            c,
            27,
            s->active ? (s->percent ? "Reading EF.SOD" : "BAC access") : "Hold near passport");
        center(c, 39, s->active ? "Keep still" : "Inside back cover");
        canvas_draw_rframe(c, 9, 44, 110, 7, 2);
        if(s->percent) canvas_draw_box(c, 11, 46, 106 * s->percent / 100, 3);
        center(c, 63, "Back  Cancel");
        break;
    case LinkResult:
        link_result(c, s);
        break;
    case Result:
        result_draw(c, &s->result);
        break;
    case Details:
        title(c, "DSC SHA-256", "Back");
        canvas_set_font(c, FontKeyboard);
        for(size_t y = 0; y < 4; y++) {
            char line[17];
            for(size_t x = 0; x < 8; x++) {
                uint8_t b = s->result.fingerprint[8 * y + x];
                line[x * 2] = "0123456789ABCDEF"[b >> 4];
                line[x * 2 + 1] = "0123456789ABCDEF"[b & 15];
            }
            line[16] = 0;
            center(c, 26 + y * 12, line);
        }
        break;
    case Failure:
        title(c, "No result", s->info.stage ? (s->type_b ? "NFC B" : "NFC A") : NULL);
        center(c, 25, s->error);
        if(s->info.stage) {
            char line[32];
            if(s->info.received)
                snprintf(
                    line,
                    sizeof(line),
                    "%s  %04X  %uB",
                    s->info.stage,
                    (unsigned)s->info.sw,
                    (unsigned)s->info.length);
            else
                snprintf(line, sizeof(line), "%s  No reply", s->info.stage);
            center(c, 36, line);
        }
        center(c, 47, s->tip);
        center(c, 60, s->fields[0] ? "OK  Review   Back  Menu" : "Back  Menu");
        break;
    case About:
        title(c, "China DSC", snapshot_date());
        center(c, 26, "58 disclosed / 60 in CRL");
        center(c, 38, "Offline snapshot only");
        center(c, 50, "No passport validation");
        center(c, 62, "Hold Back to clear");
        break;
    }
    furi_mutex_release(app->mutex);
}

static void on_input(InputEvent* event, void* context) {
    App* app = context;
    if(event->type == InputTypeShort || event->type == InputTypeLong ||
       (event->type == InputTypeRepeat && event->key != InputKeyOk && event->key != InputKeyBack))
        furi_message_queue_put(app->events, event, 0);
}

static void publish(App* app, const Screen* s) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->visible = *s;
    furi_mutex_release(app->mutex);
    view_port_update(app->port);
}

static void clear(App* app, Screen* s) {
    reader_free(app->reader);
    app->reader = NULL;
    wipe(s, sizeof(*s));
}

static void fail(Screen* s, const char* error, const char* tip) {
    s->page = Failure;
    s->error = error;
    s->tip = tip;
}

static void file_check(App* app, Screen* s) {
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    FuriString* path = furi_string_alloc_set("/ext");
    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, "*", NULL);
    options.base_path = "/ext";
    options.hide_ext = false;
    view_port_enabled_set(app->port, false);
    bool picked = dialog_file_browser_show(dialogs, path, path, &options);
    view_port_enabled_set(app->port, true);
    furi_record_close(RECORD_DIALOGS);
    if(picked) {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        File* f = storage_file_alloc(storage);
        fail(s, "Cannot read file", "Use binary SOD or DER");
        if(storage_file_open(f, furi_string_get_cstr(path), FSAM_READ, FSOM_OPEN_EXISTING)) {
            uint64_t size = storage_file_size(f);
            if(!size || size > MAX_FILE)
                fail(s, "File size unsupported", "Limit 8192 bytes");
            else if(memmgr_heap_get_max_free_block() < size + 512)
                fail(s, "Low memory", "Restart Flipper");
            else {
                uint8_t* buf = malloc((size_t)size);
                if(storage_file_read(f, buf, (size_t)size) == size) {
                    check_document(buf, (size_t)size, true, &s->result);
                    if(s->result.status == CheckInvalid)
                        fail(
                            s,
                            "Unsupported data",
                            s->result.issue ? s->result.issue : "Use binary SOD or DER");
                    else
                        s->page = Result;
                }
                wipe(buf, (size_t)size);
                free(buf);
            }
            storage_file_close(f);
        }
        storage_file_free(f);
        furi_record_close(RECORD_STORAGE);
    }
    furi_string_free(path);
}

static void enter_field(Screen* s, unsigned step, bool edit) {
    wipe(s->draft, sizeof(s->draft));
    s->page = Entry;
    s->step = step;
    s->pos = 0;
    s->key = step ? 0 : 14; // E
    s->edit = edit;
    s->bad_date = false;
}

static void entry_key(App* app, Screen* s, InputKey key) {
    unsigned columns = s->step ? 5 : 10;
    unsigned rows = s->step ? 2 : 4;
    unsigned row = s->key / columns, col = s->key % columns;
    unsigned count = row == 3 ? 7 : columns;
    if(key == InputKeyBack) {
        if(s->pos)
            s->draft[--s->pos] = 0;
        else if(s->edit) {
            wipe(s->draft, sizeof(s->draft));
            s->page = Review;
            s->row = 3;
        } else if(s->step) {
            enter_field(s, s->step - 1, false);
            s->pos = widths[s->step] - 1;
            memcpy(s->draft, s->fields + offsets[s->step], s->pos);
        } else
            clear(app, s);
    } else if(key == InputKeyOk) {
        s->bad_date = false;
        s->draft[s->pos++] = keys[s->key];
        if(s->pos == widths[s->step]) {
            if(s->step && !valid_date(s->draft)) {
                s->bad_date = true;
                s->pos = 0;
                wipe(s->draft, sizeof(s->draft));
                return;
            }
            memcpy(s->fields + offsets[s->step], s->draft, s->pos);
            wipe(s->draft, sizeof(s->draft));
            if(s->edit || s->step == 2) {
                s->page = Review;
                s->row = 3;
            } else
                enter_field(s, s->step + 1, false);
        } else if(!s->step && s->pos == 2 && s->key >= 10)
            s->key = 0;
    } else {
        if(key == InputKeyLeft) col = (col + count - 1) % count;
        if(key == InputKeyRight) col = (col + 1) % count;
        if(key == InputKeyUp) row = (row + rows - 1) % rows;
        if(key == InputKeyDown) row = (row + 1) % rows;
        if(row == 3 && col >= 7) col = 6;
        s->key = row * columns + col;
    }
}

static void start_scan(App* app, Screen* s, bool probe) {
    s->info = (ReadInfo){0};
    s->report = (LinkReport){0};
    s->result = (CheckResult){0};
    s->probe = probe;
    s->percent = 0;
    s->type_b = s->active = s->linked = false;
    app->reader = reader_start(probe ? NULL : s->fields);
    if(!app->reader)
        fail(s, "Low memory", "Restart Flipper");
    else
        s->page = Scan;
}

static bool handle(App* app, Screen* s, InputEvent input) {
    InputKey k = input.key;
    if(input.type == InputTypeLong && k == InputKeyBack) {
        clear(app, s);
        return true;
    }
    if(input.type != InputTypeShort && (k == InputKeyOk || k == InputKeyBack)) return true;
    if(s->page == Entry)
        entry_key(app, s, k);
    else if(k == InputKeyBack) {
        if(s->page == Home) return false;
        if(s->page == Details)
            s->page = Result;
        else
            clear(app, s);
    } else if(s->page == Home) {
        if(k == InputKeyUp) s->menu = (s->menu + 3) % 4;
        if(k == InputKeyDown) s->menu = (s->menu + 1) % 4;
        if(k == InputKeyOk) {
            if(!s->menu)
                enter_field(s, 0, false);
            else if(s->menu == 1)
                start_scan(app, s, true);
            else if(s->menu == 2)
                file_check(app, s);
            else
                s->page = About;
        }
    } else if(s->page == Review) {
        if(k == InputKeyUp) s->row = (s->row + 3) % 4;
        if(k == InputKeyDown) s->row = (s->row + 1) % 4;
        if(k == InputKeyOk) {
            if(s->row < 3)
                enter_field(s, s->row, true);
            else
                start_scan(app, s, false);
        }
    } else if(k == InputKeyOk) {
        if(s->page == LinkResult) {
            if(s->linked)
                enter_field(s, 0, false);
            else
                start_scan(app, s, true);
        } else if(s->page == Result)
            s->page = Details;
        else if(s->page == Details)
            s->page = Result;
        else if(s->page == Failure && s->fields[0])
            s->page = Review;
        else if(s->page != Scan)
            clear(app, s);
    }
    return true;
}

static void scan_update(App* app, Screen* s, uint32_t elapsed) {
    ReadStatus status = ReadLink;
    if(!reader_poll(
           app->reader,
           &s->percent,
           &s->active,
           &s->type_b,
           &status,
           &s->result,
           &s->info,
           &s->report) &&
       (elapsed < furi_ms_to_ticks(30000) || (s->probe && s->active)))
        return;
    reader_free(app->reader);
    app->reader = NULL;
    if(s->probe) {
        s->linked = status == ReadOk;
        s->page = LinkResult;
        return;
    }
    switch(status) {
    case ReadOk:
        wipe(s->fields, sizeof(s->fields));
        s->page = Result;
        break;
    case ReadSelect:
        fail(s, "Passport not selected", "Reposition / retry");
        break;
    case ReadAuth:
        fail(s, s->info.sw == 0x9000 ? "Unexpected length" : "BAC failed", "Check MRZ 10, 20, 28");
        break;
    case ReadIntegrity:
        fail(s, "Integrity check failed", "Hold still and retry");
        break;
    case ReadSize:
        fail(s, "EF.SOD too large", "Limit 8192 bytes");
        break;
    case ReadFormat:
        if(s->result.issue) {
            s->info = (ReadInfo){0};
            fail(s, "Cannot identify DSC", s->result.issue);
        } else {
            fail(s, "Unexpected reply", "Check SOD format");
        }
        break;
    case ReadFile:
        fail(s, "EF.SOD unavailable", "Try SOD / DSC file");
        break;
    default:
        if(!s->info.stage && !s->active)
            fail(s, "No NFC link", "Try inside back cover");
        else
            fail(s, "NFC link lost", "Hold still and retry");
        break;
    }
}

int32_t passport_check_app(void* args) {
    UNUSED(args);
    App app = {
        .mutex = furi_mutex_alloc(FuriMutexTypeNormal),
        .events = furi_message_queue_alloc(8, sizeof(InputEvent)),
        .port = view_port_alloc()};
    Gui* gui = furi_record_open(RECORD_GUI);
    view_port_draw_callback_set(app.port, draw, &app);
    view_port_input_callback_set(app.port, on_input, &app);
    gui_add_view_port(gui, app.port, GuiLayerFullscreen);
    Screen s = {0};
    uint32_t last = furi_get_tick(), scan_start = 0;
    for(;;) {
        InputEvent input;
        bool received = furi_message_queue_get(
                            app.events, &input, furi_ms_to_ticks(s.page == Scan ? 80 : 500)) ==
                        FuriStatusOk;
        if(received) {
            Page prev = s.page;
            if(!handle(&app, &s, input)) break;
            last = furi_get_tick();
            if(prev != Scan && s.page == Scan) scan_start = last;
        }
        if(s.page == Scan)
            scan_update(&app, &s, furi_get_tick() - scan_start);
        else if(s.page != Home && furi_get_tick() - last >= furi_ms_to_ticks(120000))
            clear(&app, &s);
        else if(!received)
            continue;
        publish(&app, &s);
    }
    clear(&app, &s);
    view_port_enabled_set(app.port, false);
    gui_remove_view_port(gui, app.port);
    view_port_free(app.port);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(app.events);
    furi_mutex_free(app.mutex);
    wipe(&app, sizeof(app));
    return 0;
}
