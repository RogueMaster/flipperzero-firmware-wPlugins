/* Shared helpers for the host test suite. */
#pragma once
#include "fake_platform.h"

/* ---- tiny test framework ------------------------------------------------ */

extern int g_checks;
extern int g_fails;
extern const char* g_current_test;

#define T_BEGIN(name) (g_current_test = (name))
#define CHECK(cond)                                                                         \
    do {                                                                                    \
        g_checks++;                                                                         \
        if(!(cond)) {                                                                       \
            g_fails++;                                                                      \
            printf("    FAIL %s:%d [%s]: %s\n", __FILE__, __LINE__, g_current_test, #cond); \
        }                                                                                   \
    } while(0)

#define CHECK_INT(actual, expected)                               \
    do {                                                          \
        long _a = (long)(actual), _e = (long)(expected);          \
        g_checks++;                                               \
        if(_a != _e) {                                            \
            g_fails++;                                            \
            printf(                                               \
                "    FAIL %s:%d [%s]: %s == %ld, expected %ld\n", \
                __FILE__,                                         \
                __LINE__,                                         \
                g_current_test,                                   \
                #actual,                                          \
                _a,                                               \
                _e);                                              \
        }                                                         \
    } while(0)

#define CHECK_STR(actual, expected)                                     \
    do {                                                                \
        const char* _a = (actual);                                      \
        const char* _e = (expected);                                    \
        g_checks++;                                                     \
        if(!_a || !_e || strcmp(_a, _e) != 0) {                         \
            g_fails++;                                                  \
            printf(                                                     \
                "    FAIL %s:%d [%s]: %s == \"%s\", expected \"%s\"\n", \
                __FILE__,                                               \
                __LINE__,                                               \
                g_current_test,                                         \
                #actual,                                                \
                _a ? _a : "(null)",                                     \
                _e ? _e : "(null)");                                    \
        }                                                               \
    } while(0)

/* ---- fixtures ----------------------------------------------------------- */

void t_wipe_all(void); /* empties the fake /ext and /int trees */
bool t_detach_ext(char* off_out, size_t off_size); /* simulate pulling the SD card */
bool t_attach_ext(const char* off); /* put the original card tree back */
FmpApp* t_app_new(void);
void t_app_free(FmpApp* app);

void t_dir(const char* path);
void t_put(const char* path, const char* text);
void t_putn(const char* path, size_t size, unsigned seed); /* deterministic pattern */
bool t_exists(const char* path);
bool t_is_dir(const char* path);
size_t t_read(const char* path, void* out, size_t max);
uint64_t t_size(const char* path);
/* Returns malloc'd contents (NUL terminated) or NULL. */
char* t_read_all(const char* path, size_t* out_len);
int t_count_entries(const char* dir);
bool t_has_leftovers(const char* dir, const char* marker); /* name contains marker */
int t_count_marker(const char* dir, const char* marker);

/* ---- UI driving --------------------------------------------------------- */

void t_down(FmpApp* app);
void t_up(FmpApp* app);
void t_left(FmpApp* app);
void t_right(FmpApp* app);

void t_menu(FmpApp* app, int idx); /* from main menu: move to idx and press OK */
void t_open_dir(FmpApp* app, const char* path); /* opens browser at path (origin: menu) */
void t_browse_to_root(
    FmpApp* app); /* fmp_browse_leave equivalent: screen = menu while keeping browse state */

/* Moves the browse cursor (starting at 0) to the named entry using Down presses. */
bool t_select_name(FmpApp* app, const char* name);
/* Opens the item menu (Hold OK) on the browse cursor and picks action `id`. */
bool t_item_action(FmpApp* app, uint16_t id);
/* In the current action menu, moves to the entry with `id` and presses OK. */
bool t_pick(FmpApp* app, uint16_t id);
/* Presses OK on whatever the current action menu entry is after `idx` Downs. */
void t_pick_offset(FmpApp* app, int idx);
/* Returns the action id at index `idx` of the open action menu, or 0. */
uint16_t t_action_at(FmpApp* app, int idx);
int t_action_count(FmpApp* app);

/* Runs UI ticks until nothing needs ticking (or a conflict screen is shown). */
int t_ticks(FmpApp* app);
/* Like t_ticks, but answers any conflict prompt with `choice`
 * (1 keep both, 2 skip, 3 replace, 4 cancel) and apply_all. */
int t_ticks_resolve(FmpApp* app, int choice, bool apply_all, int max_conflicts);

/* ---- test groups -------------------------------------------------------- */

void run_tests_util(void);
void run_tests_persistence(void);
void run_tests_scan(void);
void run_tests_ops(void);
void run_tests_ui(void);
void run_tests_robustness(void);
void run_tests_share(void);
void run_tests_audit(void);
/* Phone-screen screenshots (implemented in test_share.c, driven from test_ui.c). */
void shots_capture_send(void);
/* Renders the current screen and optionally saves it as the named screenshot. */
int fmp_test_shot(FmpApp* app, const char* name);

#define EXPECT_SCREEN(app, scr) CHECK_INT((app)->screen, (scr))
#define RENDER_OK(app)          fmp_test_shot((app), NULL)

/* Screenshot mode: renders the pages into `out_dir` as PBM files. */
void screenshots_capture(const char* out_dir);
