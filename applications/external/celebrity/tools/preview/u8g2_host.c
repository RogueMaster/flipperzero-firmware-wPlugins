/* Just enough u8g2 for render.c to draw on the host.
 *
 * The firmware's u8g2 is trimmed for the device: its display driver
 * (lib/u8g2/u8g2_glue.c) talks STM32 SPI and its 128x64 display_info struct is
 * static there, and two families of functions it references are not built at
 * all. u8g2 sizes its framebuffer from display_info, so this file supplies a
 * hardware-free display carrying the same numbers, plus the missing symbols.
 *
 * Nothing here draws anything: render.c owns the drawing, and draws only through
 * calls the device's canvas also makes.
 */
#include <stdint.h>
#include <u8g2.h>

/* The 128x64 panel as the firmware describes it (u8g2_glue.c:110). The timing
 * fields are along for the ride — no bus is ever touched — but the tile and
 * pixel dimensions are what u8g2 lays the framebuffer out from, so they have to
 * be right. */
static const u8x8_display_info_t host_display_info = {
    .chip_enable_level = 0,
    .chip_disable_level = 1,
    .post_chip_enable_wait_ns = 150,
    .pre_chip_disable_wait_ns = 50,
    .reset_pulse_width_ms = 1,
    .post_reset_wait_ms = 1,
    .sda_setup_time_ns = 50,
    .sck_pulse_width_ns = 120,
    .sck_clock_hz = 4000000UL,
    .spi_mode = 0,
    .i2c_bus_clock_100kHz = 4,
    .data_setup_time_ns = 40,
    .write_pulse_width_ns = 80,
    .tile_width = 16, /* 16 * 8 = 128 */
    .tile_height = 8, /*  8 * 8 =  64 */
    .default_x_offset = 0,
    .flipmode_x_offset = 4,
    .pixel_width = 128,
    .pixel_height = 64};

static uint8_t host_display_cb(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) {
    (void)arg_int;
    (void)arg_ptr;
    switch(msg) {
    case U8X8_MSG_DISPLAY_SETUP_MEMORY:
        u8x8_d_helper_display_setup_memory(u8x8, &host_display_info);
        break;
    case U8X8_MSG_DISPLAY_INIT:
        u8x8_d_helper_display_init(u8x8);
        break;
    default:
        break; /* a commit would go to the panel here; there is no panel */
    }
    return 1;
}

static uint8_t host_noop_cb(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) {
    (void)u8x8, (void)msg, (void)arg_int, (void)arg_ptr;
    return 1;
}

void u8g2_host_setup(u8g2_t* u8g2) {
    u8g2_SetupDisplay(u8g2, host_display_cb, u8x8_cad_001, host_noop_cb, host_noop_cb);
}

/* --- Symbols the firmware's trimmed u8g2 expects from elsewhere ---------------
 *
 * u8g2_font.c calls these when a font carries a kerning table; both fonts the
 * canvas uses are "_tr" variants, which carry none, so the call sites are never
 * reached. Upstream u8g2 ships them in u8x8_capture.c and a kerning file the
 * firmware leaves out, and the linker wants them whether or not they run. */

uint8_t u8g2_GetKerning(u8g2_t* u8g2, u8g2_kerning_t* kerning, uint16_t e1, uint16_t e2) {
    (void)u8g2, (void)kerning, (void)e1, (void)e2;
    return 0;
}

uint8_t u8g2_GetKerningByTable(u8g2_t* u8g2, const uint16_t* kt, uint16_t e1, uint16_t e2) {
    (void)u8g2, (void)kt, (void)e1, (void)e2;
    return 0;
}

uint8_t u8x8_capture_get_pixel_1(uint16_t x, uint16_t y, uint8_t* dest_ptr, uint8_t tile_width) {
    (void)x, (void)y, (void)dest_ptr, (void)tile_width;
    return 0;
}

uint8_t u8x8_capture_get_pixel_2(uint16_t x, uint16_t y, uint8_t* dest_ptr, uint8_t tile_width) {
    (void)x, (void)y, (void)dest_ptr, (void)tile_width;
    return 0;
}

void u8x8_capture_write_pbm_pre(uint8_t tw, uint8_t th, void (*out)(const char* s)) {
    (void)tw, (void)th, (void)out;
}

void u8x8_capture_write_pbm_buffer(
    uint8_t* buffer,
    uint8_t tw,
    uint8_t th,
    uint8_t (*get_pixel)(uint16_t, uint16_t, uint8_t*, uint8_t),
    void (*out)(const char* s)) {
    (void)buffer, (void)tw, (void)th, (void)get_pixel, (void)out;
}

void u8x8_capture_write_xbm_pre(uint8_t tw, uint8_t th, void (*out)(const char* s)) {
    (void)tw, (void)th, (void)out;
}

void u8x8_capture_write_xbm_buffer(
    uint8_t* buffer,
    uint8_t tw,
    uint8_t th,
    uint8_t (*get_pixel)(uint16_t, uint16_t, uint8_t*, uint8_t),
    void (*out)(const char* s)) {
    (void)buffer, (void)tw, (void)th, (void)get_pixel, (void)out;
}
