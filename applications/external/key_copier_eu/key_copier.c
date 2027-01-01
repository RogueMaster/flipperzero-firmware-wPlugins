#include "key_copier.h"

void exit_widget_callback(GuiButtonType result, InputType type, void* context) {
    KeyCopierApp* app = context;
    UNUSED(result);
    if(type == InputTypeShort) {
        view_dispatcher_switch_to_view(app->view_dispatcher, KeyCopierViewSubmenu);
    }
}

#define LIMIT(field, title, low, high) [field] = {title, low, high},
static const struct {
    const char* name;
    int low;
    int high;
} limits[DimCount] = {
#include "limits.inc"
};

static bool field_used(const KeyFormat* f, int i) {
    return f->defaults[i] || (i == Bore && f->shape == Bit);
}

// Keep measurements in integer hundredths of a millimeter until rendering.
static bool apply_dimensions(KeyCopierModel* m) {
    KeyFormat* f = &m->format;
    uint16_t* d = m->dims;
    for(int i = 0; i < DimCount; i++) {
        if(field_used(f, i)) {
            if(d[i] < limits[i].low || d[i] > limits[i].high) return false;
        } else if(d[i])
            return false;
    }
    int budget = (d[Width] - 100) / f->sides;
    if(f->shape == Tube || f->shape == Bit) {
        if(d[Bore] + 80 > d[Shaft]) return false;
        if(f->shape == Tube) {
            if(d[Bore] < 100 || d[Flat] >= d[Shaft] || d[Positions] < 3) return false;
            budget = d[Length] - 200;
        } else {
            if(d[Thickness] >= d[Shaft]) return false;
            budget = d[Width] - 50;
        }
    } else {
        if(d[Flat] >= d[Pitch] || d[Flat] >= 2 * d[First] || d[Flat] >= 2 * d[Tail]) return false;
        if(f->shape == Dimple) {
            if(d[Flat] >= d[Width]) return false;
            budget = (d[Thickness] - 40) / f->sides;
        }
    }
    if(budget < d[Step]) return false;
    f->pin_num = d[Positions];
    f->max_depth_ind = min(99, budget / d[Step]);
    f->depth_step_inch = d[Step] / 2540.0;
    f->uncut_depth_inch = d[Width] / 2540.0;
    f->first_pin_inch = (f->shape == Bit ? d[Pitch] * 0.5 : d[First]) / 2540.0;
    f->pin_increment_inch = d[Pitch] / 2540.0;
    f->last_pin_inch = f->first_pin_inch + (f->pin_num - 1) * f->pin_increment_inch;
    f->elbow_inch = d[Tail] / 2540.0;
    f->pin_width_inch = d[Flat] / 2540.0;
    f->drill_angle = d[Angle];
    for(int i = 0; i < 2 * MAX_CUTS; i++)
        if(m->depth[i] > f->max_depth_ind) return false;
    return true;
}

static void select_format(KeyCopierModel* m, size_t index) {
    m->format_index = index;
    m->format = all_formats[index];
    m->side = m->editor = 0;
    m->fine = false;
    m->pin_slc = 1;
    memset(m->depth, m->format.min_depth_ind, sizeof m->depth);
    if(m->format.defaults) {
        memcpy(m->dims, m->format.defaults, sizeof m->dims);
        furi_check(apply_dimensions(m));
    }
}

static int cut_count(const KeyFormat* f) {
    return f->pin_num * ((f->defaults && f->sides == 2) ? 2 : 1);
}

static bool parse_values(const char* cursor, uint16_t* values, size_t count, char sep) {
    for(size_t i = 0; i < count; i++) {
        if(*cursor < '0' || *cursor > '9') return false;
        unsigned value = 0;
        while(*cursor >= '0' && *cursor <= '9') {
            value = value * 10 + (*cursor++ - '0');
            if(value > 65535) return false;
        }
        values[i] = value;
        if(i + 1 < count && *cursor++ != sep) return false;
    }
    return !*cursor;
}

static bool load_measurement(FlipperFormat* file, KeyCopierModel* m, FuriString* s) {
    uint32_t version;
    if(!flipper_format_read_header(file, s, &version) ||
       strcmp(furi_string_get_cstr(s), "Flipper Key Copier File") ||
       (version != 1 && version != 2))
        return false;
    if(!flipper_format_read_string(file, "Manufacturer", s)) return false;
    FuriString* maker = furi_string_alloc_set(s);
    bool has_name = flipper_format_read_string(file, "Format Name", s);
    size_t i = 0;
    for(; i < COUNT_OF(all_formats); i++) {
        if(has_name && !strcmp(furi_string_get_cstr(maker), all_formats[i].manufacturer) &&
           !strcmp(furi_string_get_cstr(s), all_formats[i].format_name))
            break;
    }
    furi_string_free(maker);
    if(i == COUNT_OF(all_formats) || (version == 2) != (all_formats[i].defaults != NULL))
        return false;
    select_format(m, i);
    if(version == 2) {
        if(!flipper_format_read_string(file, "Dimensions", s) ||
           !parse_values(furi_string_get_cstr(s), m->dims, DimCount, ' ') || !apply_dimensions(m))
            return false;
    }
    uint16_t values[2 * MAX_CUTS];
    KeyFormat* f = &m->format;
    if(!flipper_format_read_string(file, "Number of Pins", s) ||
       !parse_values(furi_string_get_cstr(s), values, 1, ' ') || values[0] != f->pin_num ||
       !flipper_format_read_string(file, "Bitting Pattern", s) ||
       !parse_values(furi_string_get_cstr(s), values, cut_count(f), '-'))
        return false;
    for(int j = 0; j < cut_count(f); j++) {
        if(values[j] < f->min_depth_ind || values[j] > f->max_depth_ind) return false;
        m->depth[j / f->pin_num * MAX_CUTS + j % f->pin_num] = values[j];
    }
    return true;
}

static bool save_measurement(FlipperFormat* file, const KeyCopierModel* m, FuriString* s) {
    const KeyFormat* f = &m->format;
    const uint32_t count = f->pin_num, macs = f->macs;
    if(!flipper_format_write_header_cstr(file, "Flipper Key Copier File", f->defaults ? 2 : 1) ||
       !flipper_format_write_string_cstr(file, "Manufacturer", f->manufacturer) ||
       !flipper_format_write_string_cstr(file, "Format Name", f->format_name) ||
       !flipper_format_write_string_cstr(file, "Data Sheet", f->format_link))
        return false;
    if(f->defaults) {
        furi_string_reset(s);
        for(int i = 0; i < DimCount; i++)
            furi_string_cat_printf(s, "%s%d", i ? " " : "", m->dims[i]);
        if(!flipper_format_write_string(file, "Dimensions", s)) return false;
    }
    furi_string_reset(s);
    for(int j = 0; j < cut_count(f); j++)
        furi_string_cat_printf(
            s, "%s%d", j ? "-" : "", m->depth[j / f->pin_num * MAX_CUTS + j % f->pin_num]);
    return flipper_format_write_uint32(file, "Number of Pins", &count, 1) &&
           flipper_format_write_uint32(
               file, "Maximum Adjacent Cut Specification (MACS)", &macs, 1) &&
           flipper_format_write_string(file, "Bitting Pattern", s);
}

static uint32_t key_copier_navigation_exit_callback(void* _context) {
    UNUSED(_context);
    return VIEW_NONE;
}

static uint32_t key_copier_navigation_submenu_callback(void* _context) {
    UNUSED(_context);
    return KeyCopierViewSubmenu;
}

static uint32_t key_copier_navigation_manufacturer_list_callback(void* _context) {
    UNUSED(_context);
    return KeyCopierViewManufacturerList;
}

#define PAGE_SIZE 8
#define KEY_DIR   STORAGE_APP_DATA_PATH_PREFIX

static void show_files(KeyCopierApp* app, unsigned page);
static void choose_file(void* context, uint32_t index) {
    KeyCopierApp* app = context;
    if(index >= PAGE_SIZE) {
        show_files(app, index == PAGE_SIZE ? app->page + 1 : app->page - 1);
        return;
    }
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FuriString* s = furi_string_alloc();
    FlipperFormat* file = flipper_format_file_alloc(storage);
    KeyCopierModel candidate = {0};
    FileInfo info;
    const char* path = furi_string_get_cstr(app->files[index]);
    bool valid = storage_common_stat(storage, path, &info) == FSE_OK && info.size <= 4096 &&
                 flipper_format_file_open_existing(file, path) &&
                 load_measurement(file, &candidate, s);
    flipper_format_free(file);
    furi_string_free(s);
    furi_record_close(RECORD_STORAGE);
    if(valid) {
        KeyCopierModel* m = view_get_model(app->view_measure);
        candidate.key_name_str = m->key_name_str;
        furi_string_reset(candidate.key_name_str);
        *m = candidate;
        view_dispatcher_switch_to_view(app->view_dispatcher, KeyCopierViewMeasure);
    } else {
        submenu_set_header(app->file_list, "Invalid file. Unchanged.");
    }
}

static void show_files(KeyCopierApp* app, unsigned page) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, KEY_DIR);
    File* dir = storage_file_alloc(storage);
    submenu_reset(app->file_list);
    app->page = page;
    if(page) submenu_add_item(app->file_list, "< Previous", PAGE_SIZE + 1, choose_file, app);
    unsigned total = 0, shown = 0;
    if(storage_dir_open(dir, KEY_DIR)) {
        char name[256];
        FileInfo info;
        while(storage_dir_read(dir, &info, name, sizeof name)) {
            const char* ext = strrchr(name, '.');
            if(!ext || strcmp(ext, KEY_COPIER_FILE_EXTENSION) || file_info_is_dir(&info)) continue;
            if(total++ < page * PAGE_SIZE) continue;
            if(shown == PAGE_SIZE) {
                submenu_add_item(app->file_list, "Next >", PAGE_SIZE, choose_file, app);
                break;
            }
            furi_string_printf(app->files[shown], "%s/%s", KEY_DIR, name);
            submenu_add_item(app->file_list, name, shown, choose_file, app);
            shown++;
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    furi_record_close(RECORD_STORAGE);
    submenu_set_header(app->file_list, shown ? "Load measurement" : "No files. Back to menu");
    view_dispatcher_switch_to_view(app->view_dispatcher, KeyCopierViewLoad);
}

static void key_copier_submenu_callback(void* context, uint32_t index) {
    KeyCopierApp* app = (KeyCopierApp*)context;
    submenu_set_header(app->submenu, "Key Copier EU v1.1");
    switch(index) {
    case KeyCopierSubmenuIndexMeasure:
        view_dispatcher_switch_to_view(app->view_dispatcher, KeyCopierViewMeasure);
        break;
    case KeyCopierSubmenuIndexConfigure:
        view_dispatcher_switch_to_view(app->view_dispatcher, KeyCopierViewConfigure_e);
        break;
    case KeyCopierSubmenuIndexSave:
        view_dispatcher_switch_to_view(app->view_dispatcher, KeyCopierViewSave);
        break;
    case KeyCopierSubmenuIndexLoad:
        show_files(app, 0);
        break;
    case KeyCopierSubmenuIndexAbout:
        view_dispatcher_switch_to_view(app->view_dispatcher, KeyCopierViewAbout);
        break;
    case KeyCopierSubmenuIndexQRCode:
        view_dispatcher_switch_to_view(app->view_dispatcher, KeyCopierViewQRCode);
        break;
    default:
        break;
    }
}

static void manufacturer_selected_callback(void* context, uint32_t index);
static void format_selected_callback(void* context, uint32_t index);

static void key_copier_config_enter_callback(void* context) {
    KeyCopierApp* app = (KeyCopierApp*)context;

    // Clear manufacturer list
    submenu_reset(app->manufacturer_list);

    for(int pass = 0; pass < 2; pass++) {
        for(size_t i = 0; i < COUNT_OF(all_formats); i++) {
            if((all_formats[i].defaults != NULL) != (pass == 0)) continue;
            size_t j = 0;
            while(j < i && strcmp(all_formats[i].manufacturer, all_formats[j].manufacturer))
                j++;
            if(j == i)
                submenu_add_item(
                    app->manufacturer_list,
                    all_formats[i].manufacturer,
                    i,
                    manufacturer_selected_callback,
                    app);
        }
    }

    view_dispatcher_switch_to_view(app->view_dispatcher, KeyCopierViewManufacturerList);
}

static const char* key_name_entry_text = "Enter name";
static void key_copier_file_saver(void* context) {
    KeyCopierApp* app = context;
    KeyCopierModel* model = view_get_model(app->view_measure);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, STORAGE_APP_DATA_PATH_PREFIX);
    FuriString* path = furi_string_alloc_printf(
        "%s/%s%s", STORAGE_APP_DATA_PATH_PREFIX, app->temp_buffer, KEY_COPIER_FILE_EXTENSION);
    FuriString* temp = furi_string_alloc_printf("%s.tmp", furi_string_get_cstr(path));
    FuriString* s = furi_string_alloc();
    FlipperFormat* file = flipper_format_file_alloc(storage);
    bool success = false;
    const char* dest = furi_string_get_cstr(path);
    const char* stage = furi_string_get_cstr(temp);
    if(app->temp_buffer[0] && !strchr(app->temp_buffer, '/') && !strchr(app->temp_buffer, '\\') &&
       !storage_file_exists(storage, dest) && flipper_format_file_open_new(file, stage)) {
        bool written = save_measurement(file, model, s);
        if(flipper_format_file_close(file) && written &&
           storage_common_rename(storage, stage, dest) == FSE_OK) {
            success = true;
            furi_string_set(model->key_name_str, app->temp_buffer);
        } else {
            storage_simply_remove(storage, stage);
        }
    }
    flipper_format_free(file);
    furi_string_free(s);
    furi_string_free(temp);
    furi_string_free(path);
    furi_record_close(RECORD_STORAGE);
    submenu_set_header(app->submenu, success ? "Saved" : "Use new name/check SD");
    view_dispatcher_switch_to_view(app->view_dispatcher, KeyCopierViewSubmenu);
}

static void key_copier_view_save_callback(void* context) {
    KeyCopierApp* app = (KeyCopierApp*)context;
    // Header to display on the text input screen.
    text_input_set_header_text(app->text_input, key_name_entry_text);

    // Copy the current name into the temporary buffer.
    bool redraw = false;
    with_view_model(
        app->view_measure,
        KeyCopierModel * model,
        {
            strncpy(
                app->temp_buffer,
                furi_string_get_cstr(model->key_name_str),
                app->temp_buffer_size);
        },
        redraw);

    // Configure the text input.  When user enters text and clicks OK, key_copier_file_saver be called.
    bool clear_previous_text = false;
    text_input_set_result_callback(
        app->text_input,
        key_copier_file_saver,
        app,
        app->temp_buffer,
        app->temp_buffer_size,
        clear_previous_text);

    view_set_previous_callback(
        text_input_get_view(app->text_input), key_copier_navigation_submenu_callback);

    // Show text input dialog.
    view_dispatcher_switch_to_view(app->view_dispatcher, KeyCopierViewTextInput);
}

static float cut_drop(const KeyCopierModel* m, float x, int row, float slope) {
    const KeyFormat* f = &m->format;
    float center = f->first_pin_inch;
    float result = 0;
    for(int i = 0; i < f->pin_num; i++, center += (float)f->pin_increment_inch) {
        float drop = (m->depth[row * MAX_CUTS + i] - f->min_depth_ind) * (float)f->depth_step_inch;
        float dx = fabsf(x - center);
        if(f->shape == Bit || f->shape == Slot) {
            float span = f->shape == Bit ? f->pin_increment_inch : f->pin_width_inch;
            if(2 * dx <= span) return drop;
        } else {
            float offset = dx - (float)f->pin_width_inch * 0.5f;
            if(offset > 0) drop -= offset * slope;
            if(drop > result) result = drop;
        }
    }
    return result;
}

static void key_copier_view_measure_draw_callback(Canvas* canvas, void* model) {
    KeyCopierModel* m = model;
    const KeyFormat* f = &m->format;
    const uint16_t* d = m->dims;
    int pos = m->pin_slc - 1;
    int depth = m->depth[m->side * MAX_CUTS + pos];
    char txt[48];
    canvas_set_font(canvas, FontSecondary);
    if(m->editor) {
        int i = m->editor - 1;
        canvas_draw_str(canvas, 2, 10, f->format_name);
        canvas_draw_str_aligned(canvas, 64, 23, AlignCenter, AlignBottom, limits[i].name);
        if(i == Positions || i == Angle)
            snprintf(txt, sizeof txt, "<  %d  >", d[i]);
        else
            snprintf(txt, sizeof txt, "<  %d.%02d mm  >", d[i] / 100, d[i] % 100);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 38, AlignCenter, AlignBottom, txt);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 1, 50, m->fine ? "Hold OK: normal step" : "Hold OK: fine step");
        canvas_draw_str(canvas, 1, 62, "Up/Dn edit   OK: cuts");
        return;
    }
    if(f->defaults) {
        snprintf(
            txt,
            sizeof txt,
            "%c%d/%d  %d  OK: %s",
            'A' + m->side,
            pos + 1,
            f->pin_num,
            depth,
            m->side + 1 < f->sides ? "side B" : "setup");
    } else {
        snprintf(txt, sizeof txt, "%s  %d=%d", f->format_name, pos + 1, depth);
        if(canvas_string_width(canvas, txt) > 126)
            snprintf(
                txt,
                sizeof txt,
                "%d/%d = %d   %s",
                pos + 1,
                f->pin_num,
                depth,
                f->stop == 2 ? "Tip" : "Shoulder");
    }
    canvas_draw_str(canvas, 1, 9, txt);
    const float px = INCHES_PER_PX;
    if(f->shape == Tube) {
        canvas_draw_circle(canvas, 26, 37, 22);
        for(int i = 0; i < f->pin_num; i++) {
            float a = 6.2831853f * i / f->pin_num;
            int x = 26 + roundf(17 * sinf(a)), y = 37 - roundf(17 * cosf(a));
            if(i == pos)
                canvas_draw_disc(canvas, x, y, 3);
            else
                canvas_draw_circle(canvas, x, y, 2);
        }
        snprintf(txt, sizeof txt, "%d.%02d mm", depth * d[Step] / 100, depth * d[Step] % 100);
        canvas_draw_str(canvas, 54, 30, txt);
        canvas_draw_str(canvas, 54, 44, "Clockwise");
        canvas_draw_str(canvas, 54, 57, "Diagram");
        return;
    }
    float pitch = f->pin_increment_inch;
    float first = f->first_pin_inch;
    float end = f->last_pin_inch + f->elbow_inch;
    if(f->shape == Bit) end = pitch * f->pin_num;
    int offset = 0;
    int selected = roundf((first + pos * pitch) / px);
    int end_px = roundf(end / px);
    if(end_px > 127) offset = min(end_px - 127, max(0, selected - 80));
    if(f->stop == 2) offset = max(0, end_px - 127);
    if(offset > 0 && selected < offset + 3) offset = max(0, selected - 3);
    int last = min(127, end_px - offset);
    int top = 62 - roundf((float)f->uncut_depth_inch / px);
    // Keep scale on large blades and display the active edge on its own.
    if(top < 16) top = 16;
    int row = m->side;
    float slope = tanf((180.0f - (float)f->drill_angle) * 3.14159265f / 360.0f);
    int prev = top, prev_b = 62;
    for(int i = 0; i <= last; i++) {
        float x = (i + offset) * px;
        int y = top, bottom = 62;
        if(f->shape != Dimple) y += roundf(cut_drop(m, x, row, slope) / px);
        if(f->shape == Fixed && f->sides == 2) bottom -= roundf(cut_drop(m, x, 0, slope) / px);
        if(i) {
            canvas_draw_line(canvas, i - 1, min(prev, 63), i, min(y, 63));
            if(62 - roundf((float)f->uncut_depth_inch / px) >= 16)
                canvas_draw_line(canvas, i - 1, prev_b, i, bottom);
        }
        prev = y;
        prev_b = bottom;
    }
    if(!offset) canvas_draw_line(canvas, 0, top - 4, 0, top);
    if(f->stop == 2) canvas_draw_line(canvas, last, top, last, 62);
    for(int i = 0; i < f->pin_num; i++) {
        int x = roundf((first + i * pitch) / px) - offset;
        if(x < 0 || x > 127) continue;
        if(f->shape == Dimple) {
            canvas_draw_circle(
                canvas, x, (top + 62) / 2, max(1, roundf((float)f->pin_width_inch / px / 2)));
            if(m->depth[row * MAX_CUTS + i]) canvas_draw_dot(canvas, x, (top + 62) / 2);
        }
        if(i == pos) {
            canvas_draw_disc(canvas, x, top - 3, 2);
            canvas_draw_line(canvas, x, top - 3, x, top);
        } else
            canvas_draw_dot(canvas, x, top - 2);
        if(top >= 25 && (pitch / px >= 11 ||
                         (m->depth[row * MAX_CUTS + i] < 10 && pitch / px >= 7) || i == pos)) {
            snprintf(txt, sizeof txt, "%d", m->depth[row * MAX_CUTS + i]);
            canvas_draw_str_aligned(canvas, x, top - 6, AlignCenter, AlignBottom, txt);
        }
    }
}

static void edit_measurement(KeyCopierModel* m, InputEvent* event) {
    KeyFormat* f = &m->format;
    if(event->key == InputKeyOk) {
        if(event->type == InputTypeLong && m->editor) m->fine = !m->fine;
        if(event->type != InputTypeShort || !f->defaults) return;
        if(m->editor)
            m->editor = m->side = 0;
        else if(m->side + 1 < f->sides)
            m->side++;
        else
            m->editor = 1;
        return;
    }
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return;
    int h = (event->key == InputKeyRight) - (event->key == InputKeyLeft);
    int v = (event->key == InputKeyDown) - (event->key == InputKeyUp);
    if(m->editor) {
        int i = m->editor - 1;
        if(h) {
            do {
                i = (i + h + DimCount) % DimCount;
            } while(!field_used(f, i));
            m->editor = i + 1;
        } else if(v) {
            int amount = (i == Positions || i == Angle || m->fine || i == Step) ?
                             1 :
                             (event->type == InputTypeRepeat ? 50 : 5);
            KeyCopierModel candidate = *m;
            candidate.dims[i] -= v * amount;
            if(apply_dimensions(&candidate)) {
                if(i == Positions && candidate.dims[i] < m->dims[i]) {
                    for(int side = 0; side < f->sides; side++)
                        candidate.depth[side * MAX_CUTS + candidate.dims[i]] = 0;
                }
                candidate.pin_slc = min(candidate.pin_slc, candidate.format.pin_num);
                *m = candidate;
            }
        }
        return;
    }
    m->pin_slc = min(f->pin_num, max(1, m->pin_slc + h));
    int pos = m->pin_slc - 1;
    uint8_t* cuts = m->depth + m->side * MAX_CUTS;
    int value = cuts[pos] + v;
    if(value < f->min_depth_ind || value > f->max_depth_ind) return;
    if(f->macs && ((pos > 0 && (cuts[pos - 1] - value) * v < -f->macs) ||
                   (pos + 1 < f->pin_num && (cuts[pos + 1] - value) * v < -f->macs)))
        return;
    cuts[pos] = value;
}

static bool key_copier_view_measure_input_callback(InputEvent* event, void* context) {
    KeyCopierApp* app = context;
    if(event->key == InputKeyBack) return false;
    with_view_model(app->view_measure, KeyCopierModel * m, { edit_measurement(m, event); }, true);
    return true;
}

static void manufacturer_selected_callback(void* context, uint32_t index) {
    KeyCopierApp* app = context;
    app->selected_manufacturer = all_formats[index].manufacturer;

    // Clear and populate format list for selected manufacturer
    submenu_reset(app->format_list);

    // Add all formats for this manufacturer
    for(size_t i = 0; i < COUNT_OF(all_formats); i++) {
        if(strcmp(all_formats[i].manufacturer, app->selected_manufacturer) == 0) {
            submenu_add_item(
                app->format_list, all_formats[i].format_name, i, format_selected_callback, app);
        }
    }

    view_dispatcher_switch_to_view(app->view_dispatcher, KeyCopierViewFormatList);
}

static void format_selected_callback(void* context, uint32_t index) {
    KeyCopierApp* app = context;
    KeyCopierModel* model = view_get_model(app->view_measure);

    select_format(model, index);
    furi_string_reset(model->key_name_str);

    view_dispatcher_switch_to_view(app->view_dispatcher, KeyCopierViewMeasure);
}

static KeyCopierApp* key_copier_app_alloc() {
    KeyCopierApp* app = (KeyCopierApp*)malloc(sizeof(KeyCopierApp));

    Gui* gui = furi_record_open(RECORD_GUI);

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->view_dispatcher, gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);

    app->submenu = submenu_alloc();
    submenu_set_header(app->submenu, "Key Copier EU v1.1");
    submenu_add_item(
        app->submenu,
        "Select Key Format",
        KeyCopierSubmenuIndexConfigure,
        key_copier_submenu_callback,
        app);
    submenu_add_item(
        app->submenu, "Measure", KeyCopierSubmenuIndexMeasure, key_copier_submenu_callback, app);
    submenu_add_item(
        app->submenu, "Save", KeyCopierSubmenuIndexSave, key_copier_submenu_callback, app);
    submenu_add_item(
        app->submenu, "Load", KeyCopierSubmenuIndexLoad, key_copier_submenu_callback, app);
    submenu_add_item(
        app->submenu, "Help", KeyCopierSubmenuIndexAbout, key_copier_submenu_callback, app);
    submenu_add_item(
        app->submenu,
        "Video Instruction",
        KeyCopierSubmenuIndexQRCode,
        key_copier_submenu_callback,
        app);

    view_set_previous_callback(
        submenu_get_view(app->submenu), key_copier_navigation_exit_callback);
    view_dispatcher_add_view(
        app->view_dispatcher, KeyCopierViewSubmenu, submenu_get_view(app->submenu));
    view_dispatcher_switch_to_view(app->view_dispatcher, KeyCopierViewSubmenu);

    app->text_input = text_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, KeyCopierViewTextInput, text_input_get_view(app->text_input));
    app->temp_buffer_size = 32;
    app->temp_buffer = (char*)malloc(app->temp_buffer_size);

    app->view_measure = view_alloc();
    view_set_draw_callback(app->view_measure, key_copier_view_measure_draw_callback);
    view_set_input_callback(app->view_measure, key_copier_view_measure_input_callback);
    view_set_previous_callback(app->view_measure, key_copier_navigation_submenu_callback);
    view_set_context(app->view_measure, app);
    view_allocate_model(app->view_measure, ViewModelTypeLockFree, sizeof(KeyCopierModel));
    KeyCopierModel* model = view_get_model(app->view_measure);

    model->key_name_str = furi_string_alloc();
    select_format(model, 0);
    view_dispatcher_add_view(app->view_dispatcher, KeyCopierViewMeasure, app->view_measure);

    app->view_config_e = view_alloc();
    view_set_context(app->view_config_e, app);
    view_set_previous_callback(app->view_config_e, key_copier_navigation_submenu_callback);
    view_set_enter_callback(app->view_config_e, key_copier_config_enter_callback);
    view_dispatcher_add_view(app->view_dispatcher, KeyCopierViewConfigure_e, app->view_config_e);

    app->view_save = view_alloc();
    view_set_context(app->view_save, app);
    view_set_enter_callback(app->view_save, key_copier_view_save_callback);
    view_set_previous_callback(app->view_save, key_copier_navigation_submenu_callback);
    view_dispatcher_add_view(app->view_dispatcher, KeyCopierViewSave, app->view_save);

    app->file_list = submenu_alloc();
    for(int i = 0; i < PAGE_SIZE; i++)
        app->files[i] = furi_string_alloc();
    view_set_previous_callback(
        submenu_get_view(app->file_list), key_copier_navigation_submenu_callback);
    view_dispatcher_add_view(
        app->view_dispatcher, KeyCopierViewLoad, submenu_get_view(app->file_list));

    app->widget_about = widget_alloc();
    widget_add_text_scroll_element(
        app->widget_about,
        0,
        0,
        128,
        64,
        "Key Copier EU 1.1\nAuthor: @noweheere\nBased on KeyCopier by\nTorron & Maranello89\n\n"
        "To measure your key:\n\n1. Place it on top of the screen.\n\n2. Use the contour to align "
        "your key.\n\n3. Adjust each pin's depth until they match. It's easier if you look with "
        "one eye closed.\n\nCustom templates are examples. OK switches sides and setup. Left/Right selects a field. Up/Down edits. Hold OK for fine steps. Measure each side facing up. Bit height starts at shaft edge. Use calipers for dimensions.\n\n"
        "Github: github.com/noweheere/KeyCopier-EU");
    view_set_previous_callback(
        widget_get_view(app->widget_about), key_copier_navigation_submenu_callback);
    view_dispatcher_add_view(
        app->view_dispatcher, KeyCopierViewAbout, widget_get_view(app->widget_about));

    app->widget_qr_code = widget_alloc();
    widget_add_icon_element(app->widget_qr_code, 92, 7, &I_QR_Code);
    widget_add_string_element(
        app->widget_qr_code, 0, 10, AlignLeft, AlignBottom, FontSecondary, "Check out");
    widget_add_string_element(
        app->widget_qr_code, 0, 23, AlignLeft, AlignBottom, FontSecondary, "@TalkingSasquach's");
    widget_add_string_element(
        app->widget_qr_code, 0, 36, AlignLeft, AlignBottom, FontSecondary, "video from decoding");
    widget_add_string_element(
        app->widget_qr_code, 0, 49, AlignLeft, AlignBottom, FontSecondary, "a key to eventually");
    widget_add_string_element(
        app->widget_qr_code, 0, 62, AlignLeft, AlignBottom, FontSecondary, "3D-printing a copy!");
    widget_add_button_element(
        app->widget_qr_code, GuiButtonTypeRight, "Back", exit_widget_callback, app);
    view_set_previous_callback(
        widget_get_view(app->widget_qr_code), key_copier_navigation_submenu_callback);
    view_dispatcher_add_view(
        app->view_dispatcher, KeyCopierViewQRCode, widget_get_view(app->widget_qr_code));

    app->manufacturer_list = submenu_alloc();
    view_set_previous_callback(
        submenu_get_view(app->manufacturer_list), key_copier_navigation_submenu_callback);
    view_dispatcher_add_view(
        app->view_dispatcher,
        KeyCopierViewManufacturerList,
        submenu_get_view(app->manufacturer_list));

    app->format_list = submenu_alloc();
    view_set_previous_callback(
        submenu_get_view(app->format_list), key_copier_navigation_manufacturer_list_callback);
    view_dispatcher_add_view(
        app->view_dispatcher, KeyCopierViewFormatList, submenu_get_view(app->format_list));

    app->notifications = furi_record_open(RECORD_NOTIFICATION);

#ifdef BACKLIGHT_ON
    notification_message(app->notifications, &sequence_display_backlight_on);
#endif

    return app;
}

static void key_copier_app_free(KeyCopierApp* app) {
#ifdef BACKLIGHT_ON
    notification_message(app->notifications, &sequence_display_backlight_enforce_auto);
#endif
    furi_record_close(RECORD_NOTIFICATION);

    view_dispatcher_remove_view(app->view_dispatcher, KeyCopierViewTextInput);
    text_input_free(app->text_input);
    free(app->temp_buffer);
    view_dispatcher_remove_view(app->view_dispatcher, KeyCopierViewAbout);
    widget_free(app->widget_about);
    view_dispatcher_remove_view(app->view_dispatcher, KeyCopierViewQRCode);
    widget_free(app->widget_qr_code);
    view_dispatcher_remove_view(app->view_dispatcher, KeyCopierViewMeasure);
    KeyCopierModel* m = view_get_model(app->view_measure);
    furi_string_free(m->key_name_str);

    view_free(app->view_measure);
    view_dispatcher_remove_view(app->view_dispatcher, KeyCopierViewConfigure_e);

    view_dispatcher_remove_view(app->view_dispatcher, KeyCopierViewSave);
    view_dispatcher_remove_view(app->view_dispatcher, KeyCopierViewLoad);
    view_free(app->view_config_e);
    view_free(app->view_save);
    submenu_free(app->file_list);
    for(int i = 0; i < PAGE_SIZE; i++)
        furi_string_free(app->files[i]);
    view_dispatcher_remove_view(app->view_dispatcher, KeyCopierViewSubmenu);
    submenu_free(app->submenu);
    view_dispatcher_remove_view(app->view_dispatcher, KeyCopierViewManufacturerList);
    submenu_free(app->manufacturer_list);
    view_dispatcher_remove_view(app->view_dispatcher, KeyCopierViewFormatList);
    submenu_free(app->format_list);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);

    free(app);
}

int32_t main_key_copier_app(void* _p) {
    UNUSED(_p);

    KeyCopierApp* app = key_copier_app_alloc();
    view_dispatcher_run(app->view_dispatcher);

    key_copier_app_free(app);
    return 0;
}
