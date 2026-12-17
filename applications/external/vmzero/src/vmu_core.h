/*
 * A VMU (Sanyo LC86K CPU, timers, buttons, screen, buzzer) emulated in plain
 * C, with the software BIOS standing in for Sega's. Its behaviour is that of
 * libevmu (MIT), from which it is derived; see vmu_core.c. No floating point,
 * no heap after vmu_core_create, no other library.
 *
 * Deliberate deviations from upstream PSP2DC, each also checked by
 * tools/vendor-check.sh:
 *
 *   1. Trimmed flash. A game costs its own blocks instead of a fixed 128 KiB,
 *      via vmu_core_create_sized(), and vmu_core_flash_mut()/flash_len()/
 *      flash_dirty()/flash_clean() expose the card for saving.
 *   2. game_blocks() straight from a short image, so a game smaller than the
 *      card it was cut from still reports where it ends.
 *   3. vmu_core_halted() and vmu_core_screen_on(), so the host can stop
 *      stepping and darken the backlight without faking the BIOS.
 *   4. Waking a sleeping game (see vmu_core_halted below).
 *   5. EXIT_EX (0x1F0) named as VMU_BIOS_EXIT_EX, so the host can tell a game
 *      that ended itself from an unknown BIOS entry (see vmu_core_bios_exit).
 *
 * Deviation 4 is not a port of an upstream fix: libevmu has the same freeze,
 * since its evmu_cpu.h still carries the TODO "implement/respect halted flags".
 * If upstream ever fixes it, expect to reconcile the two.
 */
#ifndef PSP2DC_VMU_CORE_H
#define PSP2DC_VMU_CORE_H

#include <stddef.h>
#include <stdint.h>

typedef struct VmuCore VmuCore;

/* the VMU's whole flash: a full card image */
#define VMU_CORE_FLASH_BYTES (128 * 1024)
/* the largest a game can be: the BIOS gives a game one run from block 0,
 * at most 128 blocks (Sega VMU manual) */
#define VMU_CORE_GAME_BYTES  (128 * 512)

/* the buttons, as vmu_core_set_buttons takes them */
#define VMU_BTN_UP    0x01
#define VMU_BTN_DOWN  0x02
#define VMU_BTN_LEFT  0x04
#define VMU_BTN_RIGHT 0x08
#define VMU_BTN_A     0x10
#define VMU_BTN_B     0x20
#define VMU_BTN_MODE  0x40
#define VMU_BTN_SLEEP 0x80

/* the icons, as vmu_core_icons gives them */
#define VMU_ICON_FILE  0x1
#define VMU_ICON_GAME  0x2
#define VMU_ICON_CLOCK 0x4
#define VMU_ICON_FLASH 0x8

/* The BIOS entry a game calls to leave itself: MODE's "back to the BIOS menu".
 * libevmu's EVMU_BIOS_SUBROUTINE_EXIT_EX. A game that is over, or whose idle
 * timeout expires, calls this and never returns -- so vmu_core_bios_exit()
 * reporting this address means the game has finished, not that it is busy. */
#define VMU_BIOS_EXIT_EX 0x1f0

/* flash_len is how much card the core gets (VMU_CORE_GAME_BYTES suits a single
 * game); NULL when out of memory */
VmuCore* vmu_core_create(void); /* VMU_CORE_GAME_BYTES */
VmuCore* vmu_core_create_sized(uint32_t flash_len);
void vmu_core_destroy(VmuCore* c);

/* the whole card (a VMU file system with the game at block 0); a shorter
 * image is padded with zeroes */
/* copies up to flash_len bytes; the rest of the card reads as zeroes */
void vmu_core_load_flash(VmuCore* c, const uint8_t* img, size_t bytes);
/* power on: the game starts at 0, as the BIOS leaves it; the buttons are released */
void vmu_core_reset(VmuCore* c);
/* the VMU's clock (the BIOS keeps it in RAM); after vmu_core_reset */
void vmu_core_set_datetime(VmuCore* c, int year, int month, int day, int hour, int min, int sec);
void vmu_core_set_buttons(VmuCore* c, unsigned bits); /* VMU_BTN_*, 1 = held */
/* advance the VMU by this much of its time */
void vmu_core_run(VmuCore* c, uint32_t microseconds);

int vmu_core_pixel(const VmuCore* c, int x, int y); /* x < 48, y < 32; 1 = dark */
void vmu_core_lcd(const VmuCore* c, uint8_t out[32][48]);
unsigned vmu_core_icons(const VmuCore* c); /* VMU_ICON_* */
int vmu_core_screen_on(const VmuCore* c);
/* the buzzer: 0 when silent, else 1 with its period and the length of its
 * low part, both in counts of the 1/6 quartz cycle (183 us) */
int vmu_core_tone(const VmuCore* c, unsigned* period, unsigned* inv_pulse);
/* the card image, writable: read a game straight into it, no second buffer */
uint8_t* vmu_core_flash_mut(VmuCore* c);
const uint8_t* vmu_core_flash(const VmuCore* c); /* flash_len bytes */
uint32_t vmu_core_flash_len(const VmuCore* c);
/* the lowest byte written since the last clear, or -1; a host that saves to disk
 * can skip its diff when a game wrote nothing */
int32_t vmu_core_flash_dirty(const VmuCore* c);
void vmu_core_flash_clean(VmuCore* c);
/* -1 while the game runs; once it has left (MODE's exit, SLEEP, or any BIOS
 * entry the emulated BIOS does not provide) the BIOS address it called. The
 * VMU then idles in the BIOS and the screen keeps its last picture.
 * VMU_BIOS_EXIT_EX means the game ended itself, which is the one case where
 * there is nothing left to play: see the deviation notes at the top. */
int vmu_core_bios_exit(const VmuCore* c);
/* Whether the CPU is halted rather than running: PCON's low bit, normally cleared
 * by a port interrupt. Exposing it lets the host darken the backlight and stop
 * stepping without faking the BIOS's own sleep routine. */
int vmu_core_halted(const VmuCore* c);
/* The Flipper Zero has six buttons where a VMU has eight: MODE and SLEEP do not
 * exist here. MODE is not implemented -- it needs the BIOS's GAME/TIME/FILE
 * screens, which this app does not have -- and SLEEP is not a key either. But a
 * game's own idle timeout can halt the CPU and only SLEEP wakes it, so a button
 * press is reported to a halted game as SLEEP and the game resumes. */

#endif
