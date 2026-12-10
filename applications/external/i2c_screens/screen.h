#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef enum {
    PCF,
    MCP,
    ST7032,
    SSD1306,
    SH1106,
    DRIVER_COUNT
} Driver;
typedef struct {
    Driver driver;
    uint8_t address, cols, rows, height, contrast;
    uint8_t pin[8];
    bool bl_active_high;
} Config;
typedef struct {
    Config c;
    bool ok, light, on, invert;
    uint8_t fb[1024];
    uint32_t tx_ok, tx_err;
} Screen;
extern const char* const driver_names[DRIVER_COUNT];
void screen_defaults(Config* c, Driver d);
void screen_begin(Screen* s, const Config* c);
void screen_init(Screen* s);
void screen_clear(Screen* s);
void screen_text(Screen* s, const char* text);
void screen_pattern(Screen* s, unsigned p);
void screen_glyph(Screen* s, const uint8_t glyph[8], uint8_t slot);
void screen_map(Screen* s, unsigned page);
void screen_light(Screen* s, bool on);
void screen_power(Screen* s, bool on);
void screen_cursor(Screen* s, unsigned mode);
void screen_contrast(Screen* s, uint8_t v);
void screen_invert(Screen* s, bool v);
void screen_scroll(Screen* s, bool right);
bool screen_oled(const Config* c);
bool screen_diagnostic_write(Screen* s);
bool bus_tx(uint8_t addr, const uint8_t* data, size_t n);
bool bus_probe(uint8_t addr);
void wait_ms(uint32_t n);
void wait_us(uint32_t n);
