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
    SuicaTokyu,
    SuicaMobile,
    SuicaTWR,
    SuicaYurikamome,
    SuicaTokyoMonorail,
    SuicaOsakaMetro,
    SuicaJRGeneric, // JR lines only known from the station files
    SuicaGenericRail, // Other lines only known from the station files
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
    uint8_t line_code;
    int logo_offset[2];
    const char* long_name;
    uint8_t station_num;
    SuicaRailwayCompany type;
    const char* short_name;
    const Icon* logo_icon;
} Railway;

#define SUICA_LINE_NAME_LEN 24
#define SUICA_BADGE_LEN     4

typedef struct {
    Railway entry_line;
    Station entry_station;
    // Backing storage for generic lines (Railway.long_name/short_name point here)
    char entry_line_name[SUICA_LINE_NAME_LEN];
    char entry_badge[SUICA_BADGE_LEN];
    char exit_line_name[SUICA_LINE_NAME_LEN];
    char exit_badge[SUICA_BADGE_LEN];
    Railway exit_line;
    Station exit_station;
    uint8_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint16_t balance;
    uint8_t history_type;
    uint8_t area_code;
    uint16_t previous_balance;
    uint16_t balance_change;
    SuicaBalanceChangeSign balance_sign;
    uint8_t shop_code[2];
    uint8_t bus_line_code[2];
    // Eki Log: gate times from the taps log (minutes after midnight, -1 = unknown)
    int16_t in_time;
    int16_t out_time;
} SuicaHistory;

#define SUICA_STATS_TOP_NUM  3
#define SUICA_JA_WIDTH       104
#define SUICA_JA_BYTES       ((SUICA_JA_WIDTH + 7) / 8)
#define SUICA_JA_FONT_PATH   APP_ASSETS_PATH("jp12.bin")
#define SUICA_CHART_DAYS     30
#define SUICA_MONTHS         12
#define SUICA_STATS_NAME_LEN 24

typedef struct {
    bool valid;
    uint8_t first_year, first_month, first_day;
    uint8_t last_year, last_month, last_day;
    uint16_t days; // distinct days with any activity
    uint16_t trips; // train rides
    uint32_t spent_train;
    uint16_t fare_max;
    uint16_t other_count; // shops, vending machines, buses
    uint32_t spent_other;
    uint16_t topup_count;
    uint32_t topped_up;
    uint16_t balance; // current balance (newest entry)
    char top_station[SUICA_STATS_TOP_NUM][SUICA_STATS_NAME_LEN];
    uint8_t top_count[SUICA_STATS_TOP_NUM];
    // Eki Log: spend per day for the chart (most recent days, oldest first)
    uint16_t chart_key[SUICA_CHART_DAYS]; // date as on the card: yy<<9 | m<<5 | d
    uint32_t chart_spent[SUICA_CHART_DAYS];
    uint8_t chart_n;
    // Eki Log: most ridden routes (both directions together), averages
    char route_a[SUICA_STATS_TOP_NUM][SUICA_STATS_NAME_LEN];
    char route_b[SUICA_STATS_TOP_NUM][SUICA_STATS_NAME_LEN];
    uint8_t route_count[SUICA_STATS_TOP_NUM];
    uint16_t route_fare[SUICA_STATS_TOP_NUM]; // average, 0 = unknown
    int16_t route_dur[SUICA_STATS_TOP_NUM]; // average minutes, -1 = unknown
    // Eki Log: ride times from the gate taps
    uint16_t timed_n;
    uint16_t dur_avg, dur_max, dur_min;
    int16_t gate_first, gate_last; // earliest / latest entry gate, minutes
    // Eki Log: collection
    uint16_t stations_seen;
    uint8_t lines_seen;
    uint32_t achievements; // bit i = SuicaAchievements[i] unlocked
    // Eki Log: spend per month, oldest first (month index = year * 12 + month - 1)
    uint16_t month_key[SUICA_MONTHS];
    uint32_t month_spent[SUICA_MONTHS];
    uint8_t month_n;
} SuicaStats;

#define SUICA_TOTAL_STATIONS 6436 // distinct station names in files/suica
#define SUICA_ACH_NUM        12

typedef struct {
    uint16_t entry; // Which entry we are currently viewing (accumulated history can exceed 255)
    uint8_t page; // Which vertial page we are on
    uint8_t* travel_history; // Dynamic array for raw 16-byte entries
    size_t size; // Number of entries currently stored
    size_t capacity; // Allocated capacity
    uint8_t animator_tick; // Counter for the animations
    SuicaHistory history; // Current history entry
    bool stats_mode; // Showing the stats screen instead of the history
    uint8_t stats_page;
    SuicaStats stats;
    uint8_t toast_ticks; // >0: show toast for this many animation ticks
    char toast[32];
    // Eki Log: accumulated gate taps (service 0x108F), 16 bytes each
    uint8_t* taps;
    uint16_t taps_n;
    // Eki Log: station numbers and Japanese names (12 px bitmaps, XBM rows)
    // slots: 0 entry line, 1 entry station, 2 exit line, 3 exit station
    char ja_code[2][8];
    uint8_t ja_bmp[4][SUICA_JA_BYTES * 12];
    uint8_t ja_w[4];
    uint16_t* ja_index; // glyph code points, sorted
    uint16_t ja_count;
    // Eki Log: calendar and collection screens
    bool calendar_mode;
    bool cal_return; // history opened from a calendar day: Back goes back to it
    uint8_t cal_y, cal_m, cal_d; // selected day (year since 2000)
    bool collection_mode;
    uint8_t coll_page;
    uint8_t filter; // history filter: 0 all, 1 trains, 2 shops/bus, 3 top-ups
} SuicaHistoryViewModel;
