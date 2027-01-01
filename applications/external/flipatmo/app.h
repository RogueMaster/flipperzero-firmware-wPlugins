/*
 * Shared by the parts of the app: its state, and the functions that other files use.
 */
#pragma once

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/dialog_ex.h>
#include <gui/modules/number_input.h>
#include <gui/modules/text_input.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/widget.h>
#include <notification/notification.h>
#include <storage/storage.h>
#include <datetime/datetime.h>

#include "netatmo_protocol.h"
#include "netatmo_history.h"

#define TAG "Flipatmo"

#define CO2_CAL_MAX     8
#define CO2_SAMPLES     6 /* one comes every 5 minutes or so */
#define CO2_CAL_DAYS    7 /* CSV files to search for the lowest level */
/* A lowest level above this is no fresh air.  A room that was only partly aired
 * reached 570 ppm: taking that for fresh air would make all values 200 ppm too low. */
#define CO2_CAL_MAX_PPM 500
#define CO2_ENTER_MIN   NETATMO_FRESH_AIR_PPM /* ppm value from the Netatmo app */
#define CO2_ENTER_MAX   5000
#define CO2_STEADY_PPM  100 /* more change within 10 minutes makes a match doubtful */
#define SECONDS_PER_DAY (24 * 60 * 60)
#define CO2_CAL_PATH    APP_DATA_PATH("co2.txt")
#define BLOCK_MAX       32
#define BLOCK_PATH      APP_DATA_PATH("blocked.txt")
#define TARGET_MAX      (1 + 2 * (SENSOR_MAX + 1)) /* all, homes and modules */
#define NAME_MAX_COUNT  32
#define NAME_PATH       APP_DATA_PATH("names.txt")

/* Readings that could not be saved yet, e.g. while the file is copied over USB */
#define CSV_WAITING_MAX   32
#define CSV_RETRY_MS      3000
#define CSV_LATE_MS       2000 /* tell the user from then on */
#define CSV_SETTINGS_SIZE 96
#define SETTLE_MS         3000 /* the user may still be going through the frequencies */

/* CO2 alert levels offered in Config, in ppm */
#define CO2_ALERT_MIN     800
#define CO2_ALERT_MAX     3000
#define CO2_ALERT_STEP    200
#define CO2_ALERT_DEFAULT 1600

#define SENSOR_MAX    24 /* a few stations with their modules */
#define RECENT_MS     (15 * 60 * 1000) /* older values are marked */
#define CO2_RECENT_MS (20 * 60 * 1000) /* the same for CO2 values, which come less often */
#define IN_REACH_MS \
    30000 /* not heard since: out of reach, and stations go to the end of the list */
#define NEARER_DB     6 /* a smaller difference between two devices means little */
#define REFRESH_MS    500
#define BASE_ROW_MS   (10 * 60 * 1000) /* a base station sends every 6 s */
#define BASE_LOST_MS  60000
/* Mark next to the ID after a frame.  It goes at the first refresh after this
 * time, so it shows for 2 s (long frames: 3 s) on average. */
#define HEARD_MS      (2000 - REFRESH_MS / 2)
#define HEARD_LONG_MS (3000 - REFRESH_MS / 2)
#define EVENT_FRAME   1
#define EVENT_WAKE    2 /* a key ends the screensaver */
#define RSSI_HISTORY  6
#define RSSI_FRAMES   3 /* about 20 s, a device sends every 6 s; fewer would be too jumpy */

typedef enum {
    ViewIdMain,
    ViewIdDetail,
    ViewIdConfig,
    ViewIdCalibrateMenu,
    ViewIdCalibrateNumber,
    ViewIdReport,
    ViewIdTrend,
    ViewIdQuestion,
    ViewIdDevice,
    ViewIdName,
    ViewIdAbout,
    ViewIdCount,
} ViewId;

/* The questions of ask_open() */
typedef enum {
    AskClearList,
    AskBlock,
    AskUnblock,
    AskQuit,
} Ask;

typedef enum {
    ConfigItemTemp,
    ConfigItemRegion,
    ConfigItemDevices,
    ConfigItemHideBases,
    ConfigItemBlocked,
    ConfigItemCalibrate,
    ConfigItemAlert,
    ConfigItemBeep,
    ConfigItemSaver,
    ConfigItemReport,
    ConfigItemKeep,
    ConfigItemDeleteAll,
    ConfigItemAbout,
} ConfigItem;

typedef enum {
    ListReadingValue = 0,
    ListReadingCo2,
    ListReadingSignal, /* how well the Flipper receives it, to locate a module */
    ListReadingModule, /* what the module reports about itself: battery and link */
    ListReadingCount,
} ListReading;

typedef struct {
    uint32_t first; /* number in the order of the first frames */
    uint8_t place; /* in the polls of its base, from 1; 0 = not known */
    NetatmoReading data; /* merged from all frame types of this sensor */
    uint16_t co2_ppm; /* 0 = module not calibrated */
    float wind_max_kmh; /* highest value received since the app started */
    int16_t rssi; /* dBm, best of the last RSSI_FRAMES frames */
    int16_t rssi_frames[RSSI_FRAMES];
    uint32_t last_seen; /* any frame */
    uint32_t last_reading; /* full reading; short status frames do not count */
    int32_t clock_offset; /* heating module: seconds ahead of the Flipper, if data.clock is set */
    uint32_t last_co2;
    NetatmoCo2Sample co2_samples[CO2_SAMPLES];
    uint8_t co2_next; /* oldest sample */
    uint32_t last_row; /* base station: last CSV row, 0 = none */
    bool cycle_saved; /* its rows have the cycle */
    NetatmoPollRows poll_rows; /* base: polls with data; heating module: its frames */
    uint8_t status_rows; /* see netatmo_status_row_due() */
    NetatmoPollCounts poll_counts; /* since the last row */
    uint32_t unheard; /* base: how often its modules had not heard it, since the start */
    NetatmoPollRows unheard_rows; /* extra rows when that changes */
    NetatmoCycle cycle;
    NetatmoSystem system; /* of a base */
    NetatmoAnswers answers; /* module: what its base says */
    uint32_t last_answer;
    NetatmoAnswers polls; /* module: whether it heard its base, from its own frames */
    uint32_t frames;
} Sensor;

typedef struct {
    NetatmoReading reading;
    int16_t rssi;
    uint32_t tick; /* when it was received */
    uint8_t channel; /* where, in bands[] */
} RxFrame;

typedef struct {
    uint32_t id;
    DateTime time;
    uint32_t tick;
    char* line;
} CsvRow;

typedef struct {
    Gui* gui;
    ViewDispatcher* dispatcher;
    View* view_main;
    View* view_detail;
    View* view_report;
    View* view_trend;
    VariableItemList* config_list;
    VariableItem* config_module; /* CO2 calibration: which module */
    VariableItem* config_keep;
    View* view_calibrate; /* options for one module */
    NumberInput* calibrate_number;
    DialogEx* question; /* one for all questions, see question_open() */
    DialogExResultCallback question_result; /* of the last one */
    char question_header[24];
    char question_text[128];
    Ask ask;
    char name_header[24];
    View* view_device; /* name, remove or block one device */
    TextInput* name_input;
    char name_text[NETATMO_NAME_SIZE]; /* being typed */
    uint32_t device_id; /* which one; also for unblocking */
    uint8_t device_option;
    VariableItem* config_blocked;
    VariableItem* config_devices;
    uint32_t targets[TARGET_MAX]; /* offered there, see `only` */
    uint8_t target_count;
    Widget* about;
    NotificationApp* notifications;

    FuriMutex* mutex;
    FuriTimer* timer;
    FuriMessageQueue* rx_queue;

    volatile int32_t last_rssi_dbm;
    volatile bool blink_on;
    volatile uint32_t rx_restarts;

    FuriThread* rx_thread;
    volatile bool rx_running;
    bool radio_ok;

    /* Used by the receiver thread only. */
    NetatmoStream stream;
    int16_t rssi_history[RSSI_HISTORY];
    uint8_t rssi_pos;

    Sensor* sensors[SENSOR_MAX]; /* each one allocated when it is received */
    uint8_t sensor_count;
    uint32_t sensors_added; /* since the app started */
    uint8_t selected;
    bool picked; /* by the user, below the top of the list */
    bool list_shown;
    bool detail_shown;
    uint8_t list_reading;
    uint32_t frames_total;
    uint32_t unconfirmed[SENSOR_MAX]; /* IDs received once, not listed yet */
    uint8_t unconfirmed_next; /* entry to overwrite next */
    uint32_t poll_saved; /* base not listed yet of which a poll with data was saved */
    uint32_t poll_saved_data;

    /* Changed by the GUI thread only, one entry at a time, and read by all others
     * without a lock; 0 = unused. */
    volatile uint32_t blocked[BLOCK_MAX];

    /* Show and save only this home or device, see netatmo_is_chosen().  Changed by the app
     * thread only. */
    volatile uint32_t only;

    /* Changed by the app thread only, with the mutex held. */
    NetatmoName names[NAME_MAX_COUNT];

    NetatmoCo2Cal co2_cal[CO2_CAL_MAX];
    uint8_t co2_cal_count;
    uint32_t indoor_ids[SENSOR_MAX + CO2_CAL_MAX]; /* offered for calibration in Config */
    uint8_t indoor_count;
    NetatmoCo2Cal co2_new; /* waits for confirmation; raw 0 = nothing to set */
    bool co2_delete; /* the question is about deleting co2_new.id instead */
    NetatmoCo2Match co2_match; /* for the ppm value being entered */
    uint8_t calibrate_option;
    bool calibrate_from_detail; /* Back goes there, otherwise to Config */
    uint8_t keep_days; /* older data is deleted, 0 = never */
    uint32_t data_checked; /* date when that was done last */
    uint8_t data_days; /* the question is about data older than this, or DATA_ALL */

    volatile uint8_t band; /* chosen by the user, in bands[] */
    volatile uint8_t channel; /* tuned to now: another one than band while searching */
    volatile bool retune; /* tells the receiver thread that the frequency changed */
    volatile uint16_t co2_alert; /* ppm, highlighted from this level on */
    bool co2_beep;
    volatile bool hide_bases; /* no base stations in the list */
    volatile bool fahrenheit; /* on the screen only, the CSV keeps Celsius */

    ViewPort* saver; /* the screensaver */
    uint8_t saver_index; /* in saver_seconds[] */
    bool saver_shown;
    uint32_t saver_id; /* device shown last */
    uint32_t saver_usual_id; /* the same, unless that one stands in for this one */
    FuriPubSub* input_events;
    FuriPubSubSubscription* input_subscription;
    volatile uint32_t last_input; /* any key */

    char csv_settings[CSV_SETTINGS_SIZE]; /* the last row about them */
    uint32_t csv_settings_hour; /* of that row, 0 = none yet */
    uint32_t settings_tick; /* when the user changed one in Config */
    uint32_t csv_rows; /* written since the app started */
    CsvRow csv_waiting[CSV_WAITING_MAX]; /* oldest first */
    uint8_t csv_waiting_count;
    FuriThread* csv_thread; /* saves them */
    volatile bool csv_running;
    FuriMutex* sd_mutex; /* held while a CSV file is open; taken before `mutex` */

    /* A third thread searches them for the lowest CO2 level of a module. */
    FuriThread* scan_thread;
    volatile bool scan_cancel;
    volatile bool scan_busy;
    bool scan_auto; /* for calibrate_auto(), otherwise for the question */
    uint32_t scan_id;
    uint8_t scan_first; /* days ago */
    uint8_t scan_last;
    uint32_t scan_raw; /* result, 0 = none */

    /* A thread reads the CSV files for the report or the trend. */
    FuriThread* history_thread;
    volatile bool history_cancel;
    volatile bool history_busy;
    NetatmoCo2Cal history_cal[CO2_CAL_MAX]; /* copy for the thread */
    uint8_t history_cal_count;

    NetatmoReport* report; /* only while the screen is open */
    uint8_t report_period; /* see report_periods[], kept while the app runs */
    uint32_t report_start; /* older records are left out, 0 = none */
    bool report_ready;
    volatile uint16_t report_files;
    volatile uint16_t report_files_done;
    uint8_t report_module; /* 0 = overview, then the modules */
    uint8_t report_page; /* see ReportPage */
    NetatmoOverview report_overview;

    NetatmoTrend* trend; /* shown, only while the screen is open */
    NetatmoTrend* trend_new; /* being loaded */
    uint8_t trend_hours_index;
    uint8_t trend_page; /* of a base with many modules */
    uint32_t trend_id; /* what was asked for last */
    uint32_t trend_span;
    uint32_t trend_started;
    uint32_t trend_from; /* the part being read: from <= time < to */
    uint32_t trend_to;
    volatile bool trend_dirty; /* a new reading of this module was saved */
} App;

/* The screensaver starts after this time without a key; 0 = never. */
static const uint8_t saver_seconds[] = {0, 30, 60, 120};
#define SAVER_COUNT   (sizeof(saver_seconds) / sizeof(saver_seconds[0]))
#define SAVER_DEFAULT 2

/* --- flipatmo.c --- */

/* What Back does on a view, for view_set_previous_callback() */
uint32_t back_to_main(void* context);
uint32_t back_to_config(void* context);
uint32_t back_to_device(void* context);
uint32_t back_to_calibration(void* context);
/* A question about question_header and question_text.  A button without a label is left out;
 * the right one means yes.  Back does not call the result function. */
void question_set(
    App* app,
    const char* no,
    const char* yes,
    DialogExResultCallback result,
    ViewNavigationCallback back);
void question_open(App* app);
/* Sound and light, for something that was saved */
void show_result(App* app, bool ok);

/* --- app_storage.c --- */

void data_move_old(void);
void config_load(App* app);
bool config_save(const App* app);
uint32_t date_today(void);
void format_date(uint32_t date, char* out, size_t size);
int32_t date_to_days(uint32_t date);
bool is_older(uint32_t date, uint8_t days);
bool co2_cal_save(App* app);
void co2_cal_load(App* app);
bool blocklist_save(const App* app);
void blocklist_load(App* app);
bool names_save(const App* app);
void names_load(App* app);
void csv_path(const DateTime* day, char* out, size_t size);
void csv_feed(
    App* app,
    const char* path,
    uint32_t start_time,
    uint32_t end_time,
    const volatile bool* cancel,
    NetatmoLineCallback callback,
    void* context);
#define DATA_ALL 255 /* instead of a number of days; never a setting */
uint32_t csv_old_files(uint8_t days, bool delete);
void csv_start(App* app);
void csv_stop(App* app);
void csv_append(App* app, RxFrame* frame);
void csv_append_settings(App* app);

/* --- app_radio.c --- */

/* Frequencies to choose from.  A search has no frequency of its own: it goes through those
 * right before it. */
typedef struct {
    uint32_t hz;
    uint8_t search; /* how many; 0 = not a search */
    bool raw_only; /* see NetatmoStream */
    const char* id; /* in the config file */
    const char* name; /* MHz */
    const char* hint; /* while nothing is received; NULL if tested */
} Band;
#define BAND_COUNT 9
extern const Band bands[BAND_COUNT];

void radio_start(App* app);
void radio_stop(App* app);

/* --- app_sensors.c --- */

bool is_recent(uint32_t tick);
bool co2_is_recent(const Sensor* sensor);
uint32_t sensor_age(const Sensor* sensor);
Sensor* sensor_find(App* app, uint32_t id);
typedef bool (*SensorFilter)(const App* app, const Sensor* sensor);
bool in_reach(const App* app, const Sensor* sensor);
const Sensor* nearest_sensor(const App* app, SensorFilter filter, uint32_t preferred);
bool nearest_is_clear(const App* app, const Sensor* nearest);
bool co2_is_high(const App* app, const Sensor* sensor);
bool humidity_is_bad(const NetatmoReading* data);
void update_co2(App* app, Sensor* sensor);
void update_all_co2(App* app);
bool is_linked(const NetatmoReading* base, const NetatmoReading* data, uint8_t link);
const Sensor* linked_sensor(const App* app, const NetatmoReading* base, uint8_t link);
void note_answers(App* app, const NetatmoReading* base);
bool base_hears_known(const Sensor* sensor);
uint8_t missed_percent(const Sensor* sensor);
bool module_missed_polls(const Sensor* sensor);
#define LINK_OFF     254 /* the base does not hear the module at all */
#define LINK_UNKNOWN 255
uint8_t link_state(const Sensor* sensor);
bool apply_frame(App* app, const RxFrame* frame);
void co2_alarm(App* app, uint32_t id);
void correct_kind(App* app, NetatmoReading* reading);
void clear_sensors(App* app);
void remove_device(App* app, uint32_t id);
void arrange_sensors(App* app);
bool base_row_due(App* app, NetatmoReading* base, uint32_t* cycle_ms, NetatmoPollCounts* counts);
bool raw_row_due(App* app, const NetatmoReading* reading);
bool status_row_due(App* app, const NetatmoReading* reading);
bool heating_row_due(App* app, NetatmoReading* reading);
void select_previous(App* app);
void select_next(App* app);
void cycle_list_reading(App* app);
bool previous_list_reading(App* app);

/* --- app_calibration.c --- */

void scan_stop(App* app);
void calibrate_open(App* app, uint32_t id, bool from_detail);
void draw_calibrate(Canvas* canvas, void* context);
bool calibrate_input_callback(InputEvent* event, void* context);
void calibrate_low(App* app, uint32_t id, uint32_t raw);
void calibrate_auto(App* app, uint32_t id);
const NetatmoCo2Cal* calibration_find(const App* app, uint32_t id);
void scan_finish(App* app);

/* --- app_block.c --- */

bool is_blocked(const App* app, uint32_t id);
bool is_shown(const App* app, uint32_t id);
bool only_set(App* app, uint32_t id);
void format_target(const App* app, uint32_t id, char* out, size_t size);
const char* device_name(const App* app, uint32_t id);
void format_device(const App* app, uint32_t id, char* out, size_t size);
void format_device_short(const App* app, uint32_t id, char* out, size_t size);
TextInput* name_input_alloc(void);
void ask_open(App* app, Ask ask);
void device_open(App* app);
void draw_device(Canvas* canvas, void* context);
bool device_input_callback(InputEvent* event, void* context);
void config_blocked_changed(VariableItem* item);
void config_show_blocked(App* app, bool reset);
void config_ask_unblock(App* app);

/* --- app_config.c --- */

void config_modules_reset(App* app, uint32_t id);
void config_open(App* app, uint32_t id);
VariableItemList* config_list_alloc(App* app);

/* --- app_data.c --- */

bool keep_days_valid(uint32_t days);
void data_delete_daily(App* app);
void config_keep_add(App* app, VariableItemList* list);
void config_keep_reset(App* app);
void config_keep_set(App* app);
void config_delete_all(App* app);

/* --- app_draw.c --- */

App* app_from_model(void* context);
void refresh_view(View* view);
void format_age(uint32_t ticks, char* out, size_t size);
void format_temp(char* out, size_t size, float celsius, bool fahrenheit);
const char* wind_dir_cardinal(float deg);
/* Sets its own font, 4x6; N and W look like M. */
void draw_tiny(Canvas* canvas, uint8_t x, uint8_t y, Align align, const char* text);
void draw_fitted(Canvas* canvas, uint8_t x, uint8_t y, uint8_t width, const char* text);
void draw_bar(Canvas* canvas, const char* title, const char* text, bool old);
void draw_options(Canvas* canvas, const char* const* options, uint8_t count, uint8_t selected);
void draw_clock(Canvas* canvas, uint8_t x, uint8_t y);
void draw_battery(Canvas* canvas, uint8_t x, uint8_t y, uint8_t level);
void draw_low_battery(Canvas* canvas, uint8_t x, uint8_t y, bool large);
void draw_link(Canvas* canvas, uint8_t x, uint8_t y, uint8_t state, bool large);
void draw_wireless(Canvas* canvas, uint8_t x, uint8_t y);
void draw_direction(Canvas* canvas, uint8_t x, uint8_t text_y, bool to_base);
void draw_kind(Canvas* canvas, uint8_t x, uint8_t y, NetatmoKind kind, bool large);
void draw_system(Canvas* canvas, uint8_t x, uint8_t y, NetatmoSystem system, bool large);
void draw_flame(Canvas* canvas, uint8_t x, uint8_t y);
void draw_wind_rose(Canvas* canvas, int32_t cx, int32_t cy, int32_t r, int32_t deg);

/* --- app_list.c --- */

void draw_main(Canvas* canvas, void* context);
bool main_input_callback(InputEvent* event, void* context);

/* --- app_detail.c --- */

/* What a base station polls, by the place in its polls */
typedef struct {
    NetatmoKind kinds[NETATMO_LINKS_MAX];
    uint8_t links[NETATMO_LINKS_MAX]; /* see link_state() */
    bool lossy[NETATMO_LINKS_MAX]; /* some frames were missed, in any direction */
    bool low[NETATMO_LINKS_MAX]; /* low battery */
} BaseModules;
void find_modules(const App* app, const NetatmoReading* base, BaseModules* modules);
void draw_modules(
    Canvas* canvas,
    const NetatmoReading* base,
    const BaseModules* modules,
    bool saver);
void draw_detail(Canvas* canvas, void* context);
bool detail_input_callback(InputEvent* event, void* context);

/* --- app_history.c --- */

void history_start(App* app);
void history_stop(App* app);
void history_finish(App* app);

typedef struct {
    const char* title;
    const char* unit;
    bool whole; /* shown without decimals */
    int16_t min_range; /* in tenths, fills the height of a graph: noise should look flat */
} MetricInfo;
extern const MetricInfo metric_infos[NetatmoMetricCount];
const char* metric_unit(NetatmoMetric metric, bool fahrenheit);
void format_metric(
    NetatmoMetric metric,
    int32_t tenths,
    bool fahrenheit,
    bool whole,
    char* out,
    size_t size);
void draw_header(Canvas* canvas, const App* app, uint32_t id, NetatmoKind kind, const char* info);

/* --- app_report.c --- */

/* What the report covers, up to now; 0 hours = a year, the most it can read */
typedef struct {
    const char* name;
    uint8_t hours;
} ReportPeriod;
#define REPORT_PERIODS 5
extern const ReportPeriod report_periods[REPORT_PERIODS];
void report_open(App* app);
void report_close(App* app);
void draw_report(Canvas* canvas, void* context);
bool report_input_callback(InputEvent* event, void* context);

/* --- app_trend.c --- */

void trend_update(App* app);
void trend_open(App* app);
void trend_close(App* app);
void draw_trend(Canvas* canvas, void* context);
bool trend_input_callback(InputEvent* event, void* context);

/* --- app_saver.c --- */

void saver_start(App* app);
void saver_stop(App* app);
void saver_update(App* app);
