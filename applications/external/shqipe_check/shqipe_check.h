/*
 * SHQIPE Device Check: a guided self-test, one step per screen.
 *
 * shqipe_check.c  entry point, input and the step logic
 * check_draw.c    everything drawn on the screen
 * check_card.c    the SD card test (worker thread)
 * check_report.c  report.txt: written after a check, read back at start
 */
#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>
#include <notification/notification.h>
#include <power/power_service/power.h>

#define CHECK_DIR   EXT_PATH("apps_data/shqipe_check")
#define REPORT_FILE CHECK_DIR "/report.txt"

#define TICK_MS          100
#define TICKS_PER_SECOND (1000 / TICK_MS)
#define SUMMARY_ROWS     4

// A button that gives no sign for this long is reported as a problem, so a
// device with a dead button can still finish the check.
#define BUTTONS_TIMEOUT_TICKS (15 * TICKS_PER_SECOND)

// The battery passes at this health or better, inside this temperature range (0.1 C)
#define BATTERY_MIN_HEALTH      80
#define BATTERY_MIN_TEMP_TENTHS 0
#define BATTERY_MAX_TEMP_TENTHS 450

typedef enum {
    StepButtons,
    StepScreen,
    StepVibro,
    StepLight,
    StepSound,
    StepBattery,
    StepCard,
    StepCount,
} Step;

typedef enum {
    ResultNone,
    ResultOk,
    ResultProblem,
    ResultSkipped,
} StepResult;

typedef enum {
    ScreenIntro,
    ScreenStep,
    ScreenSummary,
} Screen;

// Phases of the two steps that have more than one screen
typedef enum {
    ButtonsCollecting,
    ButtonsAllSeen,
} ButtonsPhase;

typedef enum {
    ScreenPhaseInfo,
    ScreenPhaseBlack,
    ScreenPhaseWhite,
    ScreenPhaseChecker,
    ScreenPhaseAsk,
} ScreenPhase;

#define KEYS_ALL ((1u << InputKeyMAX) - 1)

typedef struct {
    bool gauge_ok;
    uint8_t charge; // %
    uint8_t health; // %
    uint16_t millivolts;
    int16_t temp_tenths; // 0.1 C
} BatteryReading;

typedef enum {
    CardIdle,
    CardRunning,
    CardDone,
} CardState;

typedef enum {
    CardErrorNone,
    CardErrorNoCard,
    CardErrorFull,
    CardErrorWrite,
    CardErrorRead,
    CardErrorMismatch,
    CardErrorCancelled,
} CardError;

typedef struct {
    CardState state;
    CardError error;
    uint8_t progress; // 0..100
    uint32_t total_mib;
    uint32_t free_mib;
    uint32_t write_kib_s;
    uint32_t read_kib_s;
} CardReading;

#define DATE_LEN 24 // "2026-12-14 09:41", with room for any RTC value

typedef struct {
    bool valid;
    char date[DATE_LEN];
    uint8_t ok;
    uint8_t problems;
} LastCheck;

// Everything the draw callback reads. Written only with the mutex held.
typedef struct {
    Screen screen;
    Step step;
    uint8_t phase;
    uint32_t phase_ticks;
    StepResult results[StepCount];
    uint8_t keys_seen; // bit per InputKey
    uint8_t light_colour; // 0 red, 1 green, 2 blue
    BatteryReading battery;
    CardReading card;
    LastCheck last;
    bool report_saved;
    uint8_t summary_top;
} CheckState;

typedef struct {
    CheckState s;
    FuriMutex* mutex;
    FuriMessageQueue* input_queue;
    ViewPort* view_port;
    Gui* gui;
    Storage* storage;
    NotificationApp* notification;
    Power* power;
    FuriThread* card_thread;
    volatile bool card_cancel;
    bool running;
} CheckApp;

extern const char* const check_step_names[StepCount];
extern const char* const check_key_names[InputKeyMAX];

const char* check_result_name(StepResult result);
const char* check_card_error_text(CardError error);
StepResult check_battery_verdict(const BatteryReading* battery);
uint8_t check_count_results(const StepResult* results, StepResult wanted);

/* check_draw.c */
void check_draw_callback(Canvas* canvas, void* context);

/* check_card.c */
void check_card_start(CheckApp* app);
// Stops a running test and frees the thread. Blocks for one 4 KiB block at most.
void check_card_stop(CheckApp* app);

/* check_report.c */
bool check_report_save(CheckApp* app, LastCheck* saved);
void check_report_load_last(Storage* storage, LastCheck* last);
