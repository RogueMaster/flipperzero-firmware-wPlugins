#pragma once
/* Persistent user settings: types, defaults and the settings.txt codec.
 * No furi includes, so the codec builds in the host tests. The SD file
 * I/O lives in settings_file.c. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* RX modes the user can pick from Settings.
 *
 *   T1   — 868.95 MHz, 100 kbps 3-of-6 encoded, sync 0x543D.
 *          Used by older Techem firmware and most Diehl/Itron meters.
 *
 *   C1   — 868.95 MHz, 100 kbps NRZ, sync 0x543D 0x54CD / 0x543D 0x543D.
 *          The slicer auto-detects Format A (0xCD) vs Format B (0x3D).
 *          Used by newer Techem firmware (v0x6A) and many Kamstrup units.
 *
 *   CT   — Combined T+C scan on a single CC1101 config. The sync word is
 *          identical for both modes; we route on the bytes after
 *          sync (54 CD / 54 3D = C1, anything else = T1 chip stream).
 *          Recommended default — doubles coverage with no extra battery
 *          cost compared to single-mode listening.
 *
 *   S1   — 868.30 MHz, 32.768 kchip/s Manchester. Older drinking-water and
 *          gas meters. Lower bit rate but very long range.                */
typedef enum {
    WmbusModeT1 = 0,
    WmbusModeC1, /* auto Format A / Format B               */
    WmbusModeCT, /* combined T+C — recommended default     */
    WmbusModeS1,
    WmbusMode_Count,
} WmbusMode;

typedef enum {
    WmbusFilterAll = 0, /* show every meter                     */
    WmbusFilterTop10, /* show 10 strongest signals only       */
    WmbusFilterTop5, /* show 5  strongest signals only       */
    WmbusFilterTop3, /* show 3  strongest signals only       */
    WmbusFilterMine, /* show pinned (favourite) meters only  */
    WmbusFilter_Count,
} WmbusFilter;

/* Groups of meter types (meter_type.h), on top of WmbusFilter. */
typedef enum {
    WmbusTypeAll = 0,
    WmbusTypeWater, /* cold, hot                            */
    WmbusTypeHeat, /* heat, cooling, steam                 */
    WmbusTypeHca, /* heat cost allocators                 */
    WmbusTypeElectricity,
    WmbusTypeGas,
    WmbusTypeOther, /* sensors, waste water, unknown types  */
    WmbusType_Count,
} WmbusTypeFilter;

typedef enum {
    WmbusSortRssi = 0, /* strongest first  (find your meter)  */
    WmbusSortRecent, /* most recently heard first           */
    WmbusSortId, /* by device id ascending              */
    WmbusSortPackets, /* most chatty meter first             */
    WmbusSort_Count,
} WmbusSort;

typedef enum {
    WmbusModuleAuto = 0, /* probe external first, fall back   */
    WmbusModuleInternal = 1, /* force on-board CC1101             */
    WmbusModuleExternal = 2, /* force GPIO-attached external      */
    WmbusModule_Count,
} WmbusModuleSetting;

typedef struct {
    WmbusMode mode;
    uint32_t freq_hz; /* derived from mode; kept in sync */
    bool logging;
    bool auto_decrypt;
    WmbusFilter filter; /* meter list filter (signal or pinned) */
    WmbusTypeFilter type; /* meter list filter by meter type */
    WmbusSort sort; /* ordering of the meter list */
    bool show_brand; /* list shows the manufacturer, not the type */
    WmbusModuleSetting module; /* internal vs external CC1101       */
    bool sound; /* beep per telegram, Finder tone */
    bool vibration; /* buzz per telegram and on Clear meters */
    bool scan_led; /* cyan blink while scanning */
    bool history; /* keep a telegram a day of the pinned water meters */
} WmbusSettings;

/* Factory defaults (what a missing or empty settings.txt gives). */
void wmbus_settings_defaults(WmbusSettings* s);

/* Mode implies frequency: T1/C1/CT 868.95 MHz, S1 868.30 MHz. */
uint32_t wmbus_settings_freq_for_mode(WmbusMode m);

/* Write settings.txt text into buf (NUL-terminated). Returns the length,
 * or 0 if buf is too small. */
size_t wmbus_settings_format(const WmbusSettings* s, char* buf, size_t n);

/* Apply settings.txt text on top of *s: only known keys with valid values
 * change it, everything else is ignored. freq_hz is re-derived from mode. */
void wmbus_settings_parse(const char* text, size_t len, WmbusSettings* s);
