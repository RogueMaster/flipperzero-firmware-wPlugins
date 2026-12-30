#include "dex.h"
#include "gift_pack.h"
#include "icons.h"

#include <furi.h>
#include <gui/elements.h>

#define MAX_FOLDERS 16
#define MAX_GIFTS   200
#define ROWS        4
#define ROW_HEIGHT  12
#define LOOSE       "Other Gifts"
#define NO_GIFT     "radio_test.udsp" /* in older gift folders */

typedef struct {
    char name[MAX_FOLDERS][32];
    uint8_t count, selected;
    bool loose; /* the last one is not a folder but the packs beside them */
} Folders;

typedef struct {
    char title[33];
    uint16_t species;
    uint8_t kind;
    char* file;
} Gift;

typedef enum {
    PageGames,
    PageLanguages,
    PageGifts
} Page;

struct Dex {
    Storage* storage;
    const char* root;
    Page page;
    Folders games, languages, ways;
    uint16_t inside; /* languages in the shown game, or gifts in the shown language */
    Gift* gifts;
    uint16_t gift_count, gift_size, selected, top;
    char name[256]; /* scratch */
};

static const char* chosen(const Folders* folders) {
    return folders->count ? folders->name[folders->selected] : "";
}

static bool on_loose(const Folders* folders) {
    return folders->loose && folders->selected == folders->count - 1;
}

static void append(FuriString* path, const Folders* folders) {
    if(folders->count && !on_loose(folders)) furi_string_cat_printf(path, "/%s", chosen(folders));
}

/* The folder of the chosen game, language or way. */
static void folder_of(Dex* dex, Page page, FuriString* path) {
    furi_string_set(path, dex->root);
    append(path, &dex->games);
    if(page >= PageLanguages) append(path, &dex->languages);
    if(page >= PageGifts) append(path, &dex->ways);
}

static bool is_pack(const char* name) {
    if(strcmp(name, NO_GIFT) == 0) return false;
    const size_t length = strlen(name);
    return name[0] != '.' && length > 5 && strcmp(name + length - 5, ".udsp") == 0;
}

/* The games as they came out, and stores before other ways; the rest by name. */
static bool goes_before(const char* a, const char* b) {
    static const char* const first[] = {
        "X",
        "Y",
        "Omega Ruby",
        "Alpha Sapphire",
        "Sun",
        "Moon",
        "Ultra Sun",
        "Ultra Moon",
        "Store Distribution"};
    size_t rank_a = 0, rank_b = 0;
    while(rank_a < COUNT_OF(first) && strcmp(a, first[rank_a]))
        rank_a++;
    while(rank_b < COUNT_OF(first) && strcmp(b, first[rank_b]))
        rank_b++;
    return rank_a != rank_b ? rank_a < rank_b : strcmp(a, b) < 0;
}

static void read_folders(Dex* dex, const FuriString* path, Folders* out) {
    memset(out, 0, sizeof(*out));
    File* dir = storage_file_alloc(dex->storage);
    FileInfo info;
    if(storage_dir_open(dir, furi_string_get_cstr(path))) {
        while(storage_dir_read(dir, &info, dex->name, sizeof(dex->name))) {
            if(!file_info_is_dir(&info)) {
                out->loose |= is_pack(dex->name);
            } else if(
                dex->name[0] != '.' && strlen(dex->name) < sizeof(out->name[0]) &&
                out->count < MAX_FOLDERS - 1) {
                int at = out->count++;
                for(; at && goes_before(dex->name, out->name[at - 1]); at--)
                    memcpy(out->name[at], out->name[at - 1], sizeof(out->name[0]));
                strlcpy(out->name[at], dex->name, sizeof(out->name[0]));
            }
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    if(out->loose) strlcpy(out->name[out->count++], LOOSE, sizeof(out->name[0]));
}

static uint16_t count_packs(Dex* dex, const FuriString* path) {
    uint16_t count = 0;
    File* dir = storage_file_alloc(dex->storage);
    FileInfo info;
    if(storage_dir_open(dir, furi_string_get_cstr(path))) {
        while(storage_dir_read(dir, &info, dex->name, sizeof(dex->name)))
            count += !file_info_is_dir(&info) && is_pack(dex->name);
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    return count;
}

/* Counts what is inside the shown cartridge or Dex. */
static void look_inside(Dex* dex) {
    FuriString* path = furi_string_alloc();
    folder_of(dex, dex->page, path);
    dex->inside = 0;
    if(dex->page == PageGames && !on_loose(&dex->games)) {
        read_folders(dex, path, &dex->languages);
        dex->inside = dex->languages.count;
    } else {
        dex->inside = count_packs(dex, path);
        if(dex->page == PageLanguages && !on_loose(&dex->languages)) {
            read_folders(dex, path, &dex->ways);
            const size_t length = furi_string_size(path);
            for(int i = 0; i < dex->ways.count - dex->ways.loose; i++) {
                furi_string_cat_printf(path, "/%s", dex->ways.name[i]);
                dex->inside += count_packs(dex, path);
                furi_string_left(path, length);
            }
        }
    }
    furi_string_free(path);
}

static void forget_gifts(Dex* dex) {
    for(int i = 0; i < dex->gift_count; i++)
        free(dex->gifts[i].file);
    free(dex->gifts);
    dex->gifts = NULL;
    dex->gift_count = dex->gift_size = dex->selected = dex->top = 0;
}

/* By number; items, which have no number, come last. */
static bool gift_before(const Gift* a, const Gift* b) {
    const uint16_t number_a = a->species ? a->species : UINT16_MAX;
    const uint16_t number_b = b->species ? b->species : UINT16_MAX;
    return number_a != number_b ? number_a < number_b : strcmp(a->title, b->title) < 0;
}

static void add_gift(Dex* dex, const PackHeader* pack) {
    if(dex->gift_count == dex->gift_size) {
        dex->gift_size += 16;
        dex->gifts = realloc(dex->gifts, dex->gift_size * sizeof(Gift)); //-V701
    }
    Gift gift = {.species = pack->species, .kind = pack->kind};
    strlcpy(gift.title, pack->title, sizeof(gift.title));
    const size_t size = strlen(dex->name) + 1;
    gift.file = malloc(size);
    memcpy(gift.file, dex->name, size);
    int at = dex->gift_count++;
    for(; at && gift_before(&gift, &dex->gifts[at - 1]); at--)
        dex->gifts[at] = dex->gifts[at - 1];
    dex->gifts[at] = gift;
}

/* Lists the gifts of the chosen way. A damaged pack is listed too, by its file name; opening it says what is wrong. */
static void read_gifts(Dex* dex) {
    forget_gifts(dex);
    FuriString* path = furi_string_alloc();
    folder_of(dex, PageGifts, path);
    const size_t length = furi_string_size(path);
    File* dir = storage_file_alloc(dex->storage);
    File* file = storage_file_alloc(dex->storage);
    FileInfo info;
    if(storage_dir_open(dir, furi_string_get_cstr(path))) {
        while(dex->gift_count < MAX_GIFTS &&
              storage_dir_read(dir, &info, dex->name, sizeof(dex->name))) {
            if(file_info_is_dir(&info) || !is_pack(dex->name)) continue;
            furi_string_cat_printf(path, "/%s", dex->name);
            uint8_t head[PACK_HEADER_SIZE];
            PackHeader pack;
            if(!storage_file_open(
                   file, furi_string_get_cstr(path), FSAM_READ, FSOM_OPEN_EXISTING) ||
               storage_file_read(file, head, sizeof(head)) != sizeof(head) ||
               !pack_parse_header(head, sizeof(head), &pack)) {
                memset(&pack, 0, sizeof(pack));
                strlcpy(pack.title, dex->name, sizeof(pack.title));
            }
            storage_file_close(file);
            furi_string_left(path, length);
            add_gift(dex, &pack);
        }
    }
    storage_file_free(file);
    storage_dir_close(dir);
    storage_file_free(dir);
    furi_string_free(path);
}

static void read_games(Dex* dex) {
    FuriString* path = furi_string_alloc_set(dex->root);
    read_folders(dex, path, &dex->games);
    furi_string_free(path);
    look_inside(dex);
}

Dex* dex_alloc(Storage* storage, const char* root) {
    Dex* dex = malloc(sizeof(Dex));
    memset(dex, 0, sizeof(*dex));
    dex->storage = storage;
    dex->root = root;
    read_games(dex);
    return dex;
}

void dex_free(Dex* dex) {
    forget_gifts(dex);
    free(dex);
}

void dex_path(Dex* dex, FuriString* path) {
    folder_of(dex, PageGifts, path);
    furi_string_cat_printf(path, "/%s", dex->gifts[dex->selected].file);
}

const char* dex_way(Dex* dex) {
    return chosen(&dex->ways);
}

static bool flip(Folders* folders, InputKey key) {
    if(folders->count < 2) return false;
    const int step = key == InputKeyRight ? 1 : folders->count - 1;
    folders->selected = (folders->selected + step) % folders->count;
    return true;
}

static void open_gifts(Dex* dex) {
    dex->page = PageGifts;
    read_gifts(dex);
}

DexAction dex_input(Dex* dex, const InputEvent* event) {
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return DexStay;
    const InputKey key = event->key;
    const bool sideways = key == InputKeyLeft || key == InputKeyRight;
    if(event->type == InputTypeRepeat && (key == InputKeyOk || key == InputKeyBack))
        return DexStay;

    if(dex->page != PageGifts) {
        Folders* shown = dex->page == PageGames ? &dex->games : &dex->languages;
        if(sideways && flip(shown, key)) look_inside(dex);
        if(key == InputKeyBack) {
            if(dex->page == PageGames) return DexExit;
            const uint8_t language = dex->languages.selected;
            dex->page = PageGames;
            look_inside(dex);
            if(language < dex->languages.count) dex->languages.selected = language;
        }
        if(key == InputKeyOk && dex->inside) {
            if(on_loose(shown)) {
                if(dex->page == PageGames) memset(&dex->languages, 0, sizeof(dex->languages));
                memset(&dex->ways, 0, sizeof(dex->ways));
                dex->ways.count = dex->ways.loose = 1;
                strlcpy(dex->ways.name[0], LOOSE, sizeof(dex->ways.name[0]));
                open_gifts(dex);
            } else if(dex->page == PageGames) {
                dex->page = PageLanguages;
                look_inside(dex);
            } else {
                open_gifts(dex);
            }
        }
        return DexStay;
    }

    if(sideways && flip(&dex->ways, key)) read_gifts(dex);
    if(key == InputKeyBack) {
        forget_gifts(dex);
        dex->page = on_loose(&dex->games) ? PageGames : PageLanguages;
        look_inside(dex);
    }
    if(!dex->gift_count) return DexStay;
    if(key == InputKeyDown) dex->selected = (dex->selected + 1) % dex->gift_count;
    if(key == InputKeyUp) dex->selected = (dex->selected + dex->gift_count - 1) % dex->gift_count;
    if(dex->selected < dex->top) dex->top = dex->selected;
    if(dex->selected >= dex->top + ROWS) dex->top = dex->selected - ROWS + 1;
    return key == InputKeyOk ? DexOpen : DexStay;
}

/* A solid arrowhead: its tip, and which way it points (-1 left, 1 right). */
static void draw_arrow(Canvas* canvas, int x, int y, int size, int way) {
    for(int i = 0; i < size; i++)
        canvas_draw_line(canvas, x - way * i, y - i, x - way * i, y + i);
}

void draw_text(Canvas* canvas, int x, int y, int width, const char* text, uint32_t tick) {
    if(canvas_string_width(canvas, text) > width) {
        FuriString* string = furi_string_alloc_set(text);
        elements_scrollable_text_line(canvas, x, y, width, string, tick / 3, false);
        furi_string_free(string);
    } else {
        canvas_draw_str(canvas, x, y, text);
    }
}

void draw_title(Canvas* canvas, const char* title, uint32_t tick, bool arrows) {
    canvas_draw_box(canvas, 0, 0, 128, 13);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    const int width = canvas_string_width(canvas, title), room = arrows ? 108 : 122;
    draw_text(canvas, width > room ? 64 - room / 2 : 64 - width / 2, 10, room, title, tick);
    if(arrows) {
        draw_arrow(canvas, 3, 6, 4, -1);
        draw_arrow(canvas, 124, 6, 4, 1);
    }
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
}

static void draw_flip_arrows(Canvas* canvas) {
    draw_arrow(canvas, 5, 38, 6, -1);
    draw_arrow(canvas, 122, 38, 6, 1);
}

static void
    draw_label(Canvas* canvas, int y, const char* name, uint16_t inside, const char* what) {
    char line[24];
    canvas_set_font(canvas, FontPrimary);
    if(canvas_string_width(canvas, name) > 68) canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, y, AlignCenter, AlignBottom, name);
    canvas_set_font(canvas, FontSecondary);
    snprintf(line, sizeof(line), "%u %s%s", inside, what, inside == 1 ? "" : "s");
    canvas_draw_str_aligned(canvas, 64, y + 11, AlignCenter, AlignBottom, line);
}

/* An X, a Y, an omega, an alpha, a sun or a moon for the label; the Ultra games' have more light. */
static void draw_emblem(Canvas* canvas, const char* game, int x, int y) {
    const bool ultra = strncmp(game, "Ultra ", 6) == 0;
    if(strcmp(ultra ? game + 6 : game, "Sun") == 0) {
        canvas_draw_disc(canvas, x, y, 3);
        static const int8_t rays[][2] = {{0, 5}, {5, 0}, {4, 4}, {4, -4}};
        for(size_t i = 0; i < COUNT_OF(rays); i++) {
            canvas_draw_box(canvas, x + rays[i][0], y + rays[i][1], 1, 1);
            canvas_draw_box(canvas, x - rays[i][0], y - rays[i][1], 1, 1);
        }
    } else if(strcmp(ultra ? game + 6 : game, "Moon") == 0) {
        canvas_draw_disc(canvas, x, y, 5);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_disc(canvas, x + 3, y - 2, 4);
        canvas_set_color(canvas, ColorBlack);
    } else if(strcmp(game, "X") == 0 || strcmp(game, "Y") == 0) {
        for(int thick = 0; thick < 3; thick++) {
            const int left = x - 6 + thick, right = x + 4 + thick;
            if(game[0] == 'X') {
                canvas_draw_line(canvas, left, y - 5, right, y + 5);
                canvas_draw_line(canvas, right, y - 5, left, y + 5);
            } else {
                canvas_draw_line(canvas, left, y - 5, x - 1 + thick, y);
                canvas_draw_line(canvas, right, y - 5, x - 1 + thick, y);
                canvas_draw_line(canvas, x - 1 + thick, y, x - 1 + thick, y + 5);
            }
        }
    } else if(strcmp(game, "Omega Ruby") == 0) {
        canvas_draw_disc(canvas, x, y - 1, 5);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_disc(canvas, x, y - 1, 3);
        canvas_draw_box(canvas, x - 1, y + 1, 3, 4);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, x - 5, y + 4, 4, 2);
        canvas_draw_box(canvas, x + 2, y + 4, 4, 2);
    } else if(strcmp(game, "Alpha Sapphire") == 0) {
        canvas_draw_disc(canvas, x - 2, y, 4);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_disc(canvas, x - 2, y, 2);
        canvas_set_color(canvas, ColorBlack);
        for(int thick = 0; thick < 2; thick++) {
            canvas_draw_line(canvas, x + 4 + thick, y - 4, x + 1 + thick, y + 1);
            canvas_draw_line(canvas, x + 1 + thick, y + 1, x + 4 + thick, y + 4);
        }
    } else {
        canvas_draw_str_aligned(canvas, x, y + 4, AlignCenter, AlignBottom, "3DS");
        return;
    }
    for(int side = -1; side <= 1; side += 2) {
        for(int i = ultra ? 0 : 1; i < (ultra ? 3 : 2); i++)
            canvas_draw_line(
                canvas,
                x + side * 11,
                y - 3 + i * 3,
                x + side * (ultra ? 30 - 5 * i : 28),
                y - 3 + i * 3);
    }
}

/* A 3DS game card, its label showing the game. */
static void draw_cartridge(Canvas* canvas, const Dex* dex) {
    canvas_draw_rbox(canvas, 24, 2, 80, 61, 4);
    canvas_draw_box(canvas, 100, 8, 7, 14); /* the tab a 3DS card has at one side */
    canvas_set_color(canvas, ColorWhite);
    for(int x = 34; x < 94; x += 6)
        canvas_draw_box(canvas, x, 55, 3, 5);
    canvas_draw_rbox(canvas, 28, 6, 72, 45, 2);
    canvas_set_color(canvas, ColorBlack);
    draw_emblem(canvas, chosen(&dex->games), 64, 13);
    canvas_draw_line(canvas, 32, 20, 95, 20);
    draw_label(
        canvas, 33, chosen(&dex->games), dex->inside, on_loose(&dex->games) ? "gift" : "language");
}

/* A card reader with an antenna and a light, its screen showing the language. */
static void draw_reader(Canvas* canvas, const Dex* dex) {
    canvas_draw_box(canvas, 93, 0, 3, 10);
    canvas_draw_rbox(canvas, 22, 7, 84, 57, 7);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_disc(canvas, 34, 15, 3);
    for(int y = 12; y <= 18; y += 3)
        canvas_draw_line(canvas, 46, y, 82, y);
    canvas_draw_rbox(canvas, 28, 24, 72, 32, 3);
    const int dots = dex->languages.count, left = 64 - (dots * 7 - 3) / 2;
    for(int i = 0; i < dots; i++) {
        if(i == dex->languages.selected) {
            canvas_draw_box(canvas, left + i * 7, 58, 4, 4);
        } else {
            canvas_draw_box(canvas, left + i * 7 + 1, 59, 2, 2);
        }
    }
    canvas_set_color(canvas, ColorBlack);
    draw_label(canvas, 40, chosen(&dex->languages), dex->inside, "gift");
}

static void draw_gifts(Canvas* canvas, const Dex* dex, uint32_t tick) {
    static const uint8_t* const icons[] = {icon_radio, icon_card, icon_item, icon_bp, icon_bean};
    draw_title(canvas, chosen(&dex->ways), tick, dex->ways.count > 1);
    const bool bar = dex->gift_count > ROWS;
    for(int row = 0; row < ROWS && dex->top + row < dex->gift_count; row++) {
        const Gift* gift = &dex->gifts[dex->top + row];
        const int y = 15 + row * ROW_HEIGHT;
        const bool selected = dex->top + row == dex->selected;
        if(selected) {
            canvas_draw_rbox(canvas, 0, y, bar ? 123 : 128, ROW_HEIGHT, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_xbm(
            canvas, 2, y + 1, 10, 10, icons[gift->kind < COUNT_OF(icons) ? gift->kind : 0] + 1);
        int x = 15;
        if(gift->species) {
            char number[8];
            snprintf(number, sizeof(number), "%03u", gift->species);
            canvas_draw_str(canvas, x, y + 9, number);
            x += 21;
        }
        draw_text(canvas, x, y + 9, (bar ? 120 : 125) - x, gift->title, selected ? tick : 0);
        canvas_set_color(canvas, ColorBlack);
    }
    if(bar) elements_scrollbar_pos(canvas, 128, 15, 48, dex->selected, dex->gift_count);
}

void dex_draw(Canvas* canvas, Dex* dex, uint32_t tick) {
    canvas_set_font(canvas, FontSecondary);
    if(!dex->games.count) {
        draw_title(canvas, "No gifts yet", 0, false);
        canvas_draw_str(canvas, 3, 28, "Copy the game folders to");
        canvas_draw_str(canvas, 3, 39, "SD/apps_data/pokeuds_gift");
    } else if(dex->page == PageGames) {
        draw_cartridge(canvas, dex);
        if(dex->games.count > 1) draw_flip_arrows(canvas);
    } else if(dex->page == PageLanguages) {
        draw_reader(canvas, dex);
        if(dex->languages.count > 1) draw_flip_arrows(canvas);
    } else {
        draw_gifts(canvas, dex, tick);
    }
}
