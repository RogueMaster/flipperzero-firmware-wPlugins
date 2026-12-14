#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_random.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <nfc/nfc.h>
#include <nfc/nfc_poller.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller.h>
#include <string.h>

#define SAVE_DIR         "/ext/apps_data/nfc_rpg"
#define SAVE_PATH        SAVE_DIR "/save.bin"
#define UID_LOG_PATH     SAVE_DIR "/uids.txt"
#define MAX_HISTORY_VIEW 32

typedef enum {
    AppStateMainMenu,
    AppStateHeroStats,
    AppStateScanning,
    AppStateResult,
    AppStateBossBattle,
    AppStateTagHistory,
    AppStateResetConfirm,
} AppState;

typedef enum {
    TagRarityCommon = 0,
    TagRarityRare = 1,
    TagRarityLegendary = 2,
} TagRarity;

typedef struct {
    uint32_t level;
    uint32_t hp;
    uint32_t max_hp;
    uint32_t atk;
    uint32_t def;
    uint32_t lck;
    uint32_t total_scans;
    uint32_t bosses_defeated;
    uint32_t potions;
} PlayerStats;

typedef struct {
    char name[24];
    int32_t hp;
    int32_t max_hp;
    uint32_t atk;
    uint32_t def;
    uint8_t sprite_id;
    char log_msg[48];
    bool battle_over;
    bool player_won;
} BossState;

typedef struct {
    AppState state;
    uint8_t menu_index;
    uint8_t anim_frame;
    PlayerStats stats;
    BossState boss;

    char status_msg[64];
    char rarity_msg[32];
    char stat_gain_msg[64];
    char last_uid_str[32];
    uint8_t scan_uid[ISO14443_3A_MAX_UID_SIZE];
    size_t scan_uid_len;

    // Tag History Viewer
    char history_uids[MAX_HISTORY_VIEW][32];
    uint32_t history_count;
    uint32_t history_total;
    uint8_t history_scroll;

    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* event_queue;
    NotificationApp* notifications;
    Nfc* nfc;
    NfcPoller* poller;
    FuriMutex* mutex;
} NfcRpgApp;

static const char* menu_items[] = {
    "Scan NFC Tag",
    "Hero & Gear",
    "Scanned Tags",
    "Reset Save",
};
#define MENU_ITEM_COUNT 4

static const char* boss_names[] = {
    "RFID Dragon",
    "Crypto Lich",
    "Sector Golem",
    "Hex Phantom",
    "MIFARE Titan",
};
#define BOSS_NAME_COUNT 5

// --- Custom Sound Effects (Piezo Buzzer) ---

static const NotificationSequence sequence_level_up = {
    &message_vibro_on,
    &message_note_c5,
    &message_delay_100,
    &message_note_e5,
    &message_delay_100,
    &message_note_g5,
    &message_delay_100,
    &message_vibro_off,
    &message_note_c6,
    &message_delay_250,
    &message_sound_off,
    NULL,
};

static const NotificationSequence sequence_boss_roar = {
    &message_vibro_on,
    &message_note_g3,
    &message_delay_100,
    &message_note_f3,
    &message_delay_100,
    &message_vibro_off,
    &message_delay_50,
    &message_vibro_on,
    &message_note_e3,
    &message_delay_250,
    &message_vibro_off,
    &message_sound_off,
    NULL,
};

static const NotificationSequence sequence_hit_sfx = {
    &message_note_c4,
    &message_delay_50,
    &message_note_g3,
    &message_delay_50,
    &message_sound_off,
    NULL,
};

// --- 1-Bit Pixel Art Sprites (XBM format: LSB first) ---

static const uint8_t sprite_hero_t1[] = {
    0x00, 0x7e, 0x00, 0x00, 0xff, 0x00, 0x80, 0x81, 0x01, 0x80, 0xbd, 0x01, 0x80, 0xa5, 0x01,
    0x80, 0x81, 0x01, 0x00, 0xff, 0x00, 0x00, 0x3c, 0x00, 0xc0, 0xff, 0x03, 0xe0, 0xff, 0x07,
    0x60, 0xdb, 0x06, 0x60, 0xdb, 0x06, 0x60, 0xff, 0x06, 0x20, 0xff, 0x04, 0x00, 0x7e, 0x00,
    0x00, 0x66, 0x00, 0x00, 0x66, 0x00, 0x00, 0x66, 0x00, 0x00, 0x66, 0x00, 0x00, 0xe7, 0x00,
    0x00, 0xe7, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t sprite_hero_t2[] = {
    0x00, 0x7e, 0x04, 0x00, 0xff, 0x04, 0x80, 0x99, 0x04, 0x80, 0xff, 0x04, 0x80, 0xa5, 0x04,
    0x80, 0x81, 0x04, 0x00, 0xff, 0x04, 0x00, 0x3c, 0x1f, 0xf8, 0xff, 0x04, 0xfc, 0xff, 0x04,
    0xdc, 0xdb, 0x00, 0xdc, 0xdb, 0x00, 0xdc, 0xff, 0x00, 0xf8, 0xff, 0x00, 0x70, 0x7e, 0x00,
    0x20, 0x66, 0x00, 0x00, 0x66, 0x00, 0x00, 0x66, 0x00, 0x00, 0x66, 0x00, 0x00, 0xe7, 0x00,
    0x00, 0xe7, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t sprite_hero_t3[] = {
    0x80, 0xa5, 0x0c, 0x80, 0xff, 0x0c, 0x00, 0xff, 0x0c, 0x80, 0xbd, 0x0c, 0x80, 0xa5, 0x0c,
    0x80, 0x81, 0x0c, 0x00, 0xff, 0x0c, 0x00, 0x7e, 0x3f, 0xfc, 0xff, 0x0c, 0xfe, 0xff, 0x0c,
    0xde, 0xdb, 0x00, 0xde, 0xdb, 0x00, 0xde, 0xff, 0x00, 0xfc, 0xff, 0x00, 0x78, 0x7e, 0x00,
    0x30, 0x66, 0x00, 0x00, 0x66, 0x00, 0x00, 0x66, 0x00, 0x00, 0x66, 0x00, 0x00, 0xe7, 0x00,
    0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t sprite_boss_dragon[] = {
    0x0c, 0x00, 0x30, 0x1e, 0x00, 0x78, 0x3e, 0x7e, 0x7c, 0x7c, 0xff, 0x3e, 0xf8, 0xdb, 0x1f,
    0xf0, 0xff, 0x0f, 0xe0, 0xa5, 0x07, 0xc0, 0xff, 0x03, 0x80, 0x7e, 0x01, 0xe0, 0xff, 0x07,
    0xf8, 0xdb, 0x1f, 0xfc, 0xff, 0x3f, 0xde, 0xff, 0x7b, 0xce, 0x7e, 0x73, 0x06, 0x7e, 0x60,
    0x00, 0x66, 0x00, 0x00, 0x66, 0x00, 0x00, 0xe7, 0x00, 0x00, 0xe7, 0x00, 0x80, 0xc3, 0x01,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t sprite_boss_lich[] = {
    0x00, 0x7e, 0x00, 0x80, 0xff, 0x01, 0xc0, 0xff, 0x03, 0xe0, 0xff, 0x07, 0xe0, 0x99, 0x07,
    0xe0, 0x99, 0x07, 0xe0, 0xff, 0x07, 0xc0, 0xe7, 0x03, 0x80, 0xff, 0x01, 0x80, 0xa5, 0x01,
    0x80, 0xa5, 0x01, 0x00, 0x7e, 0x00, 0xf0, 0x3c, 0x0f, 0x18, 0xff, 0x18, 0x0c, 0xdb, 0x30,
    0x06, 0xff, 0x60, 0x00, 0x7e, 0x00, 0x00, 0x5a, 0x00, 0x00, 0x5a, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// --- Storage Helpers ---

static void init_default_stats(PlayerStats* stats) {
    stats->level = 1;
    stats->max_hp = 25;
    stats->hp = 25;
    stats->atk = 6;
    stats->def = 4;
    stats->lck = 3;
    stats->total_scans = 0;
    stats->bosses_defeated = 0;
    stats->potions = 1;
}

static void save_game(NfcRpgApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, SAVE_DIR);

    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(file, &app->stats, sizeof(PlayerStats));
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void load_game(NfcRpgApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);

    bool loaded = false;
    if(storage_file_open(file, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        if(storage_file_read(file, &app->stats, sizeof(PlayerStats)) == sizeof(PlayerStats)) {
            loaded = true;
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);

    if(!loaded) {
        init_default_stats(&app->stats);
        save_game(app);
    }
}

static void reset_all_save_data(NfcRpgApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_remove(storage, SAVE_PATH);
    storage_simply_remove(storage, UID_LOG_PATH);
    furi_record_close(RECORD_STORAGE);

    init_default_stats(&app->stats);
    save_game(app);
}

static bool is_uid_already_scanned(const char* uid_hex) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool found = false;

    if(storage_file_open(file, UID_LOG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buffer[128];
        size_t bytes_read = 0;
        while((bytes_read = storage_file_read(file, buffer, sizeof(buffer) - 1)) > 0) {
            buffer[bytes_read] = '\0';
            if(strstr(buffer, uid_hex) != NULL) {
                found = true;
                break;
            }
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return found;
}

static void log_scanned_uid(const char* uid_hex, TagRarity rarity) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, SAVE_DIR);
    File* file = storage_file_alloc(storage);

    const char* tag_label = "[C]";
    if(rarity == TagRarityRare) tag_label = "[R]";
    if(rarity == TagRarityLegendary) tag_label = "[L]";

    if(storage_file_open(file, UID_LOG_PATH, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        char entry[48];
        int len = snprintf(entry, sizeof(entry), "%s %s\n", tag_label, uid_hex);
        if(len > 0) {
            storage_file_write(file, entry, strlen(entry));
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void load_tag_history(NfcRpgApp* app) {
    app->history_count = 0;
    app->history_total = 0;
    app->history_scroll = 0;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);

    if(storage_file_open(file, UID_LOG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char line[32];
        size_t idx = 0;
        char ch;
        while(storage_file_read(file, &ch, 1) == 1) {
            if(ch == '\n' || ch == '\r') {
                if(idx > 0) {
                    line[idx] = '\0';
                    app->history_total++;
                    if(app->history_count < MAX_HISTORY_VIEW) {
                        strncpy(
                            app->history_uids[app->history_count],
                            line,
                            sizeof(app->history_uids[0]) - 1);
                        app->history_uids[app->history_count][sizeof(app->history_uids[0]) - 1] =
                            '\0';
                        app->history_count++;
                    }
                    idx = 0;
                }
            } else if(idx < sizeof(line) - 1) {
                line[idx++] = ch;
            }
        }
        if(idx > 0) {
            line[idx] = '\0';
            app->history_total++;
            if(app->history_count < MAX_HISTORY_VIEW) {
                strncpy(
                    app->history_uids[app->history_count], line, sizeof(app->history_uids[0]) - 1);
                app->history_uids[app->history_count][sizeof(app->history_uids[0]) - 1] = '\0';
                app->history_count++;
            }
        }
    }

    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

// --- Tag Rarity & RPG Progression ---

static TagRarity evaluate_tag_rarity(const uint8_t* uid, size_t uid_len) {
    uint32_t hash = 0;
    for(size_t i = 0; i < uid_len; i++) {
        hash = (hash * 31) + uid[i];
    }
    uint32_t mod = hash % 100;
    if(mod < 15) return TagRarityLegendary;
    if(mod < 45) return TagRarityRare;
    return TagRarityCommon;
}

static void apply_stat_boost(NfcRpgApp* app, uint32_t multiplier, const char* prefix) {
    app->stats.level += multiplier;

    uint32_t roll = furi_hal_random_get() % 4;
    uint32_t bonus = ((furi_hal_random_get() % 2) + 1) * multiplier;

    switch(roll) {
    case 0:
        app->stats.max_hp += (bonus * 5);
        snprintf(
            app->stat_gain_msg, sizeof(app->stat_gain_msg), "%sMaxHP +%lu!", prefix, bonus * 5);
        break;
    case 1:
        app->stats.atk += bonus;
        snprintf(app->stat_gain_msg, sizeof(app->stat_gain_msg), "%sATK +%lu!", prefix, bonus);
        break;
    case 2:
        app->stats.def += bonus;
        snprintf(app->stat_gain_msg, sizeof(app->stat_gain_msg), "%sDEF +%lu!", prefix, bonus);
        break;
    case 3:
        app->stats.lck += bonus;
        snprintf(app->stat_gain_msg, sizeof(app->stat_gain_msg), "%sLCK +%lu!", prefix, bonus);
        break;
    }

    app->stats.hp = app->stats.max_hp;
    save_game(app);
}

static void start_boss_encounter(NfcRpgApp* app) {
    uint32_t name_idx = furi_hal_random_get() % BOSS_NAME_COUNT;
    strncpy(app->boss.name, boss_names[name_idx], sizeof(app->boss.name) - 1);
    app->boss.name[sizeof(app->boss.name) - 1] = '\0';
    app->boss.sprite_id = (uint8_t)(name_idx % 2);

    app->boss.max_hp = (int32_t)(app->stats.max_hp + (app->stats.level * 4));
    app->boss.hp = app->boss.max_hp;
    app->boss.atk = app->stats.atk + (app->stats.level / 2) + 1;
    app->boss.def = (app->stats.def > 1) ? (app->stats.def - 1) : 1;
    app->boss.battle_over = false;
    app->boss.player_won = false;
    app->stats.hp = app->stats.max_hp;

    snprintf(app->boss.log_msg, sizeof(app->boss.log_msg), "%s ambushes you!", app->boss.name);
    app->state = AppStateBossBattle;
    notification_message(app->notifications, &sequence_boss_roar);
}

static void execute_boss_turn(NfcRpgApp* app, uint8_t action) {
    if(app->boss.battle_over) return;

    if(action == 2) {
        if(app->stats.potions == 0) {
            snprintf(app->boss.log_msg, sizeof(app->boss.log_msg), "No potions left!");
            return;
        }
        app->stats.potions--;
        uint32_t heal = app->stats.max_hp / 2;
        if(heal < 10) heal = 10;
        app->stats.hp += heal;
        if(app->stats.hp > app->stats.max_hp) app->stats.hp = app->stats.max_hp;
        snprintf(app->boss.log_msg, sizeof(app->boss.log_msg), "Drank Potion! +%lu HP", heal);
        notification_message(app->notifications, &sequence_blink_green_100);
        save_game(app);
        return;
    }

    notification_message(app->notifications, &sequence_hit_sfx);

    uint32_t crit_roll = furi_hal_random_get() % 100;
    bool is_crit = crit_roll < (app->stats.lck * 4);

    int32_t raw_dmg = (int32_t)app->stats.atk - (int32_t)(app->boss.def / 2);
    if(raw_dmg < 2) raw_dmg = 2;

    if(action == 1) {
        if((furi_hal_random_get() % 100) < 70) {
            raw_dmg = (raw_dmg * 17) / 10;
        } else {
            raw_dmg = 0;
        }
    }

    if(is_crit && raw_dmg > 0) {
        raw_dmg *= 2;
    }

    app->boss.hp -= raw_dmg;
    if(app->boss.hp <= 0) {
        app->boss.hp = 0;
        app->boss.battle_over = true;
        app->boss.player_won = true;
        app->stats.bosses_defeated++;
        app->stats.potions++;

        apply_stat_boost(app, 3, "+3 LVL & ");
        snprintf(app->boss.log_msg, sizeof(app->boss.log_msg), "VICTORY! +1 Potion!");
        notification_message(app->notifications, &sequence_level_up);
        return;
    }

    uint32_t dodge_roll = furi_hal_random_get() % 100;
    if(dodge_roll < (app->stats.lck * 3)) {
        snprintf(
            app->boss.log_msg,
            sizeof(app->boss.log_msg),
            "Hit %ld! Dodged counter!",
            (long)raw_dmg);
        return;
    }

    int32_t boss_dmg = (int32_t)app->boss.atk - (int32_t)(app->stats.def / 2);
    if(boss_dmg < 1) boss_dmg = 1;

    if((int32_t)app->stats.hp <= boss_dmg) {
        app->stats.hp = 0;
        app->boss.battle_over = true;
        app->boss.player_won = false;
        snprintf(app->boss.log_msg, sizeof(app->boss.log_msg), "DEFEATED! Boss fled.");
        notification_message(app->notifications, &sequence_error);
        app->stats.hp = app->stats.max_hp;
        save_game(app);
    } else {
        app->stats.hp -= (uint32_t)boss_dmg;
        if(raw_dmg == 0) {
            snprintf(
                app->boss.log_msg,
                sizeof(app->boss.log_msg),
                "Missed! Took %ld dmg.",
                (long)boss_dmg);
        } else {
            snprintf(
                app->boss.log_msg,
                sizeof(app->boss.log_msg),
                "%s%ld dmg! Took %ld.",
                is_crit ? "CRIT " : "Hit ",
                (long)raw_dmg,
                (long)boss_dmg);
        }
    }
}

static NfcCommand nfc_rpg_poller_callback(NfcGenericEvent event, void* context) {
    if(event.protocol != NfcProtocolIso14443_3a) return NfcCommandContinue;

    const Iso14443_3aPollerEvent* iso_event = event.event_data;
    if(iso_event->type != Iso14443_3aPollerEventTypeReady) return NfcCommandContinue;

    NfcRpgApp* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->state == AppStateScanning) {
        const Iso14443_3aData* data = nfc_poller_get_data(app->poller);
        if(data->uid_len && data->uid_len <= sizeof(app->scan_uid)) {
            memcpy(app->scan_uid, data->uid, data->uid_len);
            app->scan_uid_len = data->uid_len;
            furi_mutex_release(app->mutex);
            return NfcCommandStop;
        }
    }

    furi_mutex_release(app->mutex);
    return NfcCommandContinue;
}

static void nfc_rpg_handle_tag(NfcRpgApp* app) {
    for(size_t i = 0; i < app->scan_uid_len; i++) {
        snprintf(app->last_uid_str + i * 2, 3, "%02X", app->scan_uid[i]);
    }

    if(is_uid_already_scanned(app->last_uid_str)) {
        snprintf(app->status_msg, sizeof(app->status_msg), "Tag Already Drained!");
        snprintf(app->rarity_msg, sizeof(app->rarity_msg), "Status: Empty");
        snprintf(app->stat_gain_msg, sizeof(app->stat_gain_msg), "Scan a fresh NFC tag.");
        app->state = AppStateResult;
        notification_message(app->notifications, &sequence_error);
    } else {
        TagRarity rarity = evaluate_tag_rarity(app->scan_uid, app->scan_uid_len);
        log_scanned_uid(app->last_uid_str, rarity);
        app->stats.total_scans++;

        bool trigger_boss = (app->stats.total_scans >= 3) && ((furi_hal_random_get() % 100) < 35);

        if(trigger_boss) {
            save_game(app);
            start_boss_encounter(app);
        } else {
            uint32_t mult = 1;
            if(rarity == TagRarityLegendary) {
                mult = 2;
                app->stats.potions++;
                snprintf(app->rarity_msg, sizeof(app->rarity_msg), "* LEGENDARY TAG! *");
            } else if(rarity == TagRarityRare) {
                mult = 2;
                snprintf(app->rarity_msg, sizeof(app->rarity_msg), "+ RARE TAG +");
            } else {
                snprintf(app->rarity_msg, sizeof(app->rarity_msg), "Common Tag");
            }

            apply_stat_boost(app, mult, "");
            snprintf(
                app->status_msg, sizeof(app->status_msg), "LEVEL UP! (Lv.%lu)", app->stats.level);
            app->state = AppStateResult;
            notification_message(app->notifications, &sequence_level_up);
        }
    }
}

// --- GUI Drawing & Input ---

static const uint8_t* get_hero_sprite(uint32_t level) {
    if(level >= 10) return sprite_hero_t3;
    if(level >= 5) return sprite_hero_t2;
    return sprite_hero_t1;
}

static void draw_main_menu(Canvas* canvas, NfcRpgApp* app) {
    char buf[48];

    canvas_draw_box(canvas, 0, 0, 128, 13);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    snprintf(buf, sizeof(buf), "NFC RPG  |  LV.%lu", app->stats.level);
    canvas_draw_str_aligned(canvas, 64, 10, AlignCenter, AlignBottom, buf);
    canvas_set_color(canvas, ColorBlack);

    uint8_t bob = (app->anim_frame % 2);
    canvas_draw_rframe(canvas, 4, 17, 32, 34, 3);
    canvas_draw_xbm(canvas, 8, 21 + bob, 24, 24, get_hero_sprite(app->stats.level));

    canvas_set_font(canvas, FontSecondary);
    const char* rank = "Novice";
    if(app->stats.level >= 10)
        rank = "Paladin";
    else if(app->stats.level >= 5)
        rank = "Knight";
    canvas_draw_str_aligned(canvas, 20, 61, AlignCenter, AlignBottom, rank);

    for(uint8_t i = 0; i < MENU_ITEM_COUNT; i++) {
        uint8_t y = 16 + (i * 12);
        if(i == app->menu_index) {
            canvas_draw_rbox(canvas, 40, y, 84, 11, 2);
            canvas_set_color(canvas, ColorWhite);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 44, y + 9, ">");
            canvas_draw_str(canvas, 51, y + 9, menu_items[i]);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 51, y + 9, menu_items[i]);
        }
    }
}

static void draw_hero_stats(Canvas* canvas, NfcRpgApp* app) {
    char buf[64];

    canvas_set_font(canvas, FontPrimary);
    snprintf(buf, sizeof(buf), "HERO  -  LVL %lu", app->stats.level);
    canvas_draw_str(canvas, 4, 10, buf);
    canvas_draw_line(canvas, 0, 13, 128, 13);

    canvas_draw_xbm(canvas, 4, 18, 24, 24, get_hero_sprite(app->stats.level));

    canvas_set_font(canvas, FontSecondary);
    snprintf(buf, sizeof(buf), "HP:%lu/%lu", app->stats.hp, app->stats.max_hp);
    canvas_draw_str(canvas, 32, 24, buf);

    snprintf(buf, sizeof(buf), "ATK: %lu", app->stats.atk);
    canvas_draw_str(canvas, 32, 35, buf);

    snprintf(buf, sizeof(buf), "DEF: %lu", app->stats.def);
    canvas_draw_str(canvas, 82, 24, buf);

    snprintf(buf, sizeof(buf), "LCK: %lu", app->stats.lck);
    canvas_draw_str(canvas, 82, 35, buf);

    canvas_draw_line(canvas, 0, 44, 128, 44);
    snprintf(
        buf,
        sizeof(buf),
        "Tags:%lu  Boss:%lu  Pot:%lu",
        app->stats.total_scans,
        app->stats.bosses_defeated,
        app->stats.potions);
    canvas_draw_str(canvas, 4, 54, buf);

    canvas_draw_str_aligned(canvas, 64, 64, AlignCenter, AlignBottom, "[Back] Menu");
}

static void draw_scanning(Canvas* canvas, NfcRpgApp* app) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 14, AlignCenter, AlignCenter, "SCANNING NFC FIELD");

    uint8_t r = 6 + ((app->anim_frame % 3) * 4);
    canvas_draw_circle(canvas, 64, 34, r);
    canvas_draw_disc(canvas, 64, 34, 3);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, 64, 52, AlignCenter, AlignCenter, "Tap card to back of Flipper");
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "[Back] Cancel");
}

static void draw_result(Canvas* canvas, NfcRpgApp* app) {
    char buf[64];
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 11, AlignCenter, AlignCenter, app->status_msg);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 23, AlignCenter, AlignCenter, app->rarity_msg);

    snprintf(buf, sizeof(buf), "UID: %s", app->last_uid_str);
    canvas_draw_str_aligned(canvas, 64, 34, AlignCenter, AlignCenter, buf);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 47, AlignCenter, AlignCenter, app->stat_gain_msg);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, "[OK] Continue");
}

static void draw_boss_battle(Canvas* canvas, NfcRpgApp* app) {
    char buf[64];

    canvas_draw_box(canvas, 0, 0, 128, 12);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    snprintf(buf, sizeof(buf), "BOSS: %s", app->boss.name);
    canvas_draw_str_aligned(canvas, 64, 10, AlignCenter, AlignBottom, buf);
    canvas_set_color(canvas, ColorBlack);

    uint8_t bob = (app->anim_frame % 2);
    const uint8_t* b_sprite = (app->boss.sprite_id == 0) ? sprite_boss_dragon : sprite_boss_lich;
    canvas_draw_xbm(canvas, 100, 14 + bob, 24, 24, b_sprite);

    canvas_set_font(canvas, FontSecondary);
    snprintf(buf, sizeof(buf), "Boss HP: %ld/%ld", (long)app->boss.hp, (long)app->boss.max_hp);
    canvas_draw_str(canvas, 4, 22, buf);

    snprintf(
        buf,
        sizeof(buf),
        "Hero HP: %lu/%lu (P:%lu)",
        app->stats.hp,
        app->stats.max_hp,
        app->stats.potions);
    canvas_draw_str(canvas, 4, 32, buf);

    canvas_draw_rframe(canvas, 2, 38, 124, 14, 2);
    canvas_draw_str_aligned(canvas, 64, 48, AlignCenter, AlignBottom, app->boss.log_msg);

    if(app->boss.battle_over) {
        if(app->boss.player_won) {
            canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, app->stat_gain_msg);
        } else {
            canvas_draw_str_aligned(
                canvas, 64, 63, AlignCenter, AlignBottom, "[OK] Return to Menu");
        }
    } else {
        canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "[OK]Hit [R]Hvy [L]Pot");
    }
}

static void draw_tag_history(Canvas* canvas, NfcRpgApp* app) {
    char buf[48];

    canvas_set_font(canvas, FontPrimary);
    snprintf(buf, sizeof(buf), "SCANNED TAGS (%lu)", app->history_total);
    canvas_draw_str(canvas, 4, 10, buf);
    canvas_draw_line(canvas, 0, 13, 128, 13);

    canvas_set_font(canvas, FontSecondary);
    if(app->history_count == 0) {
        canvas_draw_str_aligned(canvas, 64, 35, AlignCenter, AlignCenter, "No tags scanned yet!");
    } else {
        uint8_t visible_rows = 3;
        for(uint8_t i = 0; i < visible_rows; i++) {
            uint32_t idx = app->history_scroll + i;
            if(idx < app->history_count) {
                snprintf(buf, sizeof(buf), "#%lu %s", idx + 1, app->history_uids[idx]);
                canvas_draw_str(canvas, 4, 24 + (i * 11), buf);
            }
        }
    }

    canvas_draw_str_aligned(
        canvas, 64, 63, AlignCenter, AlignBottom, "[Up/Dn] Scroll  [Back] Menu");
}

static void draw_reset_confirm(Canvas* canvas) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 16, AlignCenter, AlignCenter, "RESET ALL PROGRESS?");

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, 64, 32, AlignCenter, AlignCenter, "Wipes Hero stats & tag log.");
    canvas_draw_str_aligned(
        canvas, 64, 52, AlignCenter, AlignCenter, "[OK] Confirm   [Back] Cancel");
}

static void render_callback(Canvas* canvas, void* context) {
    NfcRpgApp* app = context;
    if(furi_mutex_acquire(app->mutex, 0) != FuriStatusOk) return;

    canvas_clear(canvas);

    switch(app->state) {
    case AppStateMainMenu:
        draw_main_menu(canvas, app);
        break;
    case AppStateHeroStats:
        draw_hero_stats(canvas, app);
        break;
    case AppStateScanning:
        draw_scanning(canvas, app);
        break;
    case AppStateResult:
        draw_result(canvas, app);
        break;
    case AppStateBossBattle:
        draw_boss_battle(canvas, app);
        break;
    case AppStateTagHistory:
        draw_tag_history(canvas, app);
        break;
    case AppStateResetConfirm:
        draw_reset_confirm(canvas);
        break;
    }

    furi_mutex_release(app->mutex);
}

static void input_callback(InputEvent* input_event, void* context) {
    NfcRpgApp* app = context;
    if(input_event->type == InputTypeShort) {
        furi_message_queue_put(app->event_queue, input_event, 0);
    }
}

// --- Main Entry Point ---

int32_t nfc_rpg_app(void* p) {
    UNUSED(p);

    NfcRpgApp* app = calloc(1, sizeof(NfcRpgApp));
    furi_check(app);

    app->state = AppStateMainMenu;
    app->menu_index = 0;
    app->anim_frame = 0;
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->event_queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->nfc = nfc_alloc();

    load_game(app);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, render_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    bool running = true;
    uint32_t tick = 0;

    while(running) {
        bool got_input = furi_message_queue_get(app->event_queue, &event, 150) == FuriStatusOk;
        bool redraw = got_input;
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(got_input) {
            if(app->state == AppStateMainMenu) {
                if(event.key == InputKeyUp) {
                    if(app->menu_index > 0) {
                        app->menu_index--;
                    } else {
                        app->menu_index = MENU_ITEM_COUNT - 1;
                    }
                } else if(event.key == InputKeyDown) {
                    app->menu_index = (app->menu_index + 1) % MENU_ITEM_COUNT;
                } else if(event.key == InputKeyOk) {
                    if(app->menu_index == 0) {
                        app->state = AppStateScanning;
                        app->scan_uid_len = 0;
                        app->poller = nfc_poller_alloc(app->nfc, NfcProtocolIso14443_3a);
                        nfc_poller_start(app->poller, nfc_rpg_poller_callback, app);
                    } else if(app->menu_index == 1) {
                        app->state = AppStateHeroStats;
                    } else if(app->menu_index == 2) {
                        load_tag_history(app);
                        app->state = AppStateTagHistory;
                    } else if(app->menu_index == 3) {
                        app->state = AppStateResetConfirm;
                    }
                } else if(event.key == InputKeyBack) {
                    running = false;
                }

            } else if(app->state == AppStateHeroStats) {
                if(event.key == InputKeyBack || event.key == InputKeyOk) {
                    app->state = AppStateMainMenu;
                }

            } else if(app->state == AppStateScanning) {
                if(event.key == InputKeyBack) {
                    app->state = AppStateMainMenu;
                }

            } else if(app->state == AppStateResult) {
                if(event.key == InputKeyOk || event.key == InputKeyBack) {
                    app->state = AppStateMainMenu;
                }

            } else if(app->state == AppStateBossBattle) {
                if(app->boss.battle_over) {
                    if(event.key == InputKeyOk || event.key == InputKeyBack) {
                        app->state = AppStateMainMenu;
                    }
                } else {
                    if(event.key == InputKeyOk) {
                        execute_boss_turn(app, 0);
                    } else if(event.key == InputKeyRight) {
                        execute_boss_turn(app, 1);
                    } else if(event.key == InputKeyLeft) {
                        execute_boss_turn(app, 2);
                    }
                }

            } else if(app->state == AppStateTagHistory) {
                if(event.key == InputKeyUp) {
                    if(app->history_scroll > 0) {
                        app->history_scroll--;
                    }
                } else if(event.key == InputKeyDown) {
                    if(app->history_count > 3 && app->history_scroll < app->history_count - 3) {
                        app->history_scroll++;
                    }
                } else if(event.key == InputKeyBack || event.key == InputKeyOk) {
                    app->state = AppStateMainMenu;
                }

            } else if(app->state == AppStateResetConfirm) {
                if(event.key == InputKeyOk) {
                    reset_all_save_data(app);
                    notification_message(app->notifications, &sequence_success);
                    app->menu_index = 0;
                    app->state = AppStateMainMenu;
                } else if(event.key == InputKeyBack) {
                    app->state = AppStateMainMenu;
                }
            }

        } else if(++tick % 3 == 0) {
            app->anim_frame++;
            redraw = true;
        }

        if(app->state == AppStateScanning && app->scan_uid_len) {
            nfc_rpg_handle_tag(app);
            redraw = true;
        }

        const bool stop_scan = app->poller && app->state != AppStateScanning;
        furi_mutex_release(app->mutex);

        if(stop_scan) {
            // The worker may be waiting for the same mutex during cancellation.
            nfc_poller_stop(app->poller);
            nfc_poller_free(app->poller);
            app->poller = NULL;
        }
        if(redraw) view_port_update(app->view_port);
    }

    nfc_free(app->nfc);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(app->event_queue);
    furi_mutex_free(app->mutex);
    free(app);

    return 0;
}
