/*
 * Unit tests for everything in the emulator that does not need a Flipper Zero.
 *
 * vmu_core.c has no SDK dependency, which is what lets it run on the host -- so
 * the CPU, the BIOS shim, the LCD, the buzzer and the card flash can all be
 * asserted here, in milliseconds, instead of on hardware.
 *
 * There are no game files. Each test hand-assembles the handful of opcodes it
 * needs into a card image: a real .VMS would tie the suite to a binary nobody
 * can review in a diff, and to one game's behaviour rather than to ours. Where a
 * test wants "a game that halts", it writes the four bytes that halt.
 *
 *   just test
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "vmu_core.h"

static int failures;
static int checks;
static const char* current_test;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        checks++;                                                                      \
        if(!(cond)) {                                                                  \
            failures++;                                                                \
            printf("  FAIL %s:%d [%s] %s\n", __FILE__, __LINE__, current_test, #cond); \
        }                                                                              \
    } while(0)

#define CHECK_EQ(actual, expected)                             \
    do {                                                       \
        long a_ = (long)(actual), e_ = (long)(expected);       \
        checks++;                                              \
        if(a_ != e_) {                                         \
            failures++;                                        \
            printf(                                            \
                "  FAIL %s:%d [%s] %s == %ld, expected %ld\n", \
                __FILE__,                                      \
                __LINE__,                                      \
                current_test,                                  \
                #actual,                                       \
                a_,                                            \
                e_);                                           \
        }                                                      \
    } while(0)

/* ---- a card image holding one hand-written program ---------------------- */

typedef struct {
    uint8_t bytes[VMU_CORE_GAME_BYTES];
    size_t len;
} Program;

static void program_start(Program* p) {
    memset(p, 0, sizeof *p);
    p->len = 0;
}

/* Emit a run of opcode bytes, terminated by -1. Opcode encoding is dense and
 * undocumented outside the datasheet, so most helpers below funnel through this
 * rather than each spelling out its own byte arithmetic. */
static void emit(Program* p, ...) {
    va_list ap;
    int b;
    va_start(ap, p);
    while((b = va_arg(ap, int)) != -1)
        p->bytes[p->len++] = (uint8_t)b;
    va_end(ap);
}

/* The opcode tables index a 9-bit direct address as (low bit in the opcode,
 * rest in the operand): DIRECT9 is ((b0 & 1) << 8 | b1). */
/* Most instructions take a 9-bit direct address, split between the low bit of
 * the opcode byte and the following byte -- so the bit has to be folded into the
 * opcode, not emitted beside it. */
#define OP_WITH_DIRECT(base, addr) ((base) | ((addr) >> 8 & 1)), ((addr) & 0xff)

#define OP_NOP  0x00
#define OP_ST   0x12 /* ST direct9,ACC */
#define OP_MOV  0x22 /* MOV direct9,#imm */
#define OP_JMPF 0x21 /* JMPF addr16 */
#define OP_LD   0x02 /* LD ACC,direct9 */

/* Registers, from the special function register block at 0x100. */
#define R_PCON   0x107
#define R_EXT    0x10d
#define R_PSW    0x101
/* The display RAM is memory-mapped at 0x180, not reached through VTRBF: a write
 * to 0x180+ lands in seg[3], which is what vmu_core_pixel() reads. */
#define LCD_BASE 0x180

static VmuCore* boot(const Program* p) {
    VmuCore* c = vmu_core_create();
    if(!c) return NULL;
    vmu_core_load_flash(c, p->bytes, p->len);
    vmu_core_reset(c);
    vmu_core_set_datetime(c, 2026, 3, 14, 12, 0, 0);
    return c;
}

/* One VMU frame is 1/60 s; running whole frames matches what the app does. */
#define FRAME_US 16667u

static void run_frames(VmuCore* c, int n) {
    for(int i = 0; i < n; i++)
        vmu_core_run(c, FRAME_US);
}

/* ---- CPU and flash ------------------------------------------------------ */

static void test_plain_program_does_not_exit(void) {
    Program p;
    program_start(&p);
    emit(&p, OP_NOP, OP_NOP, OP_NOP, OP_NOP, -1);

    VmuCore* c = boot(&p);
    CHECK(c != NULL);
    run_frames(c, 4);
    CHECK_EQ(vmu_core_bios_exit(c), -1);
    vmu_core_destroy(c);
}

static void test_flash_exposes_the_loaded_image(void) {
    Program p;
    program_start(&p);
    emit(&p, 0xAA, 0xBB, 0xCC, -1);

    VmuCore* c = boot(&p);
    const uint8_t* flash = vmu_core_flash(c);
    CHECK_EQ(flash[0], 0xAA);
    CHECK_EQ(flash[1], 0xBB);
    CHECK_EQ(flash[2], 0xCC);
    CHECK_EQ(vmu_core_flash_len(c), VMU_CORE_GAME_BYTES);
    vmu_core_destroy(c);
}

/* A short image is padded to the whole card, so a read past what was loaded is
 * defined rather than out of bounds. */
static void test_short_image_is_zero_padded(void) {
    Program p;
    program_start(&p);
    emit(&p, OP_NOP, -1);

    VmuCore* c = boot(&p);
    const uint8_t* flash = vmu_core_flash(c);
    CHECK_EQ(flash[4096], 0);
    CHECK_EQ(flash[VMU_CORE_GAME_BYTES - 1], 0);
    vmu_core_destroy(c);
}

static void test_trimmed_core_size(void) {
    VmuCore* c = vmu_core_create_sized(4096);
    CHECK(c != NULL);
    CHECK_EQ(vmu_core_flash_len(c), 4096);
    vmu_core_destroy(c);
}

/* flash_dirty is what lets the host skip a disk write when a game wrote nothing,
 * so "nothing written" must be distinguishable from "byte 0 written". */
static void test_flash_dirty_tracks_writes(void) {
    VmuCore* c = vmu_core_create_sized(4096);
    CHECK_EQ(vmu_core_flash_dirty(c), -1);
    vmu_core_flash_clean(c);
    CHECK_EQ(vmu_core_flash_dirty(c), -1);
    vmu_core_destroy(c);
}

/* ---- the LCD ------------------------------------------------------------ */

/* The panel is 48x32 and starts blank, and out-of-range coordinates read as off
 * rather than as whatever follows in memory. */
static void test_lcd_is_blank_and_bounded(void) {
    Program p;
    program_start(&p);
    emit(&p, OP_NOP, -1);

    VmuCore* c = boot(&p);
    CHECK_EQ(vmu_core_pixel(c, 0, 0), 0);
    CHECK_EQ(vmu_core_pixel(c, 47, 31), 0);
    CHECK_EQ(vmu_core_pixel(c, 48, 0), 0);
    CHECK_EQ(vmu_core_pixel(c, 0, 32), 0);
    CHECK_EQ(vmu_core_pixel(c, -1, 0), 0);

    uint8_t lcd[32][48];
    vmu_core_lcd(c, lcd);
    CHECK_EQ(lcd[0][0], 0);
    CHECK_EQ(lcd[31][47], 0);
    vmu_core_destroy(c);
}

/* One display byte is eight pixels, MSB leftmost, which is the bit order the
 * whole renderer depends on. */
static void test_lcd_write_bit_order(void) {
    Program p;
    program_start(&p);
    emit(&p, OP_WITH_DIRECT(OP_MOV, LCD_BASE), 0xF0, -1);
    emit(&p, OP_NOP, OP_NOP, -1);

    VmuCore* c = boot(&p);
    run_frames(c, 2);

    /* 0xF0 is bits 7..4 set, and bit 7 is x=0, so x=0..3 are lit and 4..7 are not. */
    CHECK_EQ(vmu_core_pixel(c, 0, 0), 1);
    CHECK_EQ(vmu_core_pixel(c, 3, 0), 1);
    CHECK_EQ(vmu_core_pixel(c, 4, 0), 0);
    CHECK_EQ(vmu_core_pixel(c, 7, 0), 0);
    vmu_core_destroy(c);
}

static void test_lcd_bytes_tile_the_row(void) {
    Program p;
    program_start(&p);
    emit(&p, OP_WITH_DIRECT(OP_MOV, LCD_BASE + 0), 0x80, -1); /* x=0 */
    emit(&p, OP_WITH_DIRECT(OP_MOV, LCD_BASE + 1), 0x00, -1); /* x=8..15 dark */
    emit(&p, OP_WITH_DIRECT(OP_MOV, LCD_BASE + 2), 0x01, -1); /* x=23 */
    emit(&p, OP_NOP, OP_NOP, -1);

    VmuCore* c = boot(&p);
    run_frames(c, 2);
    CHECK_EQ(vmu_core_pixel(c, 0, 0), 1);
    CHECK_EQ(vmu_core_pixel(c, 8, 0), 0);
    CHECK_EQ(vmu_core_pixel(c, 23, 0), 1);
    vmu_core_destroy(c);
}

/* ---- the BIOS shim ------------------------------------------------------ */

/* A game leaves by switching program memory to the BIOS (EXT bit 0) and jumping
 * to an entry. EXIT_EX is the one that means "I am finished", and the host keys
 * its whole finished-vs-paused behaviour off this exact address. */
static void test_exit_ex_is_reported(void) {
    Program p;
    program_start(&p);
    /* Clearing EXT's low bit makes 0x000 read as the BIOS ROM. The core takes the
     * JMPF that must already follow the write (XCH's rules), so the jump is
     * placed right after it. */
    emit(&p, OP_WITH_DIRECT(OP_MOV, R_EXT), 0x00, -1);
    emit(&p, OP_JMPF, (VMU_BIOS_EXIT_EX >> 8) & 0xff, VMU_BIOS_EXIT_EX & 0xff, -1);
    emit(&p, OP_NOP, OP_NOP, -1);

    VmuCore* c = boot(&p);
    run_frames(c, 4);
    CHECK_EQ(vmu_core_bios_exit(c), VMU_BIOS_EXIT_EX);
    vmu_core_destroy(c);
}

/* Reset must leave the documented power-on state, and must be repeatable: the
 * app resets the core on every game load. */
static void test_reset_state_is_clean_and_repeatable(void) {
    Program p;
    program_start(&p);
    emit(&p, OP_NOP, -1);

    VmuCore* c = boot(&p);
    CHECK_EQ(vmu_core_bios_exit(c), -1);
    CHECK(vmu_core_screen_on(c) != 0);
    CHECK_EQ(vmu_core_halted(c), 0);

    for(int i = 0; i < 3; i++) {
        vmu_core_reset(c);
        CHECK_EQ(vmu_core_bios_exit(c), -1);
        CHECK(vmu_core_screen_on(c) != 0);
        CHECK_EQ(vmu_core_halted(c), 0);
    }
    vmu_core_destroy(c);
}

/* The GAME icon is set at power-on, which is what tells a player a game is in
 * the card. VMU_ICON_* bit order is the app's contract. */
static void test_game_icon_is_set_at_reset(void) {
    Program p;
    program_start(&p);
    emit(&p, OP_NOP, -1);

    VmuCore* c = boot(&p);
    CHECK(vmu_core_icons(c) & VMU_ICON_GAME);
    vmu_core_destroy(c);
}

/* ---- halting and waking ------------------------------------------------- */

/* PCON bit 0 is HALT: a game that sets it is asleep, not finished. The host has
 * to tell those apart, which is why halted() exists at all. */
static void test_halt_is_reported_and_is_not_an_exit(void) {
    Program p;
    program_start(&p);
    emit(&p, OP_WITH_DIRECT(OP_MOV, R_PCON), 0x01, -1); /* HALT */
    emit(&p, OP_NOP, OP_NOP, -1);

    VmuCore* c = boot(&p);
    /* One frame: short of the wake guard, so a freshly halted core stays halted. */
    run_frames(c, 1);
    CHECK(vmu_core_halted(c) != 0);
    CHECK_EQ(vmu_core_bios_exit(c), -1);
    vmu_core_destroy(c);
}

/* A halt that nothing can leave is what the Flipper cannot recover from by
 * itself: the VMU's SLEEP key does not exist here. The wake guard must clear it
 * after WAKE_HALT_FRAMES so a sleeping game does not stay dark for good. This is
 * deviation 4 in vmu_core.h. */
static void test_halt_is_woken_by_a_button(void) {
    Program p;
    program_start(&p);
    emit(&p, OP_WITH_DIRECT(OP_MOV, R_PCON), 0x01, -1); /* HALT */
    emit(&p, OP_NOP, OP_NOP, -1);

    VmuCore* c = boot(&p);
    run_frames(c, 1);
    CHECK(vmu_core_halted(c) != 0);

    /* A press is reported to a halted game as SLEEP, which is what wakes it. */
    vmu_core_set_buttons(c, VMU_BTN_A);
    run_frames(c, 2);
    CHECK_EQ(vmu_core_halted(c), 0);
    vmu_core_set_buttons(c, 0);
    vmu_core_destroy(c);
}

/* ---- the buzzer --------------------------------------------------------- */

/* Silence is the default. The out-params must be left alone, so a caller cannot
 * read a stale period and play a tone that is not there. */
static void test_buzzer_is_silent_at_reset(void) {
    Program p;
    program_start(&p);
    emit(&p, OP_NOP, -1);

    VmuCore* c = boot(&p);
    unsigned period = 12345, inv = 12345;
    CHECK_EQ(vmu_core_tone(c, &period, &inv), 0);
    CHECK_EQ(period, 12345);
    CHECK_EQ(inv, 12345);
    vmu_core_destroy(c);
}

/* ---- main --------------------------------------------------------------- */

typedef struct {
    const char* name;
    void (*fn)(void);
} Test;

static const Test tests[] = {
    {"plain program does not exit", test_plain_program_does_not_exit},
    {"flash exposes the loaded image", test_flash_exposes_the_loaded_image},
    {"short image is zero padded", test_short_image_is_zero_padded},
    {"trimmed core size", test_trimmed_core_size},
    {"flash dirty tracks writes", test_flash_dirty_tracks_writes},
    {"lcd is blank and bounded", test_lcd_is_blank_and_bounded},
    {"lcd write bit order", test_lcd_write_bit_order},
    {"lcd bytes tile the row", test_lcd_bytes_tile_the_row},
    {"exit_ex is reported", test_exit_ex_is_reported},
    {"reset state is clean and repeatable", test_reset_state_is_clean_and_repeatable},
    {"game icon is set at reset", test_game_icon_is_set_at_reset},
    {"halt is reported and is not an exit", test_halt_is_reported_and_is_not_an_exit},
    {"halt is woken by a button", test_halt_is_woken_by_a_button},
    {"buzzer is silent at reset", test_buzzer_is_silent_at_reset},
};

int main(void) {
    int n = (int)(sizeof tests / sizeof tests[0]);
    for(int i = 0; i < n; i++) {
        current_test = tests[i].name;
        tests[i].fn();
    }
    printf("\n%d checks, %d failures, %d tests\n", checks, failures, n);
    return failures ? 1 : 0;
}
