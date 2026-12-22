#include "footer.h"
#include "menu.h"
#include "traffic_view.h"
#include "auto_view.h"
#include "batch_view.h"
#include "footer_font_metrics.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks, screens;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if(!(x)) {                                                                                 \
            fprintf(stderr, "%d: %s\n", __LINE__, #x);                                             \
            exit(1);                                                                               \
        }                                                                                          \
    } while(0)
typedef struct {
    int x, y;
    unsigned w, h;
    char text[24];
} Item;
struct Canvas {
    unsigned width, height, buttons, texts, icons;
    Color color;
    Font font;
    Item body[3], label[3], icon[3];
    uint8_t pixels[64][128], owners[64][128];
};
static FILE* preview;
size_t canvas_width(const Canvas* c) { return c->width; }
size_t canvas_height(const Canvas* c) { return c->height; }
void canvas_set_font(Canvas* c, Font f) { c->font = f; }
void canvas_set_color(Canvas* c, Color color) { c->color = color; }
uint16_t canvas_string_width(Canvas* c, const char* s) {
    (void)c;
    unsigned width = 0, last = 0;
    for(; *s; ++s) {
        last = (unsigned char)*s - 32;
        CHECK(last < 95);
        width += metrics[last].advance;
    }
    if(metrics[last].width)
        width = width - metrics[last].advance + metrics[last].width + metrics[last].offset;
    return (uint16_t)width;
}
static void pixel(Canvas* c, int x, int y) {
    CHECK(x >= 0 && y >= 52 && x < (int)c->width && y < (int)c->height);
    if(c->color == ColorBlack) {
        CHECK(!c->owners[y][x] || c->owners[y][x] == c->buttons);
        c->owners[y][x] = (uint8_t)c->buttons;
    }
    c->pixels[y][x] = (uint8_t)c->color;
}
void canvas_draw_box(Canvas* c, int32_t x, int32_t y, size_t w, size_t h) {
    if(c->color == ColorBlack) {
        CHECK(c->buttons < 3 && y == 52 && h == 12);
        c->body[c->buttons++] = (Item){.x = x, .y = y, .w = (unsigned)w, .h = (unsigned)h};
    }
    for(unsigned j = 0; j < h; ++j)
        for(unsigned i = 0; i < w; ++i)
            pixel(c, x + i, y + j);
}
void canvas_draw_line(Canvas* c, int32_t x, int32_t y, int32_t end_x, int32_t end_y) {
    CHECK(x == end_x && y >= end_y);
    for(int i = end_y; i <= y; ++i)
        pixel(c, x, i);
}
void canvas_draw_xbm(Canvas* c, int32_t x, int32_t y, size_t w, size_t h, const uint8_t* data) {
    CHECK(c->color == ColorWhite && c->icons < 3 && h == 7 && (w == 7 || w == 4));
    c->icon[c->icons++] = (Item){.x = x, .y = y, .w = (unsigned)w, .h = (unsigned)h};
    for(unsigned j = 0; j < h; ++j)
        for(unsigned i = 0; i < w; ++i)
            if(data[j] & (1u << i)) {
                CHECK(c->pixels[y + j][x + i]);
                pixel(c, x + i, y + j);
            }
}
void canvas_draw_str(Canvas* c, int32_t x, int32_t y, const char* text) {
    CHECK(c->color == ColorWhite && c->font == FontSecondary && c->texts < 3);
    Item* label = &c->label[c->texts];
    const Item* b = &c->body[c->texts++];
    *label = (Item){.x = x, .y = y, .w = canvas_string_width(c, text)};
    snprintf(label->text, sizeof(label->text), "%s", text);
    CHECK(y == 61 && x >= b->x && x + (int)label->w <= b->x + (int)b->w);
}
static void render(const char* name, const FwMenuView* v, bool full_labels) {
    Canvas c = {.width = 128, .height = 64, .color = ColorWhite, .font = FontPrimary};
    memset(c.pixels, 0x5a, 52 * 128); /* Content above the footer must survive. */
    fw_footer_draw(&c, v->left, v->center, v->right);
    const char* labels[] = {v->left, v->center, v->right};
    unsigned n = 0;
    for(unsigned i = 0; i < 3; ++i) {
        if(!labels[i][0])
            continue;
        CHECK(strcmp(labels[i], "Back") != 0); /* Dedicated hardware key. */
        CHECK(c.icon[n].w == (i == 1 ? 7 : 4));
        if(full_labels)
            CHECK(!strcmp(labels[i], c.label[n].text));
        if(n)
            CHECK(c.body[n - 1].x + (int)c.body[n - 1].w < c.body[n].x);
        ++n;
    }
    CHECK(c.buttons == n && c.texts == n && c.icons == n && c.color == ColorBlack);
    CHECK(c.pixels[51][0] == 0x5a && c.pixels[51][127] == 0x5a);
    /* No two buttons share an edge: even their sloped tails retain a white gap. */
    unsigned last = 0;
    bool gap = true;
    for(unsigned x = 0; x < c.width; ++x) {
        unsigned owner = c.owners[63][x];
        if(owner && owner != last) {
            CHECK(gap);
            last = owner;
        }
        gap = owner == 0;
    }
    if(preview && name) {
        fprintf(preview, "{\"name\":\"%s\",\"pixels\":\"", name);
        for(unsigned y = 52; y < 64; ++y)
            for(unsigned x = 0; x < 128; ++x)
                fputc(c.pixels[y][x] ? '1' : '0', preview);
        fprintf(preview, "\",\"labels\":[");
        for(unsigned i = 0; i < c.texts; ++i)
            fprintf(preview, "%s{\"x\":%d,\"y\":%d,\"text\":\"%s\"}", i ? "," : "", c.label[i].x,
                    c.label[i].y, c.label[i].text);
        fprintf(preview, "]}\n");
    }
    ++screens;
}
static void menus(void) {
    FwDiscovery d = {.target_valid = true,
                     .aps_valid = true,
                     .clients_valid = true,
                     .ap_count = 1,
                     .client_count = 1};
    strcpy(d.selected.mac, "02:00:00:00:00:01");
    d.aps[0] = d.selected;
    strcpy(d.clients[0].mac, "02:00:00:00:00:02");
    for(unsigned page = FwMenuHome; page <= FwMenuExiting; ++page) {
        FwMenu m = {.page = (FwMenuPage)page};
        strcpy(m.detail_bssid, d.selected.mac);
        strcpy(m.detail_client, d.clients[0].mac);
        for(unsigned valid = 0; valid < 2; ++valid) {
            d.target_valid = d.aps_valid = d.clients_valid = valid != 0;
            for(unsigned option = 0; option < 4; ++option) {
                m.traffic_option = option;
                m.traffic_deauth = option % 2 != 0;
                FwMenuView v;
                fw_menu_view(&m, &d, 1000, &v);
                render(NULL, &v, true);
            }
        }
    }
    const struct {
        const char* name;
        FwMenuPage page;
    } cases[] = {{"Selected AP", FwMenuSelected},
                 {"Client list", FwMenuClients},
                 {"AP list", FwMenuAps},
                 {"AP details", FwMenuAp},
                 {"Scan setup", FwMenuScanSetup},
                 {"Watch clients", FwMenuWatchClients},
                 {"Client details", FwMenuClient},
                 {"Traffic settings", FwMenuTraffic},
                 {"Capture review", FwMenuTrafficConfirm},
                 {"About", FwMenuAbout},
                 {"Auto review", FwMenuAutoConfirm},
                 {"Terminal / SD", FwMenuStatus},
                 {"Startup failure", FwMenuStartupError},
                 {"Exiting", FwMenuExiting},
                 {"Busy / Cancel", FwMenuBusy},
                 {"Notice", FwMenuMessage},
                 {"Home", FwMenuHome}};
    d.target_valid = d.aps_valid = d.clients_valid = true;
    for(unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        FwMenu m = {.page = cases[i].page};
        strcpy(m.detail_bssid, d.selected.mac);
        strcpy(m.detail_client, d.clients[0].mac);
        FwMenuView v;
        fw_menu_view(&m, &d, 1000, &v);
        render(cases[i].name, &v, true);
        if(m.page == FwMenuAbout)
            for(unsigned page = 1; page < 5; ++page) {
                m.about_page = (uint8_t)page;
                fw_menu_view(&m, &d, 1000, &v);
                render(page == 1   ? "About board"
                       : page == 2 ? "About board build"
                       : page == 3 ? "About app"
                                   : "About last",
                       &v, true);
            }
    }
    for(unsigned state = FwMenuIdle; state <= FwMenuComplete; ++state) {
        FwMenu m = {.page = FwMenuStatus, .operation = (FwMenuOperation)state};
        FwMenuView v;
        fw_menu_view(&m, &d, 0, &v);
        render(NULL, &v, true);
    }
    FwTraffic t = {0};
    FwMenuView v;
    for(unsigned phase = FwTrafficIdle; phase <= FwTrafficError; ++phase) {
        t.phase = (FwTrafficPhase)phase;
        fw_traffic_view(&t, "test.pcap", 0, &v);
        render(NULL, &v, true);
    }
    t.phase = FwTrafficRunning;
    fw_traffic_view(&t, "test.pcap", 0, &v);
    render("Capture / Stop", &v, true);
    t.phase = FwTrafficDone;
    fw_traffic_view(&t, "test.pcap", 0, &v);
    render("Capture result", &v, true);
    t.phase = FwTrafficRunning;
    t.finishing = true;
    fw_traffic_view(&t, "test.pcap", 0, &v);
    render("Capture saving", &v, true);
    t.finishing = false;
    FwAuto a = {.discovery = &d, .traffic = &t};
    for(unsigned phase = FwAutoIdle; phase <= FwAutoError; ++phase) {
        static const char* names[] = {
            "Auto idle",           "Auto watch / Stop", "Auto next / Stop",
            "Auto capture / Stop", "Auto saving",       "Auto report",
            "Auto incomplete",     "Auto cancelled",    "Auto error"};
        a.phase = (FwAutoPhase)phase;
        fw_auto_view(&a, 0, &v);
        render(names[phase], &v, true);
    }
    FwMenu m = {.page = FwMenuBatchSelect, .batch_selection = 1};
    fw_menu_view(&m, &d, 0, &v);
    render("Batch picker", &v, true);
    m.page = FwMenuBatchReview;
    for(unsigned option = 0; option < 4; ++option) {
        m.batch_option = option;
        fw_menu_view(&m, &d, 0, &v);
        render("Batch review", &v, true);
    }
    static FwBatch batch;
    batch.automation = &a;
    batch.count = 2;
    batch.entries[0].ap = d.selected;
    m.page = FwMenuBatchRun;
    m.batch_count = 2;
    for(unsigned phase = FwBatchNext; phase <= FwBatchError; ++phase) {
        batch.phase = (FwBatchPhase)phase;
        fw_batch_view(&batch, &m, 0, &v);
        render("Batch runtime", &v, true);
    }
    m.page = FwMenuBatchResults;
    fw_batch_view(&batch, &m, 0, &v);
    render("Batch results", &v, true);
    m.page = FwMenuBatchDetail;
    fw_batch_view(&batch, &m, 0, &v);
    render("Batch detail", &v, true);
}
int main(void) {
    preview = fopen(".tools/tests/footer-preview.jsonl", "wb");
    CHECK(preview);
    menus();
    CHECK(fclose(preview) == 0);
    preview = NULL;
    /* Exercise future combinations with wide/narrow labels and all key masks. */
    for(unsigned mask = 0; mask < 8; ++mask) {
        FwMenuView v = {0};
        if(mask & 1)
            strcpy(v.left, "WWWWWWWWWWWWWWWWWWWWWWW");
        if(mask & 2)
            strcpy(v.center, "Watch clients and more");
        if(mask & 4)
            strcpy(v.right, "iiiiiiiiiiiiiiiiiiiiiii");
        render(NULL, &v, false);
    }
    printf("Footer: %u render scenarios passed\n", screens);
    return 0;
}
