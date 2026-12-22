#include "about.h"
#include "footer.h"
#include "version.h"
#include "footer_font_metrics.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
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
    Font font;
    Color color;
    char text[32];
} Label;
struct Canvas {
    uint8_t pixels[64][128];
    Color color;
    Font font;
    Label labels[8];
    unsigned label_count;
    bool footer, bounds_error;
};
size_t canvas_width(const Canvas* c) {
    (void)c;
    return 128;
}
size_t canvas_height(const Canvas* c) {
    (void)c;
    return 64;
}
void canvas_set_font(Canvas* c, Font f) { c->font = f; }
void canvas_set_color(Canvas* c, Color color) { c->color = color; }
uint16_t canvas_string_width(Canvas* c, const char* text) {
    unsigned width = 0;
    /* Primary's 7-pixel maximum advance gives a conservative text bound. */
    for(; *text; ++text) {
        CHECK((unsigned char)*text >= 32 && (unsigned char)*text <= 126);
        width += c->font == FontPrimary ? 7 : metrics[(unsigned char)*text - 32].advance;
    }
    if(c->font == FontSecondary && width) {
        unsigned last = (unsigned char)text[-1] - 32;
        if(metrics[last].width)
            width = width - metrics[last].advance + metrics[last].width + metrics[last].offset;
    }
    return (uint16_t)width;
}
static void pixel(Canvas* c, int x, int y) {
    if(x < 0 || x >= 128 || y < (c->footer ? 52 : 0) || y >= (c->footer ? 64 : 52)) {
        c->bounds_error = true;
        return;
    }
    c->pixels[y][x] = c->color == ColorBlack;
}
void canvas_draw_box(Canvas* c, int32_t x, int32_t y, size_t w, size_t h) {
    for(size_t j = 0; j < h; ++j)
        for(size_t i = 0; i < w; ++i)
            pixel(c, x + (int)i, y + (int)j);
}
void canvas_draw_line(Canvas* c, int32_t x, int32_t y, int32_t ex, int32_t ey) {
    CHECK(x == ex || y == ey);
    for(;;) {
        pixel(c, x, y);
        if(x == ex && y == ey)
            break;
        x += (ex > x) - (ex < x);
        y += (ey > y) - (ey < y);
    }
}
void canvas_draw_xbm(Canvas* c, int32_t x, int32_t y, size_t w, size_t h, const uint8_t* data) {
    size_t stride = (w + 7) / 8;
    for(size_t j = 0; j < h; ++j)
        for(size_t i = 0; i < w; ++i)
            if(data[j * stride + i / 8] & (1u << (i % 8)))
                pixel(c, x + (int)i, y + (int)j);
}
void canvas_draw_str(Canvas* c, int32_t x, int32_t y, const char* text) {
    unsigned width = canvas_string_width(c, text);
    CHECK(x >= 0 && x + width <= 128 && y >= 8 && y < (c->footer ? 64 : 52));
    CHECK(c->label_count < 8);
    if(!c->footer)
        CHECK(x >= 46); /* Text cannot collide with the sprite. */
    Label* label = &c->labels[c->label_count++];
    *label = (Label){.x = x, .y = y, .font = c->font, .color = c->color};
    snprintf(label->text, sizeof(label->text), "%s", text);
}
int main(void) {
    FILE* preview = fopen(".tools/tests/about-preview.jsonl", "w");
    CHECK(preview);
    uint8_t previous[64][128] = {{0}};
    const uint8_t frames[] = {0, 1, 2, 3, 255};
    for(unsigned f = 0; f < sizeof(frames); ++f) {
        Canvas c = {0};
        fw_about_draw(&c, frames[f]);
        CHECK(!c.bounds_error && c.label_count == 4 && c.color == ColorBlack);
        CHECK(!strcmp(c.labels[2].text, "v" FW_VERSION));
        CHECK(!strcmp(c.labels[3].text, "securecodelabs"));
        if(f && f < 4)
            CHECK(memcmp(previous, c.pixels, sizeof(previous)));
        memcpy(previous, c.pixels, sizeof(previous));
        c.footer = true;
        fw_footer_draw(&c, "", "", "Details");
        CHECK(!c.bounds_error && c.label_count == 5 && c.color == ColorBlack);
        CHECK(!strcmp(c.labels[4].text, "Details"));
        CHECK(!memcmp(previous, c.pixels, 52 * 128));
        fprintf(preview, "{\"frame\":%u,\"pixels\":\"", frames[f]);
        for(unsigned y = 0; y < 64; ++y)
            for(unsigned x = 0; x < 128; ++x)
                fputc(c.pixels[y][x] ? '1' : '0', preview);
        fprintf(preview, "\",\"labels\":[");
        for(unsigned i = 0; i < c.label_count; ++i) {
            Label* l = &c.labels[i];
            fprintf(preview, "%s{\"x\":%d,\"y\":%d,\"font\":%u,\"black\":%u,\"text\":\"%s\"}",
                    i ? "," : "", l->x, l->y, (unsigned)l->font, l->color == ColorBlack, l->text);
        }
        fprintf(preview, "]}\n");
    }
    CHECK(fclose(preview) == 0);
    printf("About artwork: 5 frames, %u assertions passed\n", checks);
    return 0;
}
