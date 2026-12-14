#include "saved_view.h"
#include <datetime/datetime.h>
#include <stdio.h>

static unsigned log_count(const SavedPanel* panel) {
    unsigned count = 0;
    for(uint8_t i = 0; i < panel->data.journal_count; ++i)
        if(!panel->filter || saved_log_at(&panel->data, i)->kind == panel->filter) ++count;
    return count;
}

static const SavedLog* selected_log(const SavedPanel* panel) {
    unsigned choice = panel->cursor;
    for(uint8_t i = panel->data.journal_count; i; --i) {
        const SavedLog* entry = saved_log_at(&panel->data, i - 1);
        if((!panel->filter || entry->kind == panel->filter) && !choice--) return entry;
    }
    return NULL;
}

void saved_panel_input(SavedPanel* panel, const InputEvent* event) {
    const InputKey key = event->key;
    if(event->type == InputTypeLong) {
        if(panel->page == SavedJournal && panel->data.journal_count && key == InputKeyOk &&
           !panel->confirm) {
            panel->clear_all = true;
            panel->confirm = true;
        }
        return;
    }
    SavedData* data = &panel->data;
    if(key == InputKeyBack) {
        if(panel->confirm) {
            panel->confirm = false;
            panel->clear_all = false;
        } else if(panel->page != SavedMenu) {
            panel->page = SavedMenu;
            panel->cursor = 0;
        } else {
            panel->open = false;
        }
        return;
    }
    if(panel->confirm) {
        if(key == InputKeyOk) {
            if(panel->page == SavedJournal) {
                if(panel->clear_all)
                    saved_log_clear(data);
                else {
                    const SavedLog* selected = selected_log(panel);
                    if(selected) {
                        for(uint8_t i = 0; i < data->journal_count; ++i) {
                            if(saved_log_at(data, i) == selected) {
                                saved_log_remove(data, i);
                                break;
                            }
                        }
                    }
                }
            }
            if(panel->page == SavedFavorites) saved_favorite_remove(data, panel->cursor);
            if(panel->page == SavedSettings) saved_settings_default(data);
            panel->cursor = 0;
            panel->dirty = true;
            panel->confirm = false;
            panel->clear_all = false;
        }
        return;
    }
    panel->notice = SavedNoNotice;
    const unsigned count = panel->page == SavedJournal   ? log_count(panel) :
                           panel->page == SavedFavorites ? data->favorite_count :
                           panel->page == SavedSettings  ? 5 :
                                                           3;
    if(key == InputKeyUp && panel->cursor) --panel->cursor;
    if(key == InputKeyDown && panel->cursor + 1u < count) ++panel->cursor;
    switch(panel->page) {
    case SavedMenu:
        if(key == InputKeyOk) {
            panel->page = (SavedPage)(panel->cursor + 1);
            panel->cursor = 0;
        }
        break;
    case SavedJournal:
        if(key == InputKeyLeft) {
            panel->filter = (panel->filter + 1) % (SavedLogKindMax + 1);
            panel->cursor = 0;
        } else if(key == InputKeyRight && data->journal_count) {
            panel->export_requested = true;
        } else if(key == InputKeyOk && selected_log(panel)) {
            panel->clear_all = false;
            panel->confirm = true;
        }
        break;
    case SavedFavorites:
        if(key == InputKeyRight && data->favorite_count) panel->confirm = true;
        if(key == InputKeyOk && data->favorite_count) panel->track_requested = true;
        break;
    case SavedSettings:
        if(key != InputKeyOk) break;
        switch(panel->cursor) {
        case 0:
            data->journal_enabled = !data->journal_enabled;
            break;
        case 1:
            saved_log_limit(data, (data->limit + 1) % 3);
            break;
        case 2:
            data->gap = (data->gap + 1) % 4;
            break;
        case 3:
            data->feedback = (data->feedback + 1) % 4;
            break;
        default:
            panel->confirm = true;
            return;
        }
        panel->dirty = true;
        break;
    }
}

static void header(Canvas* canvas, const char* title) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 11, title);
    canvas_set_font(canvas, FontSecondary);
}

static void journal(Canvas* canvas, const SavedPanel* panel) {
    char line[34];
    header(canvas, "Journal");
    const SavedLog* entry = selected_log(panel);
    snprintf(
        line,
        sizeof(line),
        "%s %u/%u",
        panel->filter ? saved_log_name(panel->filter) : "All",
        entry ? panel->cursor + 1u : 0,
        log_count(panel));
    canvas_draw_str(canvas, 2, 22, line);
    if(!entry) {
        canvas_draw_str(canvas, 2, 36, "No matching events");
        return;
    }
    if(entry->timestamp) {
        DateTime date;
        datetime_timestamp_to_datetime(entry->timestamp, &date);
        snprintf(
            line,
            sizeof(line),
            "%02u/%02u %02u:%02u  #%lu",
            date.month,
            date.day,
            date.hour,
            date.minute,
            (unsigned long)entry->id);
    } else {
        snprintf(line, sizeof(line), "Time unknown  #%lu", (unsigned long)entry->id);
    }
    canvas_draw_str(canvas, 2, 33, line);
    const char* status = entry->status == 2 ? "OK" : entry->status == 3 ? "Timeout" : "Failed";
    snprintf(line, sizeof(line), "%s  %s", saved_log_name(entry->kind), status);
    canvas_draw_str(canvas, 2, 44, line);
    if(entry->value || entry->elapsed) {
        if(entry->kind == SavedLogHttp || entry->kind == SavedLogHttps)
            snprintf(line, sizeof(line), "%u   %u ms", entry->value, entry->elapsed);
        else if(entry->kind == SavedLogPing)
            snprintf(line, sizeof(line), "%u replies  %u ms", entry->value, entry->elapsed);
        else if(entry->kind == SavedLogTcp)
            snprintf(line, sizeof(line), "%u ms", entry->elapsed);
        else
            snprintf(line, sizeof(line), "%u records", entry->value);
        canvas_draw_str(canvas, 2, 54, line);
    }
}

static void favorites(Canvas* canvas, const SavedPanel* panel) {
    header(canvas, "Favorites");
    if(!panel->data.favorite_count) {
        canvas_draw_str(canvas, 2, 34, "No favorites");
        return;
    }
    const SavedFavorite* f = &panel->data.favorites[panel->cursor];
    char line[34];
    snprintf(
        line,
        sizeof(line),
        "%u/%u  %s",
        panel->cursor + 1u,
        panel->data.favorite_count,
        f->radio == SavedBle ? "Bluetooth LE" : "Wi-Fi");
    canvas_draw_str(canvas, 2, 24, line);
    const unsigned length = f->length > 20 ? 20 : f->length;
    for(unsigned i = 0; i < length; ++i) {
        const uint8_t byte = f->label[i];
        line[i] = byte >= 32 && byte < 127 ? (char)byte : '?';
    }
    line[length] = 0;
    canvas_draw_str(canvas, 2, 37, length ? line : "<unnamed>");
    const uint8_t* a = f->address;
    snprintf(
        line, sizeof(line), "%02X:%02X:%02X:%02X:%02X:%02X", a[0], a[1], a[2], a[3], a[4], a[5]);
    canvas_draw_str(canvas, 2, 49, line);
}

static void settings(Canvas* canvas, const SavedPanel* panel) {
    const SavedData* data = &panel->data;
    static const unsigned gaps[] = {0, 2, 5, 10};
    static const char* const feedback[] = {"Off", "Tone", "Vibration", "Both"};
    char line[32];
    header(
        canvas,
        panel->notice == SavedWriteFailed || panel->loaded == SlotUnavailable ||
                panel->loaded == SlotDamaged ?
            "Settings (RAM)" :
            "Settings");
    snprintf(
        line,
        sizeof(line),
        "%c Journal: %s",
        panel->cursor == 0 ? '>' : ' ',
        data->journal_enabled ? "On" : "Off");
    canvas_draw_str(canvas, 2, 21, line);
    snprintf(
        line,
        sizeof(line),
        "%c Journal limit: %u",
        panel->cursor == 1 ? '>' : ' ',
        saved_log_capacity(data));
    canvas_draw_str(canvas, 2, 30, line);
    snprintf(
        line, sizeof(line), "%c Signal gap: %u s", panel->cursor == 2 ? '>' : ' ', gaps[data->gap]);
    canvas_draw_str(canvas, 2, 39, line);
    snprintf(
        line,
        sizeof(line),
        "%c Feedback: %s",
        panel->cursor == 3 ? '>' : ' ',
        feedback[data->feedback]);
    canvas_draw_str(canvas, 2, 48, line);
    canvas_draw_str(
        canvas, 2, 57, panel->cursor == 4 ? "> Restore defaults" : "  Restore defaults");
}

void saved_panel_draw(Canvas* canvas, const SavedPanel* panel) {
    canvas_clear(canvas);
    if(panel->confirm) {
        header(canvas, "Confirm");
        const char* action = panel->page == SavedJournal ?
                                 (panel->clear_all ? "Clear journal?" : "Remove this event?") :
                             panel->page == SavedFavorites ? "Remove favorite?" :
                                                             "Restore defaults?";
        canvas_draw_str(canvas, 2, 31, action);
        canvas_draw_str(canvas, 2, 62, "OK: Confirm   Back");
        return;
    }
    const char* footer = "Back";
    switch(panel->page) {
    case SavedMenu: {
        header(canvas, "Saved Data");
        static const char* const items[] = {"Journal", "Favorites", "Settings"};
        char line[20];
        for(unsigned i = 0; i < 3; ++i) {
            snprintf(line, sizeof(line), "%c %s", panel->cursor == i ? '>' : ' ', items[i]);
            canvas_draw_str(canvas, 2, 24 + i * 12, line);
        }
        footer = "OK: Open   Back";
        break;
    }
    case SavedJournal:
        journal(canvas, panel);
        footer = "L: Filter R: CSV OK: Del";
        break;
    case SavedFavorites:
        favorites(canvas, panel);
        footer = panel->data.favorite_count ? "OK: Track  R: Remove" : "Back";
        break;
    case SavedSettings:
        settings(canvas, panel);
        return;
    }
    if(panel->notice == SavedExported) footer = "CSV saved";
    if(panel->notice == SavedNeedModule) footer = "Connect ESP32 first";
    if(panel->notice == SavedWriteFailed || panel->loaded == SlotUnavailable)
        footer = "microSD unavailable";
    if(panel->loaded == SlotDamaged) footer = "Saved data damaged";
    canvas_draw_str(canvas, 2, 63, footer);
}
