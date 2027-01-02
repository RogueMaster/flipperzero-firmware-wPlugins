#include <datetime.h>
#include <stdbool.h>
#include <furi.h>

typedef enum {
    SuicaKeikyu,
    SuicaTokyoMetro,
    SuicaToei,
    SuicaJREast,
    SuicaJRCentral,
    SuicaJRWest,
    SuicaJRKyushu,
    SuicaJRHokkaido,
    SuicaJRShikoku,
    SuicaJRPageOneOnly,
    SuicaAoimoriPageOneOnly,
    SuicaShinanoPageOneOnly,
    SuicaETRPageOneOnly,
    SuicaTokyu,
    SuicaMobile,
    SuicaTWR,
    SuicaYurikamome,
    SuicaTokyoMonorail,
    SuicaOsakaMetro,
    SuicaRailwayTypeMax,
} SuicaRailwayCompany;

typedef enum {
    SuicaBalanceAdd,
    SuicaBalanceSub,
    SuicaBalanceEqual,
} SuicaBalanceChangeSign;

typedef struct {
    uint8_t station_code;
    uint8_t station_number;
    FuriString* name;
    FuriString* jr_header;
} Station;

typedef struct {
    char long_name[24];
    char short_name[4]; // Line code, such as JY
    SuicaRailwayCompany type;
    int8_t logo_offset[2];
    const Icon* logo_icon;
} Railway;

// Pixels of a drawn text: the lowest bit of each byte is its leftmost pixel
#define SUICA_JAPANESE_BYTES_PER_ROW  14
#define SUICA_JAPANESE_LINE_HEIGHT    12
#define SUICA_JAPANESE_STATION_HEIGHT 10

// The Japanese names of one ride, drawn once when the entry is opened. This way only
// the characters in use are read from the font on the SD card.
typedef struct {
    uint8_t line[SUICA_JAPANESE_LINE_HEIGHT * SUICA_JAPANESE_BYTES_PER_ROW];
    uint8_t station[SUICA_JAPANESE_STATION_HEIGHT * SUICA_JAPANESE_BYTES_PER_ROW];
} SuicaJapaneseNames;

#define SUICA_SIGN_BYTES_PER_ROW 24
#define SUICA_BUS_NAME_SIZE      64

// The destination sign and the flag of a bus. The names are drawn once, like the ones above.
typedef struct {
    const Icon* logo; // NULL hangs no flag
    char company_english[32];
    char stop_english[SUICA_BUS_NAME_SIZE]; // Empty shows only the company
    uint8_t company[SUICA_JAPANESE_LINE_HEIGHT * SUICA_SIGN_BYTES_PER_ROW];
    uint8_t stop[SUICA_JAPANESE_STATION_HEIGHT * SUICA_SIGN_BYTES_PER_ROW];
    uint8_t company_width; // In pixels, 0 shows the English name
    uint8_t stop_width;
    uint16_t tick; // Counter for the rolling text
} SuicaBusSign;

typedef struct {
    Railway entry_line;
    Station entry_station;
    Railway exit_line;
    Station exit_station;
    SuicaJapaneseNames* entry_japanese; // NULL shows the English names
    SuicaJapaneseNames* exit_japanese;
    uint8_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint16_t balance;
    uint8_t history_type;
    bool top_up; // Money was added, history_type says where
    uint16_t previous_balance;
    uint16_t balance_change;
    SuicaBalanceChangeSign balance_sign;
    uint8_t terminal_id[3]; // Store and machine, 21 bits
    SuicaBusSign* bus_sign; // NULL unless this is a bus ride
} SuicaHistory;

typedef struct {
    uint8_t entry; // Which entry we are currently viewing
    uint8_t page; // Which vertial page we are on
    uint8_t* travel_history; // Dynamic array for raw 16-byte entries
    size_t size; // Number of entries currently stored
    size_t capacity; // Allocated capacity
    uint8_t animator_tick; // Counter for the animations
    uint8_t timer_tick; // Counts the timer events until the next animator_tick
    SuicaHistory history; // Current history entry
    bool japanese; // The language of the current history entry
} SuicaHistoryViewModel;

typedef struct {
    const uint8_t* travel_history; // Owned by SuicaHistoryViewModel
    uint8_t entry_count;
    uint8_t row; // First visible row
    bool japanese; // The language of this screen and of the next entry to open
    const char* card_type; // NULL when unknown
} SuicaLogViewModel;
