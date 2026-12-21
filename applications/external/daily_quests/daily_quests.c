#include <furi.h>
#include <furi_hal_rtc.h>
#include <datetime/datetime.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/dialog_ex.h>
#include <storage/storage.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TAG "DailyQuests"

#define DATA_ROOT   EXT_PATH("apps_data")
#define DATA_DIR    EXT_PATH("apps_data/daily_quests")
#define QUESTS_PATH EXT_PATH("apps_data/daily_quests/quests.txt")
#define STATE_PATH  EXT_PATH("apps_data/daily_quests/state.txt")

#define DAILY_COUNT         3U
#define DEFAULT_QUEST_XP    25U
#define XP_PER_LEVEL        100U
#define DEFAULT_SEED        1337U
#define MAX_QUEST_POOL      256U
#define QUEST_TITLE_MAX     64U
#define MAX_FILE_SIZE       16384U
#define RTC_VALID_TIMESTAMP 1000000000U
#define SECONDS_PER_DAY     86400U
#define WRAP_WIDTH          21U
#define STATE_BUF_SIZE      1024U
#define DEFAULT_FILE_BUF    1024U

typedef enum {
    DailyQuestsViewMenu = 0,
    DailyQuestsViewQuest,
    DailyQuestsViewInfo,
    DailyQuestsViewConfirm,
} DailyQuestsViewId;

typedef enum {
    DailyQuestsMenuStats = DAILY_COUNT,
    DailyQuestsMenuNewDay,
    DailyQuestsMenuExit,
} DailyQuestsMenuIndex;

typedef struct {
    uint32_t xp;
    const char* title;
} DefaultQuest;

static const DefaultQuest DEFAULT_QUESTS[] = {
    // === PRODUCTIVITY ===
    {45U, "Complete a 45-minute deep work session"},
    {35U, "Plan tomorrow's top 3 priorities"},
    {40U, "Finish a task you've been procrastinating"},
    {30U, "Inbox and notifications cleanup"},
    {35U, "Work without checking your phone for 1 hour"},
    {45U, "Complete one Pomodoro cycle (50/10)"},
    {30U, "Break a big task into smaller steps"},
    {40U, "Review and organize current projects"},
    {35U, "Spend 20 minutes on a personal project"},
    {50U, "Complete your most important task first"},

    // === INTELLECTUAL GROWTH ===
    {35U, "Read 20 pages of a non-fiction book"},
    {40U, "Study a new topic for 30 minutes"},
    {35U, "Learn 10 new words in a foreign language"},
    {45U, "Complete one lesson of an online course"},
    {30U, "Write a summary of something you learned"},
    {40U, "Solve a challenging problem or puzzle"},
    {35U, "Watch an educational video and take notes"},
    {50U, "Practice a skill for 45 minutes"},
    {30U, "Review previously learned material"},
    {45U, "Explore a topic outside your comfort zone"},

    // === PHYSICAL HEALTH ===
    {40U, "Walk 5000 steps"},
    {45U, "Complete a 30-minute workout"},
    {35U, "Do 15 minutes of mobility exercises"},
    {30U, "Take the stairs instead of the elevator"},
    {40U, "Spend 30 minutes outdoors"},
    {35U, "Prepare a meal with vegetables and protein"},
    {30U, "Avoid screens during one meal"},
    {45U, "Complete a full morning routine"},
    {35U, "Take a proper break every hour"},
    {50U, "Complete a challenging physical activity"},

    // === DISCIPLINE & MENTAL WELLNESS ===
    {45U, "Avoid social media for the first hour of the day"},
    {40U, "Keep your phone away during focused work"},
    {35U, "Journal about your thoughts for 15 minutes"},
    {30U, "Write down 3 things you're grateful for"},
    {45U, "Complete a task despite having no motivation"},
    {35U, "Spend 20 minutes without digital distractions"},
    {40U, "Practice mindful breathing for 10 minutes"},
    {30U, "Identify one bad habit and resist it"},
    {50U, "Stick to your planned schedule for the day"},
    {35U, "Reflect on your progress and mistakes"},

    // === LIFE MANAGEMENT & SOCIAL ===
    {30U, "Organize one messy area of your home"},
    {35U, "Do laundry and put everything away"},
    {40U, "Prepare tomorrow's clothes and essentials"},
    {30U, "Review today's spending"},
    {35U, "Complete an annoying household chore"},
    {40U, "Contact a friend or family member"},
    {30U, "Do something helpful for another person"},
    {45U, "Spend 30 minutes on a creative hobby"},
    {35U, "Prepare your environment for productive work"},
    {50U, "Complete a personal milestone or mini-goal"},
};

#define DEFAULT_QUEST_COUNT (sizeof(DEFAULT_QUESTS) / sizeof(DEFAULT_QUESTS[0]))

typedef struct {
    uint32_t xp;
    char title[QUEST_TITLE_MAX];
} QuestDef;

typedef struct {
    uint32_t xp;
    bool done;
    char title[QUEST_TITLE_MAX];
} ActiveQuest;

typedef struct {
    bool has_rtc;
    uint32_t day;
    uint32_t ts;
} ClockInfo;

typedef struct {
    uint32_t day;
    uint32_t xp;
    uint32_t total_done;
    uint32_t seed;
    size_t quest_count;
    ActiveQuest quests[DAILY_COUNT];
} QuestState;

typedef struct {
    Gui* gui;
    Storage* storage;
    NotificationApp* notifications;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    DialogEx* quest_dialog;
    DialogEx* info_dialog;
    DialogEx* confirm_dialog;

    ClockInfo clock;
    QuestDef* pool;
    size_t pool_count;
    size_t pool_cap;
    QuestState state;
    size_t selected_quest;
    uint32_t last_menu_index;

    /* Persistent buffers for Submenu and DialogEx (they keep raw pointers) */
    char menu_header[64];
    char menu_items[DAILY_COUNT][QUEST_TITLE_MAX + 24];
    char quest_header[48];
    char quest_text[QUEST_TITLE_MAX * 2];
    char info_header[64];
    char info_text[256];
} DailyQuestsApp;

/* --- String & Parsing Helpers --- */

static bool is_ws(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static void copy_str(char* dst, size_t dst_size, const char* src) {
    if(dst_size == 0U) {
        return;
    }
    if(src == NULL) {
        dst[0] = '\0';
        return;
    }
    size_t len = strlen(src);
    if(len >= dst_size) {
        len = dst_size - 1U;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static void trim_in_place(char* s) {
    if(s == NULL) {
        return;
    }
    size_t len = strlen(s);
    size_t start = 0U;
    while(start < len && is_ws(s[start])) {
        start++;
    }
    size_t end = len;
    while(end > start && is_ws(s[end - 1U])) {
        end--;
    }
    size_t out_len = end - start;
    if(start > 0U && out_len > 0U) {
        memmove(s, s + start, out_len);
    }
    s[out_len] = '\0';
}

static void sanitize_field_in_place(char* s) {
    if(s == NULL) {
        return;
    }
    for(char* p = s; *p != '\0'; p++) {
        if(*p == '|' || *p == '\r' || *p == '\n') {
            *p = ' ';
        }
    }
    trim_in_place(s);
}

static uint32_t parse_positive_int(const char* s, uint32_t fallback) {
    if(s == NULL) {
        return fallback;
    }
    while(*s != '\0' && is_ws(*s)) {
        s++;
    }
    const char* end = s + strlen(s);
    while(end > s && is_ws(end[-1])) {
        end--;
    }
    if(s == end) {
        return fallback;
    }
    uint32_t val = 0U;
    for(const char* p = s; p < end; p++) {
        if(*p < '0' || *p > '9') {
            return fallback;
        }
        uint32_t digit = (uint32_t)(*p - '0');
        if(val > (UINT32_MAX - digit) / 10U) {
            return fallback;
        }
        val = val * 10U + digit;
    }
    return val;
}

static void wrap_text(const char* src, size_t max_len, char* dst, size_t dst_size) {
    if(dst_size == 0U) {
        return;
    }
    dst[0] = '\0';
    if(src == NULL || max_len == 0U) {
        return;
    }

    size_t out = 0U;
    size_t line_len = 0U;
    const char* p = src;

    while(*p != '\0' && out + 1U < dst_size) {
        while(*p == ' ') {
            p++;
        }
        if(*p == '\0') {
            break;
        }

        const char* word_start = p;
        while(*p != '\0' && *p != ' ') {
            p++;
        }
        size_t word_len = (size_t)(p - word_start);

        size_t offset = 0U;
        while(offset < word_len && out + 1U < dst_size) {
            size_t rem = word_len - offset;
            size_t chunk = (rem > max_len) ? max_len : rem;

            if(line_len > 0U) {
                if(line_len + 1U + chunk <= max_len && offset == 0U) {
                    dst[out++] = ' ';
                    line_len++;
                } else {
                    dst[out++] = '\n';
                    line_len = 0U;
                }
            }

            size_t avail = dst_size - 1U - out;
            if(chunk > avail) {
                chunk = avail;
            }
            if(chunk == 0U) {
                break;
            }

            memcpy(dst + out, word_start + offset, chunk);
            out += chunk;
            line_len += chunk;
            offset += chunk;
        }
    }

    dst[out] = '\0';
}

/* --- Storage & RTC Helpers --- */

static void ensure_data_dir(Storage* storage) {
    storage_simply_mkdir(storage, DATA_ROOT);
    storage_simply_mkdir(storage, DATA_DIR);
}

static char* read_text_file(Storage* storage, const char* path) {
    File* file = storage_file_alloc(storage);
    if(!storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_free(file);
        return NULL;
    }

    uint64_t raw_size = storage_file_size(file);
    if(raw_size == 0U) {
        storage_file_close(file);
        storage_file_free(file);
        return NULL;
    }

    size_t to_read = (raw_size > MAX_FILE_SIZE) ? MAX_FILE_SIZE : (size_t)raw_size;
    char* buf = malloc(to_read + 1U);
    if(buf == NULL) {
        storage_file_close(file);
        storage_file_free(file);
        return NULL;
    }

    size_t total = 0U;
    while(total < to_read) {
        size_t read_now = storage_file_read(file, buf + total, to_read - total);
        if(read_now == 0U) {
            break;
        }
        total += read_now;
    }
    buf[total] = '\0';

    storage_file_close(file);
    storage_file_free(file);

    if(total == 0U) {
        free(buf);
        return NULL;
    }
    return buf;
}

static bool write_text_file(Storage* storage, const char* path, const char* text) {
    if(text == NULL) {
        return false;
    }
    File* file = storage_file_alloc(storage);
    if(!storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_free(file);
        return false;
    }

    size_t len = strlen(text);
    size_t written = 0U;
    while(written < len) {
        size_t chunk = storage_file_write(file, text + written, len - written);
        if(chunk == 0U) {
            break;
        }
        written += chunk;
    }

    storage_file_close(file);
    storage_file_free(file);
    return written == len;
}

static ClockInfo probe_current_day(void) {
    ClockInfo info = {.has_rtc = false, .day = 0U, .ts = 0U};
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    uint32_t ts = datetime_datetime_to_timestamp(&dt);
    if(ts > RTC_VALID_TIMESTAMP) {
        info.has_rtc = true;
        info.day = ts / SECONDS_PER_DAY;
        info.ts = ts;
    }
    return info;
}

static uint32_t get_level(uint32_t xp) {
    return 1U + (xp / XP_PER_LEVEL);
}

static uint32_t count_done_today(const QuestState* st) {
    uint32_t done = 0U;
    for(size_t i = 0U; i < st->quest_count; i++) {
        if(st->quests[i].done) {
            done++;
        }
    }
    return done;
}

static void format_day_label(const DailyQuestsApp* app, char* dst, size_t dst_size) {
    if(app->clock.has_rtc && app->state.day > 10000U &&
       app->state.day <= (UINT32_MAX / SECONDS_PER_DAY)) {
        DateTime dt;
        datetime_timestamp_to_datetime(app->state.day * SECONDS_PER_DAY, &dt);
        snprintf(
            dst,
            dst_size,
            "%04u-%02u-%02u",
            (unsigned int)dt.year,
            (unsigned int)dt.month,
            (unsigned int)dt.day);
    } else {
        snprintf(dst, dst_size, "Day #%" PRIu32, app->state.day);
    }
}

/* --- Quest Pool --- */

static bool pool_push(DailyQuestsApp* app, uint32_t xp, const char* title) {
    if(app->pool_count >= MAX_QUEST_POOL || title == NULL || title[0] == '\0') {
        return false;
    }
    if(app->pool_count == app->pool_cap) {
        size_t new_cap = (app->pool_cap == 0U) ? 16U : (app->pool_cap * 2U);
        if(new_cap > MAX_QUEST_POOL) {
            new_cap = MAX_QUEST_POOL;
        }
        QuestDef* grown = realloc(app->pool, new_cap * sizeof(QuestDef));
        if(grown == NULL) {
            return false;
        }
        app->pool = grown;
        app->pool_cap = new_cap;
    }

    QuestDef* slot = &app->pool[app->pool_count++];
    slot->xp = (xp > 0U) ? xp : DEFAULT_QUEST_XP;
    copy_str(slot->title, sizeof(slot->title), title);
    sanitize_field_in_place(slot->title);
    if(slot->title[0] == '\0') {
        app->pool_count--;
        return false;
    }
    return true;
}

static void load_default_pool(DailyQuestsApp* app) {
    for(size_t i = 0U; i < DEFAULT_QUEST_COUNT; i++) {
        pool_push(app, DEFAULT_QUESTS[i].xp, DEFAULT_QUESTS[i].title);
    }
}

static void write_default_quests_file(Storage* storage) {
    char* buf = malloc(DEFAULT_FILE_BUF);
    if(buf == NULL) {
        return;
    }
    size_t pos = 0U;
    int n =
        snprintf(buf + pos, DEFAULT_FILE_BUF - pos, "# Daily Quests (format: XP|Quest Title)\n");
    if(n > 0 && (size_t)n < DEFAULT_FILE_BUF - pos) {
        pos += (size_t)n;
    }
    for(size_t i = 0U; i < DEFAULT_QUEST_COUNT && pos + 1U < DEFAULT_FILE_BUF; i++) {
        n = snprintf(
            buf + pos,
            DEFAULT_FILE_BUF - pos,
            "%" PRIu32 "|%s\n",
            DEFAULT_QUESTS[i].xp,
            DEFAULT_QUESTS[i].title);
        if(n <= 0 || (size_t)n >= DEFAULT_FILE_BUF - pos) {
            break;
        }
        pos += (size_t)n;
    }
    write_text_file(storage, QUESTS_PATH, buf);
    free(buf);
}

static void parse_quest_pool_text(DailyQuestsApp* app, char* text) {
    char* line = text;
    while(line != NULL && *line != '\0') {
        char* next = strchr(line, '\n');
        if(next != NULL) {
            *next = '\0';
            next++;
        }

        trim_in_place(line);
        if(line[0] != '\0' && line[0] != '#') {
            uint32_t xp = DEFAULT_QUEST_XP;
            char* title = line;
            char* sep = strchr(line, '|');
            if(sep != NULL) {
                *sep = '\0';
                uint32_t parsed_xp = parse_positive_int(line, DEFAULT_QUEST_XP);
                if(parsed_xp > 0U) {
                    xp = parsed_xp;
                }
                title = sep + 1;
            }
            sanitize_field_in_place(title);
            if(title[0] != '\0') {
                pool_push(app, xp, title);
            }
        }
        line = next;
    }
}

static void load_quest_pool(DailyQuestsApp* app) {
    char* raw = read_text_file(app->storage, QUESTS_PATH);
    if(raw == NULL) {
        write_default_quests_file(app->storage);
        load_default_pool(app);
        return;
    }
    parse_quest_pool_text(app, raw);
    free(raw);
    if(app->pool_count == 0U) {
        load_default_pool(app);
    }
}

/* --- State Persistence --- */

static void init_empty_state(QuestState* st) {
    memset(st, 0, sizeof(*st));
    st->seed = DEFAULT_SEED;
}

static void load_state(DailyQuestsApp* app) {
    QuestState* st = &app->state;
    init_empty_state(st);

    char* raw = read_text_file(app->storage, STATE_PATH);
    if(raw == NULL) {
        return;
    }

    char q_titles[DAILY_COUNT][QUEST_TITLE_MAX];
    uint32_t q_xps[DAILY_COUNT];
    bool q_done[DAILY_COUNT];
    for(size_t i = 0U; i < DAILY_COUNT; i++) {
        q_titles[i][0] = '\0';
        q_xps[i] = DEFAULT_QUEST_XP;
        q_done[i] = false;
    }

    char* line = raw;
    while(line != NULL && *line != '\0') {
        char* next = strchr(line, '\n');
        if(next != NULL) {
            *next = '\0';
            next++;
        }

        trim_in_place(line);
        char* eq = strchr(line, '=');
        if(eq != NULL && eq > line) {
            *eq = '\0';
            char* key = line;
            char* val = eq + 1;
            trim_in_place(key);
            trim_in_place(val);

            if(strcmp(key, "day") == 0) {
                st->day = parse_positive_int(val, 0U);
            } else if(strcmp(key, "xp") == 0) {
                st->xp = parse_positive_int(val, 0U);
            } else if(strcmp(key, "total_done") == 0) {
                st->total_done = parse_positive_int(val, 0U);
            } else if(strcmp(key, "seed") == 0) {
                st->seed = parse_positive_int(val, DEFAULT_SEED);
            } else if(
                key[0] == 'q' && key[1] >= '0' && key[1] < (char)('0' + DAILY_COUNT) &&
                key[2] == '_') {
                size_t idx = (size_t)(key[1] - '0');
                const char* field = key + 3;
                if(strcmp(field, "title") == 0) {
                    copy_str(q_titles[idx], sizeof(q_titles[idx]), val);
                    sanitize_field_in_place(q_titles[idx]);
                } else if(strcmp(field, "xp") == 0) {
                    q_xps[idx] = parse_positive_int(val, DEFAULT_QUEST_XP);
                } else if(strcmp(field, "done") == 0) {
                    q_done[idx] = (strcmp(val, "1") == 0);
                }
            }
        }
        line = next;
    }

    free(raw);

    for(size_t i = 0U; i < DAILY_COUNT; i++) {
        if(q_titles[i][0] != '\0') {
            ActiveQuest* q = &st->quests[st->quest_count++];
            copy_str(q->title, sizeof(q->title), q_titles[i]);
            q->xp = (q_xps[i] > 0U) ? q_xps[i] : DEFAULT_QUEST_XP;
            q->done = q_done[i];
        }
    }
}

static void save_state(DailyQuestsApp* app) {
    const QuestState* st = &app->state;
    char* buf = malloc(STATE_BUF_SIZE);
    if(buf == NULL) {
        return;
    }

    size_t pos = 0U;
    int n = snprintf(
        buf + pos,
        STATE_BUF_SIZE - pos,
        "day=%" PRIu32 "\nxp=%" PRIu32 "\ntotal_done=%" PRIu32 "\nseed=%" PRIu32 "\n",
        st->day,
        st->xp,
        st->total_done,
        st->seed);
    if(n > 0 && (size_t)n < STATE_BUF_SIZE - pos) {
        pos += (size_t)n;
    }

    char clean_title[QUEST_TITLE_MAX];
    for(size_t i = 0U; i < st->quest_count && i < DAILY_COUNT && pos + 1U < STATE_BUF_SIZE; i++) {
        const ActiveQuest* q = &st->quests[i];
        copy_str(clean_title, sizeof(clean_title), q->title);
        sanitize_field_in_place(clean_title);

        n = snprintf(
            buf + pos,
            STATE_BUF_SIZE - pos,
            "q%u_title=%s\nq%u_xp=%" PRIu32 "\nq%u_done=%u\n",
            (unsigned int)i,
            clean_title,
            (unsigned int)i,
            q->xp,
            (unsigned int)i,
            q->done ? 1U : 0U);
        if(n <= 0 || (size_t)n >= STATE_BUF_SIZE - pos) {
            break;
        }
        pos += (size_t)n;
    }

    write_text_file(app->storage, STATE_PATH, buf);
    free(buf);
}

/* --- RNG & Daily Roll --- */

static size_t next_rand(QuestState* st, size_t max) {
    if(max <= 1U) {
        return 0U;
    }
    uint32_t s = st->seed % 65537U;
    st->seed = (s * 75U + 74U) % 65537U;
    return (size_t)(st->seed % (uint32_t)max);
}

static bool title_in_prev_quests(const char* title, const ActiveQuest* prev, size_t prev_count) {
    for(size_t i = 0U; i < prev_count; i++) {
        if(strcmp(prev[i].title, title) == 0) {
            return true;
        }
    }
    return false;
}

static void roll_daily_quests(DailyQuestsApp* app, uint32_t new_day) {
    if(app->pool_count == 0U) {
        return;
    }

    QuestState* st = &app->state;
    ActiveQuest prev[DAILY_COUNT];
    size_t prev_count = st->quest_count;
    memcpy(prev, st->quests, sizeof(prev));

    /* Keep operands reduced modulo 65537 to avoid 32-bit overflow */
    uint32_t seed = st->seed % 65537U;
    seed = (seed + (new_day % 65537U) * 31U) % 65537U;
    seed = (seed + (st->xp % 65537U) * 7U) % 65537U;
    seed = (seed + (st->total_done % 65537U) * 13U + 17U) % 65537U;
    if(app->clock.ts > 0U) {
        seed = (seed + (app->clock.ts % 65537U)) % 65537U;
    }
    st->seed = seed;
    st->day = new_day;

    size_t* candidates = malloc(app->pool_count * sizeof(size_t));
    if(candidates == NULL) {
        return;
    }

    /* Avoid repeating yesterday's quests when pool has at least 6 entries */
    size_t cand_count = 0U;
    if(app->pool_count >= DAILY_COUNT * 2U) {
        for(size_t i = 0U; i < app->pool_count; i++) {
            if(!title_in_prev_quests(app->pool[i].title, prev, prev_count)) {
                candidates[cand_count++] = i;
            }
        }
    }
    if(cand_count < DAILY_COUNT) {
        cand_count = 0U;
        for(size_t i = 0U; i < app->pool_count; i++) {
            candidates[cand_count++] = i;
        }
    }

    /* Fisher-Yates shuffle */
    for(size_t k = cand_count - 1U; k > 0U; k--) {
        size_t r = next_rand(st, k + 1U);
        size_t tmp = candidates[k];
        candidates[k] = candidates[r];
        candidates[r] = tmp;
    }

    st->quest_count = DAILY_COUNT;
    for(size_t slot = 0U; slot < DAILY_COUNT; slot++) {
        const QuestDef* src = &app->pool[candidates[slot % cand_count]];
        ActiveQuest* dst = &st->quests[slot];
        copy_str(dst->title, sizeof(dst->title), src->title);
        dst->xp = src->xp;
        dst->done = false;
    }

    free(candidates);
    save_state(app);
}

/* --- UI Helpers & Callbacks --- */

static void menu_item_callback(void* context, uint32_t index);

static void refresh_menu(DailyQuestsApp* app) {
    const QuestState* st = &app->state;
    uint32_t lv = get_level(st->xp);
    uint32_t done_count = count_done_today(st);

    submenu_reset(app->submenu);

    snprintf(
        app->menu_header,
        sizeof(app->menu_header),
        "Lv.%" PRIu32 " | %" PRIu32 "XP | %" PRIu32 "/%u",
        lv,
        st->xp,
        done_count,
        (unsigned int)DAILY_COUNT);
    submenu_set_header(app->submenu, app->menu_header);

    for(size_t i = 0U; i < st->quest_count && i < DAILY_COUNT; i++) {
        const ActiveQuest* q = &st->quests[i];
        if(q->done) {
            snprintf(app->menu_items[i], sizeof(app->menu_items[i]), "[X] %s", q->title);
        } else {
            snprintf(
                app->menu_items[i],
                sizeof(app->menu_items[i]),
                "[ ] %s (%" PRIu32 ")",
                q->title,
                q->xp);
        }
        submenu_add_item(app->submenu, app->menu_items[i], (uint32_t)i, menu_item_callback, app);
    }

    submenu_add_item(
        app->submenu, "Stats & Progress", DailyQuestsMenuStats, menu_item_callback, app);
    submenu_add_item(
        app->submenu, "New Day (Roll 3)", DailyQuestsMenuNewDay, menu_item_callback, app);
    submenu_add_item(app->submenu, "Exit", DailyQuestsMenuExit, menu_item_callback, app);

    submenu_set_selected_item(app->submenu, app->last_menu_index);
}

static void show_menu(DailyQuestsApp* app) {
    refresh_menu(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, DailyQuestsViewMenu);
}

static void show_info(DailyQuestsApp* app, const char* header, const char* text) {
    copy_str(app->info_header, sizeof(app->info_header), header);
    copy_str(app->info_text, sizeof(app->info_text), text);
    dialog_ex_set_header(app->info_dialog, app->info_header, 64, 3, AlignCenter, AlignTop);
    dialog_ex_set_text(app->info_dialog, app->info_text, 64, 32, AlignCenter, AlignCenter);
    view_dispatcher_switch_to_view(app->view_dispatcher, DailyQuestsViewInfo);
}

static void show_quest(DailyQuestsApp* app, size_t index) {
    if(index >= app->state.quest_count) {
        return;
    }
    const ActiveQuest* q = &app->state.quests[index];
    app->selected_quest = index;

    wrap_text(q->title, WRAP_WIDTH, app->quest_text, sizeof(app->quest_text));

    if(q->done) {
        char header[64];
        char text[256];
        snprintf(header, sizeof(header), "Done! (+%" PRIu32 " XP)", q->xp);
        snprintf(text, sizeof(text), "%s\nCompleted today.", app->quest_text);
        show_info(app, header, text);
        return;
    }

    snprintf(
        app->quest_header,
        sizeof(app->quest_header),
        "Quest %u (+%" PRIu32 " XP)",
        (unsigned int)(index + 1U),
        q->xp);
    dialog_ex_set_header(app->quest_dialog, app->quest_header, 64, 3, AlignCenter, AlignTop);
    dialog_ex_set_text(app->quest_dialog, app->quest_text, 64, 32, AlignCenter, AlignCenter);
    view_dispatcher_switch_to_view(app->view_dispatcher, DailyQuestsViewQuest);
}

static void show_stats(DailyQuestsApp* app) {
    const QuestState* st = &app->state;
    uint32_t lv = get_level(st->xp);
    uint32_t xp_in_lv = st->xp % XP_PER_LEVEL;
    uint32_t done_today = count_done_today(st);

    char day_label[32];
    format_day_label(app, day_label, sizeof(day_label));

    char header[64];
    char text[256];
    snprintf(header, sizeof(header), "Stats (%" PRIu32 " XP)", st->xp);
    snprintf(
        text,
        sizeof(text),
        "Day: %s\nLv.%" PRIu32 " (%" PRIu32 "/%u XP)\nToday: %" PRIu32 "/%u  All: %" PRIu32,
        day_label,
        lv,
        xp_in_lv,
        (unsigned int)XP_PER_LEVEL,
        done_today,
        (unsigned int)DAILY_COUNT,
        st->total_done);
    show_info(app, header, text);
}

static void show_confirm_new_day(DailyQuestsApp* app) {
    view_dispatcher_switch_to_view(app->view_dispatcher, DailyQuestsViewConfirm);
}

static void complete_selected_quest(DailyQuestsApp* app) {
    size_t idx = app->selected_quest;
    if(idx >= app->state.quest_count) {
        show_menu(app);
        return;
    }
    ActiveQuest* q = &app->state.quests[idx];
    if(q->done) {
        show_menu(app);
        return;
    }

    q->done = true;
    app->state.xp += q->xp;
    app->state.total_done++;
    save_state(app);
    notification_message(app->notifications, &sequence_success);

    if(count_done_today(&app->state) == DAILY_COUNT) {
        uint32_t lv = get_level(app->state.xp);
        char text[256];
        snprintf(
            text,
            sizeof(text),
            "Earned +%" PRIu32 " XP!\nTotal: %" PRIu32 " XP (Lv.%" PRIu32 ")",
            q->xp,
            app->state.xp,
            lv);
        refresh_menu(app);
        show_info(app, "All 3 Quests Done!", text);
    } else {
        show_menu(app);
    }
}

static void menu_item_callback(void* context, uint32_t index) {
    DailyQuestsApp* app = context;
    app->last_menu_index = index;
    if(index < DAILY_COUNT) {
        show_quest(app, (size_t)index);
    } else if(index == DailyQuestsMenuStats) {
        show_stats(app);
    } else if(index == DailyQuestsMenuNewDay) {
        show_confirm_new_day(app);
    } else if(index == DailyQuestsMenuExit) {
        view_dispatcher_stop(app->view_dispatcher);
    }
}

static void quest_dialog_callback(DialogExResult result, void* context) {
    DailyQuestsApp* app = context;
    if(result == DialogExResultRight) {
        complete_selected_quest(app);
    } else if(result == DialogExResultLeft) {
        show_menu(app);
    }
}

static void info_dialog_callback(DialogExResult result, void* context) {
    DailyQuestsApp* app = context;
    if(result == DialogExResultCenter) {
        show_menu(app);
    }
}

static void confirm_dialog_callback(DialogExResult result, void* context) {
    DailyQuestsApp* app = context;
    if(result == DialogExResultRight) {
        app->clock = probe_current_day();
        uint32_t next_day = app->clock.has_rtc ? app->clock.day : (app->state.day + 1U);
        roll_daily_quests(app, next_day);
        notification_message(app->notifications, &sequence_blink_cyan_100);
        show_menu(app);
    } else if(result == DialogExResultLeft) {
        show_menu(app);
    }
}

static uint32_t navigation_exit_callback(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static uint32_t navigation_to_menu_callback(void* context) {
    UNUSED(context);
    return DailyQuestsViewMenu;
}

/* --- App Lifecycle --- */

static DailyQuestsApp* daily_quests_app_alloc(void) {
    DailyQuestsApp* app = calloc(1, sizeof(DailyQuestsApp));
    if(app == NULL) {
        return NULL;
    }

    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    ensure_data_dir(app->storage);
    app->clock = probe_current_day();
    load_quest_pool(app);
    load_state(app);

    if(app->clock.has_rtc) {
        if(app->state.day != app->clock.day || app->state.quest_count < DAILY_COUNT) {
            roll_daily_quests(app, app->clock.day);
        }
    } else {
        if(app->state.day == 0U || app->state.quest_count < DAILY_COUNT) {
            uint32_t initial_day = (app->state.day == 0U) ? 1U : app->state.day;
            roll_daily_quests(app, initial_day);
        }
    }

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->submenu = submenu_alloc();
    view_set_previous_callback(submenu_get_view(app->submenu), navigation_exit_callback);
    view_dispatcher_add_view(
        app->view_dispatcher, DailyQuestsViewMenu, submenu_get_view(app->submenu));

    app->quest_dialog = dialog_ex_alloc();
    dialog_ex_set_left_button_text(app->quest_dialog, "Back");
    dialog_ex_set_right_button_text(app->quest_dialog, "Complete");
    dialog_ex_set_context(app->quest_dialog, app);
    dialog_ex_set_result_callback(app->quest_dialog, quest_dialog_callback);
    view_set_previous_callback(dialog_ex_get_view(app->quest_dialog), navigation_to_menu_callback);
    view_dispatcher_add_view(
        app->view_dispatcher, DailyQuestsViewQuest, dialog_ex_get_view(app->quest_dialog));

    app->info_dialog = dialog_ex_alloc();
    dialog_ex_set_center_button_text(app->info_dialog, "OK");
    dialog_ex_set_context(app->info_dialog, app);
    dialog_ex_set_result_callback(app->info_dialog, info_dialog_callback);
    view_set_previous_callback(dialog_ex_get_view(app->info_dialog), navigation_to_menu_callback);
    view_dispatcher_add_view(
        app->view_dispatcher, DailyQuestsViewInfo, dialog_ex_get_view(app->info_dialog));

    app->confirm_dialog = dialog_ex_alloc();
    dialog_ex_set_header(app->confirm_dialog, "New Day?", 64, 3, AlignCenter, AlignTop);
    dialog_ex_set_text(
        app->confirm_dialog,
        "Generate 3 new\ndaily quests?\nUnfinished XP lost.",
        64,
        32,
        AlignCenter,
        AlignCenter);
    dialog_ex_set_left_button_text(app->confirm_dialog, "Cancel");
    dialog_ex_set_right_button_text(app->confirm_dialog, "Roll 3");
    dialog_ex_set_context(app->confirm_dialog, app);
    dialog_ex_set_result_callback(app->confirm_dialog, confirm_dialog_callback);
    view_set_previous_callback(
        dialog_ex_get_view(app->confirm_dialog), navigation_to_menu_callback);
    view_dispatcher_add_view(
        app->view_dispatcher, DailyQuestsViewConfirm, dialog_ex_get_view(app->confirm_dialog));

    show_menu(app);
    return app;
}

static void daily_quests_app_free(DailyQuestsApp* app) {
    if(app == NULL) {
        return;
    }

    view_dispatcher_remove_view(app->view_dispatcher, DailyQuestsViewMenu);
    view_dispatcher_remove_view(app->view_dispatcher, DailyQuestsViewQuest);
    view_dispatcher_remove_view(app->view_dispatcher, DailyQuestsViewInfo);
    view_dispatcher_remove_view(app->view_dispatcher, DailyQuestsViewConfirm);

    submenu_free(app->submenu);
    dialog_ex_free(app->quest_dialog);
    dialog_ex_free(app->info_dialog);
    dialog_ex_free(app->confirm_dialog);
    view_dispatcher_free(app->view_dispatcher);

    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_NOTIFICATION);

    free(app->pool);
    free(app);
}

int32_t daily_quests_app(void* p) {
    UNUSED(p);

    DailyQuestsApp* app = daily_quests_app_alloc();
    if(app == NULL) {
        FURI_LOG_E(TAG, "Failed to allocate app");
        return -1;
    }

    view_dispatcher_run(app->view_dispatcher);
    daily_quests_app_free(app);
    return 0;
}
