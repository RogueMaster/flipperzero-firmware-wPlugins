// Sp00kR (based on Spectre): a paranormal ghost hunting toolkit for Flipper Zero.
//
// Release code v1.0
//
// Three tabs share one "spirit energy" level. The level is fed by real inputs
// where the hardware has them (NFC and 125 kHz reader fields, Sub-GHz noise,
// battery temperature) and by the hardware random number generator.
//
// It comes pre-loaded with four themed dictionaries (word banks) and access to
// a user-supplied word list loaded from the SD card, with the ability to choose
// which banks to use or exclude.
//
// Settings and configuration can be set in the "CFG" tab. The options
// are explained below:
//
// "PITCH", "SPEED", "MOUTH", and "THROAT" are all characteristics of the SAM
// voice which speaks when a word is received. Use UP and DOWN to select a row,
// then long-press LEFT or RIGHT to change its value. Like all SAM engines,
// things like "PITCH" and "SPEED" behave the opposite way you'd expect -
// a higher "PITCH" value will give a lower voice, and a higher "SPEED" value
// will decrease the rate at which the word is spoken. A short OK press will
// trigger a word so you can test how your adjusted voice settings sound.
//
// The "BANK" button lets you cycle between the "word bank" (dictionary) that
// Sp00kR uses to choose words from. Short-press OK to cycle through them -
// "AUTO" will select a bank each time a word is spoken (influenced by sensor
// activity), "SD" will read from the user-supplied "words.txt" file on the SD
// card, and a long-press of OK on the "SELECT" option will bring up a sub-menu
// which allows you to specify which banks are used via check boxes (in case
// you wanted to exclude certain dictionaries or allow for a more specific
// vocabulary).
//
// The "FLUX" button acts to introduce environmental factors from the hardware
// radios into the values provided by the random number generator, so that
// results are never purely machine-generated random chance. It can be set to
// "OFF" to revert to the behavior of the Flipper's actual RNG.
//
// The "MOD" button influences the SAM voice characteristics in the event of
// an unusually large "surge" or event. Toggle on or off with a short OK press.
//
// The "LOG" button allows the enabling or disabling of session logging to
// the SD card, which is stored in the file "session_log.txt" in Sp00kR's app
// data folder. Toggle on or off with a short OK press. A long OK press will
// open a compact preview of the session log, displaying the 16 most recent
// entries. Use UP and DOWN to scroll through the entries, and LEFT or RIGHT
// to cycle between time & word or sensor & bank information. A short press
// of RETURN (or OK) will exit the log viewer pane, and a long-press of OK
// while inside the log viewer allows you to clear "session_log.txt" - a
// prompt will appear asking to confirm this with a second long-press of OK
// before clearing the log file.
//
// The "VIB" button will enable or disable haptic vibrations, which are
// triggered when an event, surge, or communication occurs. Toggle on or off
// with a short OK press.
//
// The "GFX" button toggles the decorative animated skull graphics on or off
// with a short OK press.
//
// A long-press of RETURN while in the CFG tab allows you to reset all settings
// to the defaults. A prompt will appear asking to confirm with another long-
// press of OK before resetting the config file on the SD card.
//
// A long-press of OK in any area will mute sounds, but leave haptic
// vibrations as they are set in the CFG tab.
//
// Based on Spectre by rseufert   https://github.com/rseufert/spectre
// SAM engine from flipperzero-text2sam by Round-Pi   https://github.com/Round-Pi/flipperzero-text2sam
//
// Developed by epvarious and Gemini

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_rtc.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <lib/subghz/devices/cc1101_configs.h>
#include <math.h>
#include <datetime/datetime.h>

#include "sam_wrapper.h"

#include <storage/storage.h>
#include <stream/file_stream.h>
#include <stream/stream.h>

#define SD_WORDS_PATH   APP_DATA_PATH("words.txt") // Resolves to /ext/apps_data/sp00kr/words.txt
#define SAM_CONFIG_PATH APP_DATA_PATH("sam_config.bin")
#define SD_LOG_PATH     APP_DATA_PATH("session_log.txt")

#define TICK_MS 50
#define W       128
#define H       64
#define BODY_Y  12 // first row under the tab strip

#define BOOT_TICKS 65

#define BOX_POINTS     64
#define BOX_CHUNK      8
#define BOX_LOCK_DBM   (-76) // a signal must be at least this strong...
#define BOX_LOCK_RISE  10 // ...and this far above that frequency's usual level
#define BOX_LOCK_TICKS 24
#define BOX_COOLDOWN   100 // ticks between catches

#define WORD_MAX   12
#define TRANSCRIPT 3

#define RADAR_MAX 6
#define RADAR_CX  98
#define RADAR_CY  38
#define RADAR_R   24

typedef enum {
    ModeSense,
    ModeBox,
    ModeVoice,
    ModeSam,
    ModeCount,
} Mode;

static const char* const mode_names[ModeCount] = {"SENSE", "BOX", "VOICE", "CFG"};

typedef struct {
    uint32_t lo;
    uint32_t hi;
    const char* name;
} Band;

static const Band bands[] = {
    {300000000, 348000000, "300 MHz"},
    {387000000, 464000000, "433 MHz"},
    {779000000, 928000000, "868 MHz"},
};
#define BAND_COUNT COUNT_OF(bands)

typedef enum {
    AnswerNone,
    AnswerYes,
    AnswerNo,
    AnswerUnclear,
} Answer;

typedef struct {
    float angle; // radians, 0 = east, counter-clockwise
    float dist; // metres, 0.5..9.9
    uint8_t ttl; // ticks left
    bool alive;
} Blip;

typedef struct {
    FuriMutex* mutex;
    FuriMessageQueue* queue;
    ViewPort* view_port;
    NotificationApp* notifications;
    bool running;
    Mode mode;
    uint32_t frame;
    uint8_t boot;

    // sound
    bool sound;
    bool speaker_held;
    bool tone_on;

    // spirit energy, 0..100
    uint8_t energy;
    int16_t noise; // slow random walk
    int16_t surge; // decaying bursts
    uint8_t peak;

    // SENSE
    bool nfc_held;
    bool nfc_field;
    bool lf_field;
    float temp0;
    float temp;
    uint32_t temp_at;
    bool cold;
    uint8_t hist[W]; // energy history, newest last

    // BOX
    uint8_t band;
    uint8_t box_i;
    int8_t box_rssi[BOX_POINTS];
    int8_t box_avg[BOX_POINTS]; // slow average per point, so a new signal stands out
    bool box_seeded; // the averages hold a full first sweep
    uint8_t box_cooldown;
    uint32_t box_freq;
    int8_t box_last;
    bool box_lock;
    uint8_t box_lock_left;
    bool box_hold;

    // VOICE
    char word[WORD_MAX + 1];
    uint8_t word_len;
    uint8_t word_shown;
    uint8_t word_timer;
    uint8_t word_hold; // ticks the finished word stays up
    char transcript[TRANSCRIPT][WORD_MAX + 1];
    bool asked;
    uint8_t ask_left;
    uint8_t sam_pitch;
    uint8_t sam_speed;
    uint8_t sam_mouth;
    uint8_t sam_throat;
    uint8_t sam_sel;
    uint8_t sam_sub_sel; // 0 = MOD, 1 = LOG on bottom row

    // DICT
    uint8_t word_bank;
    uint8_t flux_mode; // 0 = OFF, 1 = ON, 2 = RND
    uint8_t voice_mod; // 0 = OFF, 1 = ON
    uint8_t log_enabled; // 0 = OFF, 1 = ON
    uint8_t sense_flux; // 0 = Geiger only (original), 1 = Spike-triggered speech ON
    uint8_t vibro_enabled; // 0 = OFF, 1 = ON
    uint8_t skulls_enabled; // 0 = OFF, 1 = ON
    uint8_t bank_mask; // Bitmask of enabled banks for SELECT mode (bits 0..4: CLASSIC..SD)
    uint8_t bank_menu_open; // 1 when the SELECT pop-up overlay is open
    uint8_t bank_menu_sel; // Cursor 0..4 inside the pop-up
    uint8_t credits_active; // 1 when secret credits screen is showing
    uint8_t secret_step; // Tracks progress through the secret button sequence
    int16_t credits_scroll; // Vertical scroll offset in pixels
    int8_t session_mood; // -50 (Ethereal/Calm) .. 0 (Neutral) .. +50 (Restless/Intense)
    uint8_t log_menu_open; // 1 when Session Log Viewer pop-up is open
    uint8_t log_menu_sel; // Selected entry index (0 = newest)
    uint8_t log_menu_detail; // 0 = HH:MM WORD, 1 = sensor/bank details
    uint8_t log_clear_confirm; // 1 after first long-OK warning toast
    uint8_t reset_confirm; // 1 after first long-Back warning toast on SAM tab
    uint8_t sd_warned;
    uint8_t log_entry_count; // Number of loaded tail entries (up to 16)
    char log_entries[16][96]; // Last 16 lines from session_log.txt (newest first)
    uint8_t last_bank;
    uint8_t last_flux;
    size_t sd_word_count;

    // LED: the notification service reads these later on its own thread,
    // so they live here for the whole run rather than on a stack frame
    NotificationMessage led_msg[3];
    const NotificationMessage* led_seq[5];
    uint32_t led_last;
    uint8_t flash;

    char toast[24];
    uint8_t toast_left;
} App;

// ------------------------------------------------------------------------------------------------------------------------ word banks

static const char* const words_default[] = {
    "YES",
    "NO",
    "MAYBE",
    "HERE",
    "THERE",
    "NEAR",
    "FAR",
    "STAY",
    "LEAVE",
    "GO",
    "STOP",
    "WAIT",
    "LOOK",
    "LISTEN",
    "HEAR",
    "SEE",
    "KNOW",
    "HELP",
    "PLEASE",
    "WHY",
    "WHO",
    "WHAT",
    "WHEN",
    "WHERE",
    "COME",
    "BACK",
    "AWAY",
    "DOWN",
    "UP",
    "LEFT",
    "RIGHT",
    "FRONT",
    "STEADY",
    "INSIDE",
    "OUTSIDE",
    "OPEN",
    "CLOSE",
    "BRIGHT",
    "DARK",
    "BALANCE",
    "WARM",
    "HOT",
    "ALIVE",
    "DEAD",
    "LOST",
    "FOUND",
    "ALONE",
    "TOGETHER",
    "FRIEND",
    "ENEMY",
    "SAFE",
    "PURPOSE",
    "HURT",
    "WEST",
    "PEACE",
    "REST",
    "SLEEP",
    "WAKE",
    "NAME",
    "SPEAK",
    "TALK",
    "QUIET",
    "LOUD",
    "FAST",
    "SLOW",
    "NOW",
    "LATER",
    "SOON",
    "NEVER",
    "ALWAYS",
    "AGAIN",
    "ONCE",
    "ONE",
    "TWO",
    "THREE",
    "MANY",
    "NOTHING",
    "ALL",
    "MINE",
    "YOURS",
    "TRUE",
    "FALSE",
    "WRONG",
    "PATIENCE",
    "BELIEVE",
    "DOUBT",
    "REMEMBER",
    "FORGET",
    "HIDE",
    "SEEK",
    "WATCH",
    "TEACH",
    "FOLLOW",
    "TURN",
    "TOUCH",
    "MOVE",
    "STILL",
    "END",
    "BEGIN",
    "DECIDE"
    "SMALL",
    "LITTLE",
    "LARGER",
    "MIDDLE",
    "COPY",
    "REPEAT",
    "WAGER",
    "FUTURE",
    "PAST",
    "LUCKY",
    "PREPARE",
    "AWARE",
    "ALLOW",
    "DENY",
    "FORBIDDEN",
    "RHYME",
    "DELIVER",
    "ARRANGE",
    "STRANGE",
    "ODD",
    "AMUSE",
    "CALM",
    "FULL",
    "DEMAND",
    "ATTENTION",
    "SLIP",
    "JUMP",
    "WISE",
    "FOOLISH",
    "LEARN",
    "AVOID",
    "ARRIVE",
    "ARISE",
    "QUICK",
    "HURRY",
    "RUSHED",
    "HASTE",
    "PILLOW",
    "CHARGE",
    "CHANGE",
    "STRANGER",
    "QUESTION",
    "ANSWER",
    "REPLY",
    "RESPOND",
    "EXCHANGE",
    "HAPPY",
    "PLEASED",
    "GREETINGS"};

static const char* const words_bank2[] = {
    "SHADOW",  "FORTUNE",    "BEHIND",   "WATCHING", "TRAPPED", "DANGER",   "FEAR",    "TERROR",
    "DREAD",   "NIGHTMARES", "MALICE",   "HATE",     "ANGER",   "RAGE",     "WRATH",   "CURSE",
    "CURSED",  "DOOM",       "GRAVE",    "TOMB",     "BELOW",   "REMAINS",  "BONE",    "ASHES",
    "BLOOD",   "WOUNDED",    "UNEASY",   "SUFFER",   "LIES",    "TORMENT",  "SCREAM",  "SOUTH",
    "WEEPING", "BEG",        "MERCY",    "NOISE",    "SCRATCH", "KNOCK",    "DRUG",    "DRINK",
    "LOCKED",  "BURIED",     "STRUGGLE", "DROWN",    "BURN",    "FIRE",     "SMOKE",   "RUDE",
    "DECAY",   "WORM",       "CRAWL",    "LURKING",  "STALK",   "HUNTED",   "PREY",    "TEETH",
    "CLAW",    "EYES",       "STARING",  "HUNGRY",   "COLD",    "FREEZING", "HOLLOW",  "EMPTY",
    "ABYSS",   "CRIME",      "DEMON",    "DEVIL",    "BEAST",   "MAYHEM",   "FIEND",   "EVIL",
    "WICKED",  "CLAIM",      "GUILT",    "PUNISH",   "REVENGE", "BEWARE",   "FLEE",    "RUN",
    "SNEAK",   "CHOKE",      "BROKEN",   "STOLEN",   "POISON",  "WORSE",    "KNIFE",   "SEVER",
    "SHELTER", "SEVERED",    "STUTTER",  "WITHER",   "UNWELL",  "FEVER",    "SPITE",   "VEX",
    "SMILE",   "CYNIC",      "ZOZO",     "JINX",     "PANIC",   "SOIL",     "ABANDON", "FLICKER",
    "WORRY"};

static const char* const words_bank3[] = {
    "SPIRIT",   "GHOST",    "SOUL",    "PRESENCE", "ENTITY",     "ENERGY",     "AURA",
    "ESSENCE",  "MIMIC",    "SPECTRE", "UNKNOWN",  "APPARITION", "VISITOR",    "GUARD",
    "GUIDE",    "ANCESTOR", "FAMILY",  "MOTHER",   "FATHER",     "CHILD",      "SISTER",
    "BROTHER",  "SON",      "WIFE",    "HUSBAND",  "MEMORY",     "REMEMBERED", "FORGOT",
    "FORGIVE",  "SORRY",    "REGRET",  "SORROW",   "GRIEF",      "MOURN",      "TEARS",
    "HEART",    "LOVE",     "HOPE",    "FAITH",    "PRAY",       "PRAYER",     "BLESS",
    "LIGHT",    "ANGEL",    "NORTH",   "BEYOND",   "CROSS",      "PASSING",    "DEPART",
    "RETURN",   "LINGER",   "REMAIN",  "WAITING",  "SEEKING",    "SEARCH",     "CALLING",
    "WHISPER",  "VOICE",    "MESSAGE", "SIGN",     "WONDER",     "AIR",        "CHILL",
    "BREEZE",   "CANDLE",   "FLAME",   "INCENSE",  "CIRCLE",     "MEDIUM",     "CHANNEL",
    "CONNECT",  "BRIDGE",   "BETTER",  "DREAM",    "VISION",     "PEACEFUL",   "GENTLE",
    "KIND",     "MOMENT",   "PROTECT", "COMFORT",  "LOVING",     "CRYSTAL",    "HELPING",
    "SOFT",     "WARMTH",   "EMBRACE", "GATHER",   "BELOVED",    "CHERISH",    "MISSING",
    "MELODY",   "MERCIFUL", "PURE",    "SCARED",   "COURAGE",    "HALO",       "SINGING",
    "ETERNITY", "AWAKE",    "TREE",    "FAMILIAR", "RING",       "SOFTLY",     "RELY",
    "DEPENDS",  "TASK",     "BELL",    "SWEET",    "PHARAOH"};

static const char* const words_bank4[] = {
    "ECHO",     "POCKET",    "MYSTERY",    "VOID",      "THRESHOLD", "BENEATH",   "WITHIN",
    "BETWEEN",  "MIRROR",    "REFLECTION", "LUNAR",     "MAZE",      "CHEEKY",    "RIDDLE",
    "SECRET",   "HIDDEN",    "UNSEEN",     "FORGOTTEN", "ANCIENT",   "TIME",      "ETERNAL",
    "INFINITE", "CYCLE",     "SPIRAL",     "PENDULUM",  "CRAZY",     "CLOCK",     "MIDNIGHT",
    "TWILIGHT", "ECLIPSE",   "TWIN",       "LAUGH",     "POLITE",    "PALE",      "MIST",
    "FOG",      "VAPOR",     "RELAX",      "STATIC",    "FREQUENCY", "WINDOW",    "VIBRATION",
    "SIGNAL",   "SEA",       "REWARD",     "PORTAL",    "DOORWAY",   "PASSAGE",   "CORRIDOR",
    "STAIRWAY", "CELLAR",    "ATTIC",      "TOWER",     "WATER",     "GLOW",      "KEY",
    "LOCK",     "SEALED",    "SWITCH",     "SYMBOL",    "OMEN",      "INNER",     "PROPHECY",
    "FATE",     "DESTINY",   "GROWING",    "OUTER",     "ABOVE",     "FRAGMENTS", "DUSTY",
    "SILENCE",  "STILLNESS", "SIGHT",      "SLEEPING",  "BECKON",    "DRIFT",     "FADING",
    "VANISH",   "DISSOLVE",  "JOKE",       "PARADOX",   "ILLUSION",  "HELLO",     "PET",
    "EVENT",    "ALTAR",     "RELIC",      "BLOOM",     "GLYPH",     "RUNE",      "ORACLE",
    "CHIME",    "PRISM",     "SHROUD",     "VEILED",    "MUMMY",     "CAT",       "CRYPTIC",
    "PENDANT",  "PRETEND",   "PRIME"};

#define BANK_SD_INDEX     4
#define BANK_AUTO_INDEX   5
#define BANK_SELECT_INDEX 6
#define BANK_MODE_COUNT   7

typedef struct {
    const char* name;
    const char* const* list;
    size_t count;
} WordBank;

// Index 0..3 = specific bank; Index 4 = AUTO (randomly cycles banks each word)

#define BANK_COUNT 4
static const WordBank word_banks[BANK_COUNT] = {
    {"CLASSIC", words_default, COUNT_OF(words_default)},
    {"DARK", words_bank2, COUNT_OF(words_bank2)},
    {"SPIRIT", words_bank3, COUNT_OF(words_bank3)},
    {"CRYPTIC", words_bank4, COUNT_OF(words_bank4)},
};

// ---------------------------------------------------------------- small helpers

static uint32_t rnd(uint32_t n) {
    return furi_hal_random_get() % n;
}

static size_t sd_words_count(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, APP_DATA_PATH(""));
    Stream* stream = file_stream_alloc(storage);

    // Create a starter words.txt if the user hasn't added one yet
    if(!storage_file_exists(storage, SD_WORDS_PATH)) {
        if(file_stream_open(stream, SD_WORDS_PATH, FSAM_WRITE, FSOM_CREATE_NEW)) {
            stream_write_cstring(
                stream,
                "OTHER\nTRACE\nGLIMMER\nSPARK\nSOUND\n"
                "STAIRS\nBASEMENT\nALCOVE\nGALLERY\nHALLWAY\n"
                "COURTYARD\nLANDING\nLATCH\nFOOTSTEPS\nHEAT\n"
                "SHIVER\nEAST\nCLIMB\nHAZE\nDUSK\n"
                "DAWN\nCHARM\nDIAL\nDIRECTION\nPULSE\n"
                "CURRENT\nCARRIER\nWAVES\nPATTERN\nSHIFT\n"
                "VESSEL\nHALT\nGLASS\nCLICK\nMAN\n"
                "WOMAN\nCLUES\nVALUE\nCROWDED\nARTIFACT\n"
                "KEEPSAKE\nWITHOUT\nINHERIT\nSETTLE\nREQUEST\n"
                "BOUNDARY\nPATHWAY\nROAD\nSTARS\nASK\n");
            file_stream_close(stream);
        }
    }

    size_t count = 0;
    if(file_stream_open(stream, SD_WORDS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        FuriString* line = furi_string_alloc();
        while(stream_read_line(stream, line)) {
            furi_string_trim(line);
            if(furi_string_size(line) > 0) count++;
        }
        furi_string_free(line);
    }

    file_stream_close(stream);
    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
    return count;
}

static bool
    sd_words_get_random(char* out_buf, size_t out_size, size_t total_count, uint32_t entropy) {
    if(total_count == 0) return false;
    size_t target = (rnd(total_count) + entropy) % total_count;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = file_stream_alloc(storage);
    bool found = false;

    if(file_stream_open(stream, SD_WORDS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        FuriString* line = furi_string_alloc();
        size_t idx = 0;
        while(stream_read_line(stream, line)) {
            furi_string_trim(line);
            if(furi_string_size(line) == 0) continue;
            if(idx == target) {
                strlcpy(out_buf, furi_string_get_cstr(line), out_size);
                found = true;
                break;
            }
            idx++;
        }
        furi_string_free(line);
    }

    file_stream_close(stream);
    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
    return found;
}

// --------------------------------------------------------------------------------------------------------- config file and session log

static void sam_config_save(const App* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, APP_DATA_PATH(""));
    Stream* stream = file_stream_alloc(storage);

    if(file_stream_open(stream, SAM_CONFIG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        uint8_t cfg[12] = {
            app->sam_pitch,
            app->sam_speed,
            app->sam_mouth,
            app->sam_throat,
            app->word_bank,
            app->flux_mode,
            app->voice_mod,
            app->log_enabled,
            app->sense_flux,
            app->vibro_enabled,
            app->skulls_enabled,
            app->bank_mask,
        };
        stream_write(stream, cfg, sizeof(cfg));
        file_stream_close(stream);
    }

    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
}

static void sam_config_load(App* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = file_stream_alloc(storage);

    if(file_stream_open(stream, SAM_CONFIG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint8_t cfg[12] = {0};
        if(stream_read(stream, cfg, sizeof(cfg)) == sizeof(cfg)) {
            if(cfg[0] >= 20 && cfg[0] <= 220) app->sam_pitch = cfg[0];
            if(cfg[1] >= 20 && cfg[1] <= 220) app->sam_speed = cfg[1];
            if(cfg[2] >= 20 && cfg[2] <= 220) app->sam_mouth = cfg[2];
            if(cfg[3] >= 20 && cfg[3] <= 220) app->sam_throat = cfg[3];
            if(cfg[4] < BANK_MODE_COUNT) app->word_bank = cfg[4];
            if(cfg[5] < 5) app->flux_mode = cfg[5];
            if(cfg[6] < 2) app->voice_mod = cfg[6];
            if(cfg[7] < 2) app->log_enabled = cfg[7];
            if(cfg[8] < 2) app->sense_flux = cfg[8];
            if(cfg[9] < 2) app->vibro_enabled = cfg[9];
            if(cfg[10] < 2) app->skulls_enabled = cfg[10];
            if((cfg[11] & 0x1F) != 0) app->bank_mask = cfg[11] & 0x1F;
        }
        file_stream_close(stream);
    }

    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
}

static void sam_config_reset(App* app) {
    app->sam_pitch = 84;
    app->sam_speed = 105;
    app->sam_mouth = 128;
    app->sam_throat = 128;
    app->word_bank = BANK_AUTO_INDEX;
    app->flux_mode = 2; // MED
    app->voice_mod = 1;
    app->log_enabled = 1;
    app->sense_flux = 1;
    app->vibro_enabled = 1;
    app->skulls_enabled = 1;
    app->bank_mask = 0x1F;
    app->bank_menu_open = 0;
    app->log_menu_open = 0;
    app->reset_confirm = 0;
    sam_config_save(app);
}

static void sd_log_word(const App* app, const char* word) {
    if(!app->log_enabled) return;

    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);

    const char* bname = "AUTO";
    if(app->last_bank < BANK_COUNT) {
        bname = word_banks[app->last_bank].name;
    } else if(app->last_bank == BANK_SD_INDEX) {
        bname = "SD";
    } else if(app->last_bank == BANK_MODE_COUNT) {
        bname = "ASK";
    }

    const char* fnames[5] = {"OFF", "LOW", "MED", "HIGH", "RND"};
    const char* fname = fnames[app->last_flux % 5];

    char qword[36];
    snprintf(qword, sizeof(qword), "\"%s\"", word);

    char line[160];
    snprintf(
        line,
        sizeof(line),
        "[%04u-%02u-%02u %02u:%02u:%02u] %-14s | ENERGY:%3u  SURGE:%3u  TEMP:%4.1fC  COLD:%c | BANK:%-7s FLUX:%s\n",
        dt.year,
        dt.month,
        dt.day,
        dt.hour,
        dt.minute,
        dt.second,
        qword,
        app->energy,
        app->surge,
        (double)app->temp,
        app->cold ? 'Y' : 'N',
        bname,
        fname);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, APP_DATA_PATH(""));
    Stream* stream = file_stream_alloc(storage);

    if(file_stream_open(stream, SD_LOG_PATH, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        stream_write_cstring(stream, line);
        file_stream_close(stream);
    }

    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
}

static bool tick_reached(uint32_t now, uint32_t deadline) {
    return (int32_t)(now - deadline) >= 0;
}

static void toast(App* app, const char* text) {
    strlcpy(app->toast, text, sizeof(app->toast));
    app->toast_left = 30;
}

static void sd_log_load_tail(App* app) {
    app->log_entry_count = 0;
    app->log_menu_sel = 0;
    app->log_menu_detail = 0;
    app->log_clear_confirm = 0;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = file_stream_alloc(storage);

    if(file_stream_open(stream, SD_LOG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t size = stream_size(stream);
        size_t read_len = (size > 1024) ? 1024 : size;
        if(read_len > 0) {
            stream_seek(stream, (int32_t)(size - read_len), StreamOffsetFromStart);
            char buf[1025];
            size_t got = stream_read(stream, (uint8_t*)buf, read_len);
            buf[got] = '\0';

            // Parse lines from end to start so index 0 is the newest logged entry
            int end = (int)got - 1;
            while(end >= 0 && (buf[end] == '\n' || buf[end] == '\r'))
                end--;

            while(end >= 0 && app->log_entry_count < 16) {
                int start = end;
                while(start > 0 && buf[start - 1] != '\n' && buf[start - 1] != '\r') {
                    start--;
                }
                // Skip partial first line if we seeked into the middle of the file
                if(start == 0 && size > read_len) break;

                size_t len = (size_t)(end - start + 1);
                if(len > 0) {
                    if(len >= sizeof(app->log_entries[0])) {
                        len = sizeof(app->log_entries[0]) - 1;
                    }
                    memcpy(app->log_entries[app->log_entry_count], &buf[start], len);
                    app->log_entries[app->log_entry_count][len] = '\0';
                    app->log_entry_count++;
                }

                end = start - 1;
                while(end >= 0 && (buf[end] == '\n' || buf[end] == '\r'))
                    end--;
            }
        }
        file_stream_close(stream);
    }

    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
}

static void sd_log_clear(App* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = file_stream_alloc(storage);

    if(file_stream_open(stream, SD_LOG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        file_stream_close(stream);
    }

    stream_free(stream);
    furi_record_close(RECORD_STORAGE);

    app->log_entry_count = 0;
    app->log_menu_sel = 0;
    app->log_clear_confirm = 0;
}

// --------------------------------------------------------------------------------------------------------------- sound

static void sound_tone(App* app, float freq, float volume) {
    if(!app->sound || furi_hal_rtc_is_flag_set(FuriHalRtcFlagStealthMode)) return;
    if(!app->speaker_held) {
        if(!furi_hal_speaker_acquire(10)) return;
        app->speaker_held = true;
    }
    furi_hal_speaker_start(freq, volume);
    app->tone_on = true;
}

static void sound_quiet(App* app) {
    if(app->tone_on) {
        furi_hal_speaker_stop();
        app->tone_on = false;
    }
}

static void sound_release(App* app) {
    sound_quiet(app);
    if(app->speaker_held) {
        furi_hal_speaker_release();
        app->speaker_held = false;
    }
}

// A Geiger-style tick: a couple of milliseconds of a high tone
static void sound_click(App* app) {
    if(!app->sound || furi_hal_rtc_is_flag_set(FuriHalRtcFlagStealthMode)) return;
    if(!app->speaker_held) {
        if(!furi_hal_speaker_acquire(10)) return;
        app->speaker_held = true;
    }
    furi_hal_speaker_start(3400.0f, 0.4f);
    furi_delay_ms(2);
    furi_hal_speaker_stop();
    app->tone_on = false;
}

// ------------------------------------------------------------------------------------------------------------- LED

static void led_init(App* app) {
    app->led_msg[0].type = NotificationMessageTypeLedRed;
    app->led_msg[1].type = NotificationMessageTypeLedGreen;
    app->led_msg[2].type = NotificationMessageTypeLedBlue;
    app->led_seq[0] = &app->led_msg[0];
    app->led_seq[1] = &app->led_msg[1];
    app->led_seq[2] = &app->led_msg[2];
    app->led_seq[3] = &message_do_not_reset;
    app->led_seq[4] = NULL;
    app->led_last = 0xFFFFFFFF;
}

static void led_update(App* app) {
    uint8_t r = 0, g = 0, b = 0;
    if(app->boot) {
        // a slow violet glow while the veil opens
        uint32_t t = app->frame % 40;
        uint8_t v = (t < 20 ? t : 40 - t) * 3;
        r = v;
        b = v;
    } else if(app->flash) {
        r = g = b = 255;
    } else {
        // breathing: ten steps up and ten down, a step every three frames
        uint32_t t = app->frame / 3 % 20;
        uint32_t breath = (t < 10 ? t : 20 - t); // 0..10
        uint32_t level = 8 + breath * (4 + app->energy / 4); // brighter when excited
        if(level > 255) level = 255;
        switch(app->mode) {
        case ModeSense:
            // green when quiet, through amber to red as the energy climbs
            r = app->energy * 255 / 100;
            g = 255 - r;
            break;
        case ModeBox:
            r = 255;
            g = 90;
            break;
        case ModeVoice:
            r = 160;
            b = 255;
            break;
        default:
            g = 200;
            b = 255;
            break;
        }
        r = r * level / 255;
        g = g * level / 255;
        b = b * level / 255;
    }
    uint32_t packed = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    if(packed == app->led_last) return;
    app->led_last = packed;
    app->led_msg[0].data.led.value = r;
    app->led_msg[1].data.led.value = g;
    app->led_msg[2].data.led.value = b;
    notification_message(app->notifications, (const NotificationSequence*)&app->led_seq);
}

// Something happened: flash the LED, buzz
static void event_announce(App* app) {
    app->flash = 3;
    if(app->vibro_enabled) {
        notification_message(app->notifications, &sequence_single_vibro);
    }
}

// ---------------------------------------------------------------------------------------------------------- spirit energy

// boost: steady contribution from real sensors. chance: surge odds per 1000 ticks.
static void energy_step(App* app, int boost, uint32_t chance) {
    int d = (int)rnd(7) - 3;
    app->noise += d;
    if(app->noise < 3) app->noise = 3; // never quite still
    if(app->noise > 22) app->noise = 22;
    if(app->surge > 0) app->surge -= MAX(1, app->surge / 12);
    if(rnd(1000) < chance) app->surge = 35 + rnd(50);
    int e = app->noise + app->surge + boost;
    e = CLAMP(e, 100, 0);
    app->energy = (app->energy * 3 + e) / 4;
    if(app->energy > app->peak) app->peak = app->energy;
    memmove(app->hist, app->hist + 1, W - 1);
    app->hist[W - 1] = app->energy;
}

static void energy_surge(App* app, int amount) {
    app->surge = MIN(100, app->surge + amount);
}

// ---------------------------------------------------------------------------------------------------------------------------- VOICE

static void voice_say(App* app, const char* word) {
    sound_quiet(app);
    for(size_t i = TRANSCRIPT - 1; i > 0; i--) {
        strlcpy(app->transcript[i], app->transcript[i - 1], sizeof(app->transcript[i]));
    }
    strlcpy(app->transcript[0], word, sizeof(app->transcript[0]));
    strlcpy(app->word, word, sizeof(app->word));
    app->word_len = strlen(app->word);
    app->word_shown = app->word_len;
    app->word_timer = 0;
    app->word_hold = 80;

    event_announce(app);

    if(app->mode == ModeSense) {
        toast(app, word);
    }

    // Paint the screen immediately so the mini-skull, toast, and word appear before speech starts
    furi_mutex_release(app->mutex);
    view_port_update(app->view_port);
    furi_mutex_acquire(app->mutex, FuriWaitForever);

    if(app->sound) {
        if(!app->speaker_held && furi_hal_speaker_acquire(10)) {
            app->speaker_held = true;
        }
        sound_quiet(app);

        int pitch = app->sam_pitch;
        int speed = app->sam_speed;
        int mouth = app->sam_mouth;
        int throat = app->sam_throat;

        // Apply temporary sensor modulation when MOD is ON and FLUX is active
        uint8_t mode = app->last_flux;

        if(app->voice_mod && mode > 0) {
            int scale = (mode == 3) ? 3 : (mode == 2 ? 2 : 1);

            if(app->surge > 35 || app->energy > 45) {
                int intensity = (app->surge > app->energy) ? app->surge : app->energy;
                int shift = ((intensity - 30) * scale) / 12;
                pitch += shift;
                speed += shift / 2;
                throat += shift;
            } else if(app->cold) {
                pitch -= 6 * scale;
                mouth += 8 * scale;
            }
        }
        // Subtle session mood shading when MOD is active
        if(app->session_mood > 20) {
            pitch -= 4;
            throat += 6;
        } else if(app->session_mood < -20) {
            pitch += 4;
            mouth += 5;
        }

        // Radio-bleed distortion when a voice breaks through on the BOX tab
        if(app->mode == ModeBox) {
            int jitter = (int)((app->box_freq / 1000) % 25) - 12;
            pitch += jitter;
            mouth -= 18; // Narrower, tinny radio bandpass character
            throat += 22; // Raspy carrier modulation
        }

        if(pitch < 20) pitch = 20;
        if(pitch > 220) pitch = 220;
        if(speed < 20) speed = 20;
        if(speed > 220) speed = 220;
        if(mouth < 20) mouth = 20;
        if(mouth > 220) mouth = 220;
        if(throat < 20) throat = 20;
        if(throat > 220) throat = 220;

        sam_speak_word(word, (uint8_t)pitch, (uint8_t)speed, (uint8_t)mouth, (uint8_t)throat);
    }

    sd_log_word(app, word);
    energy_surge(app, 50);
}

static void voice_say_random(App* app) {
    uint8_t mode = app->flux_mode;
    if(mode == 4) {
        mode = (rnd(2) == 0) ? 2 : 0; // RND: 50% MED (2), 50% OFF (0)
    }
    app->last_flux = mode;

    bool use_flux = (mode > 0);
    uint8_t surge_thresh = (mode == 1) ? 70 : (mode == 3 ? 35 : 50);
    uint8_t energy_thresh = (mode == 1) ? 75 : (mode == 3 ? 40 : 55);

    // 2-Word Breakthrough Phrases on extreme spikes when FLUX is MED, HIGH, or RND
    bool intense_spike = (app->energy > 70 || app->surge > 65 || (app->cold && app->energy > 65));
    uint8_t phrase_chance = (mode >= 3) ? 35 : (mode == 2 ? 20 : 0);

    if(use_flux && intense_spike && phrase_chance > 0 && rnd(100) < phrase_chance) {
        static const char* const phrases_calm[] = {
            "STAY HERE",
            "COLD AIR",
            "LISTEN TO ME",
            "NEAR YOU",
            "LOOK BACK",
            "SO COLD",
            "HEAR ME",
            "COME NEAR",
            "NOT ALONE",
            "DOOR OPEN",
            "COME BACK",
            "OVER HERE",
            "STAY CALM",
            "HERE I AM",
            "BE CAREFUL"

        };
        static const char* const phrases_dark[] = {
            "BEHIND YOU",
            "LEAVE NOW",
            "STUCK HERE",
            "WATCHING YOU",
            "RUN AWAY",
            "KEEP AWAY",
            "PLEASE HELP",
            "DANGER NEAR",
            "DONT LOOK",
            "DONT GO",
            "WE KNOW",
            "I SEE YOU",
            "JOIN US",
            "TOO LATE",
            "GETTING CLOSER"};

        // Respect SELECT bank mask: only use dark breakthrough phrases if DARK bank (bit 1) is enabled
        bool allow_dark = (app->word_bank == 1) || (app->word_bank == BANK_AUTO_INDEX) ||
                          (app->word_bank == BANK_SELECT_INDEX && (app->bank_mask & (1u << 1)));

        if(allow_dark && rnd(2) == 0) {
            app->last_bank = 1;
            voice_say(app, phrases_dark[rnd(COUNT_OF(phrases_dark))]);
        } else {
            app->last_bank = 2;
            voice_say(app, phrases_calm[rnd(COUNT_OF(phrases_calm))]);
        }
        return;
    }

    uint8_t b = app->word_bank;

    if(b == BANK_AUTO_INDEX || b == BANK_SELECT_INDEX) {
        uint8_t mask = (b == BANK_SELECT_INDEX) ? (app->bank_mask & 0x1F) : 0x1F;
        if(app->sd_word_count == 0) mask &= ~(1u << BANK_SD_INDEX);
        if(mask == 0) mask = 0x0F;

        uint8_t allowed[5];
        uint8_t n_allowed = 0;
        for(uint8_t i = 0; i < 5; i++) {
            if(mask & (1u << i)) allowed[n_allowed++] = i;
        }

        uint8_t preferred = 255;
        if(use_flux &&
           (app->surge > surge_thresh || app->energy > energy_thresh || app->session_mood > 25) &&
           rnd(10) < 7) {
            uint8_t cand = rnd(2) ? 1 : 3; // DARK or CRYPTIC
            if(mask & (1u << cand)) preferred = cand;
        } else if(use_flux && (app->cold || app->session_mood < -25) && rnd(10) < 6) {
            uint8_t cand = rnd(2) ? 2 : 0; // SPIRIT or CLASSIC
            if(mask & (1u << cand)) preferred = cand;
        }

        b = (preferred != 255) ? preferred : allowed[rnd(n_allowed)];
    }

    if(b == BANK_SD_INDEX) {
        char word[WORD_MAX + 1] = {0};
        uint32_t entropy = (uint32_t)app->energy + (uint32_t)app->surge + furi_get_tick();
        if(app->sd_word_count > 0 &&
           sd_words_get_random(word, sizeof(word), app->sd_word_count, entropy)) {
            app->last_bank = BANK_SD_INDEX;
            voice_say(app, word);
            return;
        }
        if(!app->sd_warned) {
            app->sd_warned = 1;
            toast(app, "SD EMPTY: CLASSIC");
        }
        b = 0; // Fallback to CLASSIC if SD file is empty/missing
    }

    if(b >= BANK_COUNT) b = 0;
    app->last_bank = b;
    const WordBank* bank = &word_banks[b];
    voice_say(app, bank->list[rnd(bank->count)]);
}

// Runs every tick in every mode so a word caught by the BOX plays out too.
// Returns true while letters are still arriving.
static bool voice_tick(App* app, bool audible) {
    UNUSED(audible);
    if(app->word_len == 0) return false;
    if(app->word_shown < app->word_len) {
        if(++app->word_timer >= 3) {
            app->word_timer = 0;
            app->word_shown++;
        }
        return true;
    }
    if(app->word_hold) {
        if(--app->word_hold == 0) {
            app->word[0] = 0;
            app->word_len = 0;
        }
    }
    return false;
}

static void voice_step(App* app) {
    uint32_t chance = 2 + (app->energy > 60 ? 10 : 0);
    energy_step(app, 0, chance);
    bool talking = voice_tick(app, true);
    if(!talking) sound_quiet(app);
    if(app->asked) {
        if(--app->ask_left == 0) {
            app->asked = false;
            voice_say_random(app);
        }
    } else if(app->word_len == 0 && app->surge > 45 && rnd(10) < 3) {
        voice_say_random(app);
    }
}

static void voice_ask(App* app) {
    uint8_t mode = app->flux_mode;
    if(mode == 4) mode = (rnd(2) == 0) ? 2 : 0;
    app->last_flux = mode;
    app->last_bank = BANK_MODE_COUNT; // Marks this entry as an "ASK" response
    if(app->asked) return;
    app->asked = true;
    app->ask_left = 20 + rnd(60);
    app->word[0] = 0;
    app->word_len = 0;
    if(app->session_mood < 50) {
        app->session_mood += 3;
        if(app->session_mood > 50) app->session_mood = 50;
    }
}

static void mood_step(App* app) {
    int mood = app->session_mood;

    if(app->energy > 65 || app->surge > 60) {
        mood += 2; // Strong EMF/energy pushes session toward Restless
    } else if(app->cold) {
        mood -= 2; // Cold spots pull session toward Ethereal
    } else if(app->energy < 25) {
        // Calm room gently drifts back toward neutral (0)
        if(mood > 0)
            mood--;
        else if(mood < 0)
            mood++;
    }

    if(mood > 50) mood = 50;
    if(mood < -50) mood = -50;
    app->session_mood = (int8_t)mood;
}

// ------------------------------------------------------------------------------------------------------------------------- SENSE

static void sense_start(App* app) {
    app->nfc_held = furi_hal_nfc_acquire() == FuriHalNfcErrorNone;
    if(app->nfc_held) furi_hal_nfc_field_detect_start();
    furi_hal_rfid_field_detect_start();
    app->temp0 = furi_hal_power_get_battery_temperature(FuriHalPowerICFuelGauge);
    app->temp = app->temp0;
    app->temp_at = furi_get_tick();
    app->cold = false;
    app->peak = app->energy;
}

static void sense_stop(App* app) {
    furi_hal_rfid_field_detect_stop();
    if(app->nfc_held) {
        furi_hal_nfc_field_detect_stop();
        furi_hal_nfc_release();
        app->nfc_held = false;
    }
    app->nfc_field = false;
    app->lf_field = false;
    sound_quiet(app);
}

static void sense_step(App* app) {
    uint32_t now = furi_get_tick();
    uint32_t lf_freq = 0;
    bool lf = furi_hal_rfid_field_is_present(&lf_freq);
    bool nfc = app->nfc_held && furi_hal_nfc_field_is_present();
    if(tick_reached(now, app->temp_at + 1000)) {
        app->temp_at = now;
        app->temp = furi_hal_power_get_battery_temperature(FuriHalPowerICFuelGauge);
        app->cold = app->temp < app->temp0 - 0.4f;
    }
    bool was = app->nfc_field || app->lf_field;
    app->lf_field = lf;
    app->nfc_field = nfc;
    int boost = (lf ? 45 : 0) + (nfc ? 70 : 0) + (app->cold ? 20 : 0);
    energy_step(app, boost, (lf || nfc) ? 25 : 2);
    if((lf || nfc) && !was) event_announce(app);
    voice_tick(app, false);

    // Spike-triggered speech on SENSE (only when sense_flux is ON and FLUX != OFF)
    if(app->sense_flux && app->word_len == 0 && app->flux_mode > 0) {
        uint8_t mode = (app->flux_mode == 4) ? ((rnd(2) == 0) ? 2 : 0) : app->flux_mode;
        uint8_t thresh = (mode == 1) ? 80 : (mode == 3 ? 40 : 60);
        if(mode > 0 && (app->surge > thresh || app->lf_field || app->nfc_field) && rnd(20) == 0) {
            voice_say_random(app);
            toast(app, app->word);
        }
    }

    // Geiger crackle, faster as the needle climbs; a warble at the top
    if(app->energy >= 85) {
        float f = 600.0f + (app->frame & 1 ? 200.0f : 0.0f) + rnd(60);
        sound_tone(app, f, 0.3f);
    } else {
        sound_quiet(app);
        uint32_t chance = 3 + (uint32_t)app->energy * app->energy / 120; // 3..86 %
        if(rnd(100) < chance) sound_click(app);
    }
}

// ---------------------------------------------------------------------------------------------------------------------------- BOX

static uint32_t box_point_freq(uint8_t band, uint8_t i) {
    const Band* b = &bands[band];
    return b->lo + (uint32_t)(((uint64_t)(b->hi - b->lo) * i) / (BOX_POINTS - 1));
}

static void box_clear(App* app) {
    memset(app->box_rssi, -100, sizeof(app->box_rssi));
    memset(app->box_avg, -100, sizeof(app->box_avg));
    app->box_seeded = false;
    app->box_cooldown = 40;
    app->box_i = 0;
    app->box_lock = false;
    app->box_lock_left = 0;
    app->box_last = -100;
}

static void box_start(App* app) {
    furi_hal_subghz_reset();
    furi_hal_subghz_idle();
    furi_hal_subghz_load_custom_preset(subghz_device_cc1101_preset_ook_650khz_async_regs);
    box_clear(app);
    app->box_hold = false;
}

static void box_stop(App* app) {
    furi_hal_subghz_idle();
    furi_hal_subghz_sleep();
    sound_quiet(app);
}

static int8_t box_read(void) {
    float rssi = furi_hal_subghz_get_rssi();
    return (int8_t)CLAMP(rssi, 0.0f, -127.0f);
}

static void box_step(App* app) {
    int8_t best = -127;
    if(app->box_lock) {
        // stay on the station for a moment
        furi_hal_subghz_idle();
        furi_hal_subghz_set_frequency_and_path(app->box_freq);
        furi_hal_subghz_rx();
        furi_delay_ms(4);
        app->box_last = box_read();
        furi_hal_subghz_idle();
        best = app->box_last;
        if(--app->box_lock_left == 0) app->box_lock = false;
    } else if(!app->box_hold) {
        bool fresh = false; // a signal this frequency does not usually carry
        uint32_t fresh_freq = 0;
        for(uint8_t k = 0; k < BOX_CHUNK; k++) {
            uint32_t freq = box_point_freq(app->band, app->box_i);
            int8_t v = -100;
            if(furi_hal_subghz_is_frequency_valid(freq)) {
                furi_hal_subghz_idle();
                furi_hal_subghz_set_frequency_and_path(freq);
                furi_hal_subghz_rx();
                furi_delay_ms(2);
                v = box_read();
            }
            int8_t* avg = &app->box_avg[app->box_i];
            if(app->box_seeded) {
                if(v >= BOX_LOCK_DBM && v >= *avg + BOX_LOCK_RISE) {
                    fresh = true;
                    fresh_freq = freq;
                }
                *avg = (*avg * 7 + v) / 8;
            } else {
                *avg = v;
            }
            app->box_rssi[app->box_i] = v;
            app->box_freq = freq;
            app->box_last = v;
            if(v > best) best = v;
            app->box_i = (app->box_i + 1) % BOX_POINTS;
            if(app->box_i == 0) app->box_seeded = true;
        }
        furi_hal_subghz_idle();
        if(app->box_cooldown) {
            app->box_cooldown--;
        } else if(fresh || rnd(400) == 0) {
            // something new is on the air (or the box just feels like it):
            // hold the station and let it speak
            if(fresh) app->box_freq = fresh_freq;
            app->box_lock = true;
            app->box_lock_left = BOX_LOCK_TICKS;
            app->box_cooldown = BOX_COOLDOWN;
            voice_say_random(app);
        }
    }

    int boost = CLAMP(((int)best + 95) * 2, 40, 0);
    energy_step(app, boost, app->box_lock ? 30 : 4);
    voice_tick(app, false);

    if(app->box_hold || app->box_lock) {
        sound_quiet(app);
    } else {
        // channel-hopping static: bursts of low noise with dropouts
        uint32_t r = rnd(10);
        if(r < 3) {
            sound_quiet(app);
        } else {
            float f = 130.0f + rnd(110) + ((int)app->box_last + 100) * 5.0f;
            sound_tone(app, f, 0.18f);
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------- modes

static void mode_start(App* app) {
    switch(app->mode) {
    case ModeSense:
        sense_start(app);
        break;
    case ModeBox:
        box_start(app);
        break;
    default:
        break;
    }
}

static void mode_stop(App* app) {
    switch(app->mode) {
    case ModeSense:
        sense_stop(app);
        break;
    case ModeBox:
        box_stop(app);
        break;
    default:
        sound_quiet(app);
        break;
    }
}

static void sam_step(App* app) {
    voice_tick(app, false);
    sound_quiet(app);
}

static void mode_step(App* app) {
    switch(app->mode) {
    case ModeSense:
        sense_step(app);
        break;
    case ModeBox:
        box_step(app);
        break;
    case ModeVoice:
        voice_step(app);
        break;
    case ModeSam:
        sam_step(app);
        break;
    default:
        break;
    }
}

static void mode_switch(App* app, int dir) {
    mode_stop(app);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->mode = (Mode)((app->mode + ModeCount + dir) % ModeCount);
    app->bank_menu_open = 0;
    app->log_menu_open = 0;
    furi_mutex_release(app->mutex);
    mode_start(app);
}

// ------------------------------------------------------------------------------------------------------------------------------ drawing

static void fill_tri_black(
    Canvas* canvas,
    int16_t x0,
    int16_t y0,
    int16_t x1,
    int16_t y1,
    int16_t x2,
    int16_t y2) {
    if(y0 > y1) {
        int16_t tx = x0, ty = y0;
        x0 = x1;
        y0 = y1;
        x1 = tx;
        y1 = ty;
    }
    if(y1 > y2) {
        int16_t tx = x1, ty = y1;
        x1 = x2;
        y1 = y2;
        x2 = tx;
        y2 = ty;
    }
    if(y0 > y1) {
        int16_t tx = x0, ty = y0;
        x0 = x1;
        y0 = y1;
        x1 = tx;
        y1 = ty;
    }
    if(y0 == y2) return;

    canvas_set_color(canvas, ColorBlack);
    for(int16_t y = y0; y <= y2; y++) {
        if(y < 0 || y >= 64) continue;
        int16_t xa = x0 + (int16_t)((int32_t)(x2 - x0) * (y - y0) / (y2 - y0));
        int16_t xb =
            (y < y1) ?
                (x0 + (int16_t)((int32_t)(x1 - x0) * (y - y0) / (y1 - y0))) :
                ((y2 == y1) ? x1 : (x1 + (int16_t)((int32_t)(x2 - x1) * (y - y1) / (y2 - y1))));
        if(xa > xb) {
            int16_t t = xa;
            xa = xb;
            xb = t;
        }
        canvas_draw_line(canvas, xa, y, xb, y);
    }
}

static void draw_3d_skull(Canvas* canvas, App* app, int16_t cx, int16_t cy, float zoom) {
    static const int8_t verts[14][3] = {
        {0, -11, 0},
        {-7, -7, 5},
        {7, -7, 5},
        {-7, -7, -5},
        {7, -7, -5},
        {0, -3, -7},
        {-8, 0, 3},
        {8, 0, 3},
        {-5, 3, 6},
        {5, 3, 6},
        {-5, 4, 1},
        {5, 4, 1},
        {-4, 9, 5},
        {4, 9, 5},
    };
    static const uint8_t faces[20][3] = {
        {0, 2, 1},  {0, 1, 3},   {0, 4, 2},  {0, 3, 4},  {1, 2, 6},   {2, 7, 6},   {6, 7, 8},
        {7, 9, 8},  {1, 6, 3},   {3, 6, 10}, {6, 8, 10}, {8, 12, 10}, {2, 4, 7},   {4, 11, 7},
        {7, 11, 9}, {9, 11, 13}, {3, 5, 4},  {3, 10, 5}, {4, 5, 11},  {10, 11, 5},
    };
    static const uint8_t jaw_faces[4][3] = {
        {10, 13, 12},
        {10, 11, 13},
        {10, 12, 13},
        {10, 13, 11},
    };
    static const float features[3][3] = {
        {-4.5f, -3.5f, 6.0f},
        {4.5f, -3.5f, 6.0f},
        {0.0f, 1.0f, 7.0f},
    };

    float angle = (float)app->frame * 0.12f;
    float ca = cosf(angle);
    float sa = sinf(angle);
    int bob = ((app->frame / 6) % 4 == 3) ? 1 : ((app->frame / 6) % 4);
    int jaw_drop = ((app->frame / 12) % 2) ? 1 : 0;

    int16_t px[14], py[14];
    for(uint8_t i = 0; i < 14; i++) {
        float x = (float)verts[i][0];
        float y = (float)verts[i][1] + (i >= 10 ? jaw_drop : 0);
        float z = (float)verts[i][2];

        float rx = x * ca - z * sa;
        float rz = x * sa + z * ca;

        float scale = 34.0f / (34.0f - rz);
        px[i] = cx + (int16_t)(rx * scale * zoom);
        py[i] = cy + bob + (int16_t)(y * scale * zoom);
    }

    for(uint8_t f = 0; f < 20; f++) {
        uint8_t i0 = faces[f][0], i1 = faces[f][1], i2 = faces[f][2];
        int32_t cross = (int32_t)(px[i1] - px[i0]) * (py[i2] - py[i0]) -
                        (int32_t)(py[i1] - py[i0]) * (px[i2] - px[i0]);
        if(cross > 0) {
            fill_tri_black(canvas, px[i0], py[i0], px[i1], py[i1], px[i2], py[i2]);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_line(canvas, px[i0], py[i0], px[i1], py[i1]);
            canvas_draw_line(canvas, px[i1], py[i1], px[i2], py[i2]);
            canvas_draw_line(canvas, px[i2], py[i2], px[i0], py[i0]);
        }
    }

    for(uint8_t f = 0; f < 4; f++) {
        uint8_t i0 = jaw_faces[f][0], i1 = jaw_faces[f][1], i2 = jaw_faces[f][2];
        int32_t cross = (int32_t)(px[i1] - px[i0]) * (py[i2] - py[i0]) -
                        (int32_t)(py[i1] - py[i0]) * (px[i2] - px[i0]);
        if(cross > 0) {
            fill_tri_black(canvas, px[i0], py[i0], px[i1], py[i1], px[i2], py[i2]);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_line(canvas, px[i0], py[i0], px[i1], py[i1]);
            canvas_draw_line(canvas, px[i1], py[i1], px[i2], py[i2]);
            canvas_draw_line(canvas, px[i2], py[i2], px[i0], py[i0]);
        }
    }

    int32_t face_cross =
        (int32_t)(px[2] - px[1]) * (py[6] - py[1]) - (int32_t)(py[2] - py[1]) * (px[6] - px[1]);
    if(face_cross > 0) {
        int16_t mx0 = (px[8] < px[9]) ? px[8] : px[9];
        int16_t mx1 = (px[8] < px[9]) ? px[9] : px[8];
        int16_t my_top = ((py[8] + py[9]) / 2) - 1;
        int16_t my_bot = ((py[12] + py[13]) / 2) - 4;
        int16_t mw = mx1 - mx0;

        if(mw > 4 && my_bot > my_top) {
            int16_t mh = my_bot - my_top + 1;
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_box(canvas, mx0 + 1, my_top, mw - 1, mh);

            canvas_set_color(canvas, ColorBlack);
            for(uint8_t t = 1; t <= 4; t++) {
                int16_t tx = mx0 + (mw * t) / 5;
                canvas_draw_box(canvas, tx, my_top, 2, mh);
            }

            int16_t gap_h = (jaw_drop > 0) ? 2 : 1;
            int16_t gap_y = my_top + (mh - gap_h) / 2;
            canvas_draw_box(canvas, mx0, gap_y, mw + 1, gap_h);
        }
    }

    canvas_set_color(canvas, ColorWhite);
    for(uint8_t f = 0; f < 3; f++) {
        float x = features[f][0];
        float y = features[f][1];
        float z = features[f][2];

        float rx = x * ca - z * sa;
        float rz = x * sa + z * ca;

        if(rz > 1.0f) {
            float scale = 34.0f / (34.0f - rz);
            int16_t fx = cx + (int16_t)(rx * scale * zoom);
            int16_t fy = cy + bob + (int16_t)(y * scale * zoom);
            if(f < 2) {
                canvas_draw_disc(canvas, fx, fy, 5);
            } else {
                canvas_draw_triangle(canvas, fx, fy, 5, 5, CanvasDirectionBottomToTop);
            }
        }
    }
    canvas_set_color(canvas, ColorBlack);
}

static void draw_credits(Canvas* canvas, App* app) {
    static const char* const lines[] = {
        " S  P  0  0  K  R ",
        "",
        "v 1 . 0",
        "",
        "",
        "",
        "PARANORMAL TOOLKIT",
        " FOR FLIPPER ZERO ",
        "",
        "",
        "",
        "",
        "THANKS TO:",
        "",
        "",
        "BRITTANY",
        "",
        "RSEUFERT",
        "&",
        "ROUND-PI",
        "",
        "G/A/C",
        "",
        "ROMEO+ROCCO",
        "<3",
        "",
        "",
        "",
        "",
        "DEVELOPED BY",
        "",
        "",
        "EPVARIOUS",
        "",
        " & ",
        "",
        "GEMINI",
        "",
        "",
        "",
        "",
        "",
        " STAY SPOOKY... ",
        "",
        "",
        "",
        "",
        "",
        "PRESS ANY KEY",
    };
    const uint8_t line_count = COUNT_OF(lines);

    // Spinning 3D skull centered on screen
    draw_3d_skull(canvas, app, 64, 32, 2.40f);

    // Slowly scroll text upward (1px every 2 frames) until all lines pass off top
    int16_t scroll_px = (int16_t)(app->credits_scroll / 2);
    int16_t total_h = (int16_t)line_count * 11;

    if(scroll_px <= total_h + 72) {
        app->credits_scroll++;
        canvas_set_font(canvas, FontSecondary);
        for(uint8_t i = 0; i < line_count; i++) {
            if(!lines[i][0]) continue;
            int16_t y = 70 + (int16_t)i * 11 - scroll_px;
            if(y < -8 || y > 72) continue;

            // Crisp white backing pill so text stays readable over the black 3D skull
            uint16_t w = canvas_string_width(canvas, lines[i]);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_box(canvas, 64 - (int16_t)w / 2 - 3, y - 7, w + 6, 9);
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_str_aligned(canvas, 64, y, AlignCenter, AlignBottom, lines[i]);
        }
    }
}

static const uint8_t ghost_bits[4][60] = {
    {
        // Frame 0: Neutral idle, jaw closed (20 x 20)
        0xc0, 0x3f, 0x00, 0xf0, 0xff, 0x00, 0xf8, 0xff, 0x01, 0xfc, 0xff, 0x03, 0xfc, 0xff, 0x03,
        0xfe, 0xff, 0x07, 0x0e, 0x0f, 0x07, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x0e, 0x0f, 0x07,
        0xfc, 0xf9, 0x03, 0xfc, 0xf9, 0x03, 0xf8, 0xf9, 0x01, 0xf0, 0xff, 0x00, 0xe0, 0x7f, 0x00,
        0x60, 0x69, 0x00, 0x60, 0x69, 0x00, 0xc0, 0x3f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    },
    {
        // Frame 1: Neutral brow, jaw open (20 x 20)
        0xc0, 0x3f, 0x00, 0xf0, 0xff, 0x00, 0xf8, 0xff, 0x01, 0xfc, 0xff, 0x03, 0xfc, 0xff, 0x03,
        0xfe, 0xff, 0x07, 0x0e, 0x0f, 0x07, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x0e, 0x0f, 0x07,
        0xfc, 0xf9, 0x03, 0xfc, 0xf9, 0x03, 0xf8, 0xf9, 0x01, 0xf0, 0xff, 0x00, 0x60, 0x69, 0x00,
        0x60, 0x60, 0x00, 0x60, 0x69, 0x00, 0xe0, 0x7f, 0x00, 0xc0, 0x3f, 0x00, 0x00, 0x00, 0x00,
    },
    {
        // Frame 2: Glaring brow + glowing pupils, jaw closed (20 x 20)
        0xc0, 0x3f, 0x00, 0xf0, 0xff, 0x00, 0xf8, 0xff, 0x01, 0xfc, 0xff, 0x03, 0xfc, 0xff, 0x03,
        0xfe, 0xff, 0x07, 0x8e, 0x1f, 0x07, 0xc6, 0x3f, 0x06, 0x26, 0x46, 0x06, 0x0e, 0x0f, 0x07,
        0xfc, 0xf9, 0x03, 0xfc, 0xf9, 0x03, 0xf8, 0xf9, 0x01, 0xf0, 0xff, 0x00, 0xe0, 0x7f, 0x00,
        0x60, 0x69, 0x00, 0x60, 0x69, 0x00, 0xc0, 0x3f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    },
    {
        // Frame 3: Glaring brow + glowing pupils, jaw open / chattering (20 x 20)
        0xc0, 0x3f, 0x00, 0xf0, 0xff, 0x00, 0xf8, 0xff, 0x01, 0xfc, 0xff, 0x03, 0xfc, 0xff, 0x03,
        0xfe, 0xff, 0x07, 0x8e, 0x1f, 0x07, 0xc6, 0x3f, 0x06, 0x26, 0x46, 0x06, 0x0e, 0x0f, 0x07,
        0xfc, 0xf9, 0x03, 0xfc, 0xf9, 0x03, 0xf8, 0xf9, 0x01, 0xf0, 0xff, 0x00, 0x60, 0x69, 0x00,
        0x60, 0x60, 0x00, 0x60, 0x69, 0x00, 0xe0, 0x7f, 0x00, 0xc0, 0x3f, 0x00, 0x00, 0x00, 0x00,
    },
};

// 16x16 chattering skull for SENSE tab (frame 0 = closed jaw, frame 1 = open jaw)
static const uint8_t mini_skull_bits[2][32] = {
    {
        // Frame 0: Jaw closed (16 x 16)
        0xf0, 0x0f, // 0: ....########....
        0xfc, 0x3f, // 1: ..############..
        0xfe, 0x7f, // 2: .##############.
        0xfe, 0x7f, // 3: .##############.
        0xff, 0xff, // 4: ################
        0x8f, 0xf1, // 5: ####...##...#### (eyes)
        0x8f, 0xf1, // 6: ####...##...#### (eyes)
        0x8f, 0xf1, // 7: ####...##...#### (eyes)
        0xff, 0xff, // 8: ################
        0x7e, 0x7e, // 9: .######..######. (nose)
        0x7c, 0x3e, // 10: ..#####..#####.. (nose)
        0xf8, 0x1f, // 11: ...##########...
        0xa8, 0x15, // 12: ...#.#.##.#.#... (teeth)
        0xf0, 0x0f, // 13: ....########.... (chin)
        0x00, 0x00, // 14: ................
        0x00, 0x00, // 15: ................
    },
    {
        // Frame 1: Jaw open / chattering (16 x 16)
        0xf0, 0x0f, // 0: ....########....
        0xfc, 0x3f, // 1: ..############..
        0xfe, 0x7f, // 2: .##############.
        0xfe, 0x7f, // 3: .##############.
        0xff, 0xff, // 4: ################
        0x8f, 0xf1, // 5: ####...##...#### (eyes)
        0x8f, 0xf1, // 6: ####...##...#### (eyes)
        0x8f, 0xf1, // 7: ####...##...#### (eyes)
        0xff, 0xff, // 8: ################
        0x7e, 0x7e, // 9: .######..######. (nose)
        0x7c, 0x3e, // 10: ..#####..#####.. (nose)
        0xf8, 0x1f, // 11: ...##########...
        0xa8, 0x15, // 12: ...#.#.##.#.#... (upper teeth)
        0x00, 0x00, // 13: ...#........#... (open gap)
        0xa8, 0x15, // 14: ...#.#.##.#.#... (lower teeth)
        0xf0, 0x0f, // 15: ....########.... (dropped chin)
    },
};

static void draw_tabs(Canvas* canvas, App* app) {
    canvas_set_font(canvas, FontSecondary);
    for(int i = 0; i < ModeCount; i++) {
        int x = i * 32;
        if(i == (int)app->mode) {
            canvas_draw_rbox(canvas, x, 0, 32, 11, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str_aligned(canvas, x + 16, 6, AlignCenter, AlignCenter, mode_names[i]);
        canvas_set_color(canvas, ColorBlack);
    }
    canvas_draw_line(canvas, 0, 11, W - 1, 11);
}

static void draw_footer(Canvas* canvas, App* app, const char* text) {
    canvas_set_font(canvas, FontSecondary);
    int w = canvas_string_width(canvas, text);
    if(w <= W - 4) {
        canvas_draw_str_aligned(canvas, 64, H - 1, AlignCenter, AlignBottom, text);
    } else {
        // Smooth ping-pong marquee with brief pauses at each end when line exceeds 124px
        int overflow = w - (W - 4);
        int pause = 16;
        int cycle = overflow * 2 + pause * 2;
        int t = (int)(app->frame % (uint32_t)cycle);
        int offset = 0;
        if(t < pause) {
            offset = 0;
        } else if(t < pause + overflow) {
            offset = t - pause;
        } else if(t < pause * 2 + overflow) {
            offset = overflow;
        } else {
            offset = cycle - t;
        }
        canvas_draw_str_aligned(canvas, 2 - offset, H - 1, AlignLeft, AlignBottom, text);
    }
}

static const char* sense_word(uint8_t e) {
    if(e >= 85) return "CONTACT";
    if(e >= 65) return "STRONG";
    if(e >= 40) return "PRESENCE";
    if(e >= 20) return "FAINT";
    return "QUIET";
}

static void draw_sense(Canvas* canvas, App* app) {
    const int cx = 64, cy = 60, r = 36;

    // Peak-hold trail state: snaps up immediately on spikes, holds briefly, then fades/dithers as it nears 0
    static uint8_t trail = 0;
    static uint8_t trail_peak = 0;
    static uint8_t hold = 0;
    static uint8_t decay_tick = 0;
    if(app->energy >= trail) {
        trail = app->energy;
        trail_peak = app->energy;
        hold = 24; // Hold peak spike for ~1.2s before shrinking back
        decay_tick = 0;
    } else if(hold > 0) {
        hold--;
    } else if(trail > app->energy) {
        // Slower decay as trail approaches 0 (every 1 frame near 100 -> every 5 frames near 0)
        uint8_t interval = 1 + (100 - trail) / 22;
        if(++decay_tick >= interval) {
            decay_tick = 0;
            trail--;
        }
    }

    // 12 Segmented K-II style arc blocks along the semi-circle (180 deg -> 0 deg)
    const int segs = 12;
    int lit_segs = (app->energy * segs + 50) / 100;
    for(int s = 0; s < segs; s++) {
        int a0 = 180 - s * (180 / segs) - 2;
        int a1 = 180 - (s + 1) * (180 / segs) + 2;
        bool filled = (s < lit_segs);
        for(int a = a1; a <= a0; a++) {
            float rad = a * 0.0174533f;
            float c = cosf(rad), sn = sinf(rad);
            if(filled) {
                canvas_draw_line(
                    canvas,
                    cx + (int)(c * (r - 4)),
                    cy - (int)(sn * (r - 4)),
                    cx + (int)(c * r),
                    cy - (int)(sn * r));
            } else if(a == a0 || a == a1) {
                canvas_draw_line(
                    canvas,
                    cx + (int)(c * (r - 4)),
                    cy - (int)(sn * (r - 4)),
                    cx + (int)(c * r),
                    cy - (int)(sn * r));
            } else {
                canvas_draw_dot(canvas, cx + (int)(c * r), cy - (int)(sn * r));
                canvas_draw_dot(canvas, cx + (int)(c * (r - 4)), cy - (int)(sn * (r - 4)));
            }
        }
    }

    // Inner peak-hold trail arc (r - 6 to r - 7) with dithered fade-out as it recedes
    if(trail > 0) {
        int trail_end = 180 - (int)(trail * 1.8f);
        if(trail_end < 0) trail_end = 0;
        int fade = (hold > 0 || trail_peak == 0) ? 100 : ((int)trail * 100) / (int)trail_peak;

        for(int a = trail_end; a <= 180; a++) {
            float rad = a * 0.0174533f;
            float c = cosf(rad), sn = sinf(rad);
            int x1 = cx + (int)(c * (r - 7));
            int y1 = cy - (int)(sn * (r - 7));
            int x2 = cx + (int)(c * (r - 6));
            int y2 = cy - (int)(sn * (r - 6));

            if(fade >= 75) {
                // Full solid 2px arc while holding or near peak
                canvas_draw_line(canvas, x1, y1, x2, y2);
            } else if(fade >= 45) {
                // 1px solid core + dithered outer edge
                canvas_draw_dot(canvas, x2, y2);
                if((a & 1) == 0) canvas_draw_dot(canvas, x1, y1);
            } else if(fade >= 20) {
                // 50% stipple fade
                if((a & 1) == 0) canvas_draw_dot(canvas, x2, y2);
            } else {
                // 25% faint ghost stipple right before vanishing
                if((a & 3) == 0) canvas_draw_dot(canvas, x2, y2);
            }
        }
    }

    // Tapered V-shaped pointer needle + solid pivot hub
    float needle = (180.0f - app->energy * 1.8f) * 0.0174533f;
    float perp = needle + 1.5708f;
    int nx = cx + (int)(cosf(needle) * (r - 8));
    int ny = cy - (int)(sinf(needle) * (r - 8));
    int bx1 = cx + (int)(cosf(perp) * 2.5f);
    int by1 = cy - (int)(sinf(perp) * 2.5f);
    int bx2 = cx - (int)(cosf(perp) * 2.5f);
    int by2 = cy + (int)(sinf(perp) * 2.5f);
    canvas_draw_line(canvas, bx1, by1, nx, ny);
    canvas_draw_line(canvas, bx2, by2, nx, ny);
    canvas_draw_line(canvas, cx, cy, nx, ny);
    canvas_draw_disc(canvas, cx, cy, 3);

    canvas_set_font(canvas, FontPrimary);
    char num[8];
    snprintf(num, sizeof(num), "%u", app->energy);
    canvas_draw_str_aligned(canvas, cx, cy - 13, AlignCenter, AlignBottom, num);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, BODY_Y + 9, sense_word(app->energy));
    char temp[16];
    snprintf(temp, sizeof(temp), "%.1fC", (double)app->temp);
    canvas_draw_str_aligned(canvas, W - 2, BODY_Y + 9, AlignRight, AlignBottom, temp);

    // Compact alert badges on right that never collide with the dial arc
    const char* note = app->nfc_field ? "NFC!" :
                       app->lf_field  ? "LF!" :
                       app->cold      ? "COLD!" :
                                        NULL;
    if(note && (app->frame / 5) % 2 == 0) {
        canvas_draw_str_aligned(canvas, W - 2, BODY_Y + 19, AlignRight, AlignBottom, note);
    }

    // Track new peak values and invert the peak number badge for ~2.5s (always visible on left)
    static uint8_t last_peak = 0;
    static uint8_t peak_flash = 0;
    if(app->peak != last_peak) {
        if(app->peak > last_peak && last_peak > 0) {
            peak_flash = 50; // Flash for ~2.5 seconds on new high peak
        } else if(app->peak < last_peak) {
            peak_flash = 0; // Clear flash on BASELINE RESET
        }
        last_peak = app->peak;
    }
    if(peak_flash > 0) peak_flash--;

    canvas_draw_str(canvas, 2, BODY_Y + 19, "peak");
    char pk_val[8];
    snprintf(pk_val, sizeof(pk_val), "%u", app->peak);
    int val_x = 2 + canvas_string_width(canvas, "peak ");
    bool invert_badge = (peak_flash > 0) && ((app->frame / 3) % 2 == 0);
    if(invert_badge) {
        int val_w = canvas_string_width(canvas, pk_val);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, val_x - 1, BODY_Y + 11, val_w + 2, 9);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_draw_str(canvas, val_x, BODY_Y + 19, pk_val);
    canvas_set_color(canvas, ColorBlack);

    // Bottom-right FLUX speech toggle pill (Up/Down to toggle)
    if(app->sense_flux) {
        canvas_draw_box(canvas, 101, 53, 26, 9);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_frame(canvas, 101, 53, 26, 9);
    }
    canvas_draw_str_aligned(canvas, 114, 61, AlignCenter, AlignBottom, "FLUX");
    canvas_set_color(canvas, ColorBlack);

    // Bottom-left 16x16 chattering skull when SENSE FLUX triggers a word
    if(app->skulls_enabled && app->word_hold > 0) {
        uint8_t jaw = (app->frame / 4) % 2;
        canvas_draw_xbm(canvas, 4, 44, 16, 16, mini_skull_bits[jaw]);
    }
}

static void draw_box(Canvas* canvas, App* app) {
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, BODY_Y + 9, bands[app->band].name);
    const char* status = app->box_hold ? "HOLD" : app->box_lock ? "SIGNAL" : "SWEEP";
    canvas_draw_str_aligned(canvas, W - 2, BODY_Y + 9, AlignRight, AlignBottom, status);
    if(app->box_lock && (app->frame / 3) % 2 == 0) {
        canvas_draw_rframe(canvas, W - 36, BODY_Y + 1, 35, 10, 2);
    }

    // 16x16 chattering skull on the left when SIGNAL locks or a word bleeds through (respects GFX toggle)
    if(app->skulls_enabled && (app->box_lock || app->word_hold > 0)) {
        uint8_t jaw = (app->frame / 3) % 2;
        canvas_draw_xbm(canvas, 4, BODY_Y + 15, 16, 16, mini_skull_bits[jaw]);
    }

    char freq[16];
    snprintf(
        freq, sizeof(freq), "%lu.%03lu", app->box_freq / 1000000, (app->box_freq / 1000) % 1000);
    canvas_set_font(canvas, FontBigNumbers);
    int freq_x = (app->skulls_enabled && (app->box_lock || app->word_hold > 0)) ? 72 : 64;
    canvas_draw_str_aligned(canvas, freq_x, BODY_Y + 30, AlignCenter, AlignBottom, freq);

    // the spectrum ribbon, two pixels per point
    const int base = H - 1, hmax = 14;
    for(int i = 0; i < BOX_POINTS; i++) {
        int v = app->box_rssi[i] + 100; // -100..-60 -> 0..40
        int h = CLAMP(v * hmax / 40, hmax, 0);
        if(h) canvas_draw_line(canvas, i * 2, base, i * 2, base - h);
    }
    // the cursor
    int cx = app->box_i * 2;
    canvas_draw_line(canvas, cx, base - hmax - 2, cx, base - hmax);

    if(app->word_len) {
        char buf[WORD_MAX + 1];
        memcpy(buf, app->word, app->word_shown);
        buf[app->word_shown] = 0;
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, BODY_Y + 36, AlignCenter, AlignTop, buf);
    }
}

static void draw_voice(Canvas* canvas, App* app) {
    canvas_set_font(canvas, FontSecondary);
    if(app->asked) {
        canvas_draw_str(canvas, 2, BODY_Y + 9, "asking");
    } else if(app->word_len) {
        canvas_draw_str(canvas, 2, BODY_Y + 9, "they speak");
    } else {
        canvas_draw_str(canvas, 2, BODY_Y + 9, "listening");
    }
    int dots = (app->frame / 6) % 4;
    for(int i = 0; i < dots; i++)
        canvas_draw_box(canvas, 52 + i * 4, BODY_Y + 7, 2, 2);
    char e[12];
    snprintf(e, sizeof(e), "energy %u", app->energy);
    canvas_draw_str_aligned(canvas, W - 2, BODY_Y + 9, AlignRight, AlignBottom, e);

    int center_x = 64;
    int wave_x0 = 24;
    int wave_x1 = 104;

    if(app->skulls_enabled) {
        center_x = 75;
        wave_x0 = 33;
        wave_x1 = 122;

        // Reactive 20x20 skull: chatters with glaring brow when speaking, glares on ask/spikes/restless mood
        uint8_t frame_idx = 0;
        bool restless_glare = (app->session_mood > 30) &&
                              (app->energy > 45 || ((app->frame / 16) % 3 == 0));
        if(app->word_hold > 0) {
            frame_idx = 2 + ((app->frame / 3) % 2);
        } else if(app->surge > 65 || app->cold || app->asked || restless_glare) {
            frame_idx = 2;
        }
        int bob = (app->word_hold > 0) ? 0 : (((app->frame / 8) % 2) ? 1 : 0);
        canvas_draw_xbm(canvas, 6, 26 + bob, 20, 20, ghost_bits[frame_idx]);
    }

    if(app->word_len) {
        char buf[WORD_MAX + 1];
        memcpy(buf, app->word, app->word_shown);
        buf[app->word_shown] = 0;
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, center_x, 36, AlignCenter, AlignCenter, buf);
        int w = canvas_string_width(canvas, buf);
        if(app->word_shown < app->word_len && (app->frame & 2)) {
            canvas_draw_box(canvas, center_x + w / 2 + 2, 31, 5, 9);
        }
    } else if(app->asked) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas, center_x, 36, AlignCenter, AlignCenter, (app->frame / 4) % 2 ? "?" : "");
    } else {
        // a faint waveform while nothing comes through
        int prev = 36;
        for(int x = wave_x0; x < wave_x1; x++) {
            int y = 36 + (int)(sinf((x + app->frame * 2) * 0.25f) * (2 + app->energy / 20));
            canvas_draw_line(canvas, x - 1, prev, x, y);
            prev = y;
        }
    }

    canvas_set_font(canvas, FontSecondary);
    char line[64] = "";
    for(size_t i = 0; i < TRANSCRIPT; i++) {
        if(!app->transcript[i][0]) break;
        if(i) strlcat(line, "  ", sizeof(line));
        strlcat(line, app->transcript[i], sizeof(line));
    }
    draw_footer(canvas, app, line[0] ? line : "OK: ask a question");
}

//---------------------------------------------------------------------------------------------------------------- vertex skull boot animation
static void draw_boot(Canvas* canvas, App* app) {
    // Render spinning 3D skull centered at (64, 24) at 2.10x zoom
    draw_3d_skull(canvas, app, 64, 24, 2.10f);

    // Inverted 100px black banner with wider-spaced double-struck white title + short flanks
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 14, 49, 100, 9);

    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 54, AlignCenter, AlignCenter, "S   P   0   0   K   R");
    canvas_draw_str_aligned(canvas, 65, 54, AlignCenter, AlignCenter, "S   P   0   0   K   R");
    canvas_draw_line(canvas, 17, 53, 23, 53);
    canvas_draw_line(canvas, 105, 53, 111, 53);

    // Slim 3px progress bar along bottom edge
    canvas_set_color(canvas, ColorBlack);
    int w = (BOOT_TICKS - app->boot) * 100 / BOOT_TICKS;
    canvas_draw_frame(canvas, 14, 60, 100, 3);
    canvas_draw_box(canvas, 14, 60, w, 3);
}

//----------------------------------------------------------------------------------------------------------------rest of draw

static void draw_sam(Canvas* canvas, App* app) {
    canvas_set_font(canvas, FontSecondary);

    const char* labels[4] = {"PITCH", "SPEED", "MOUTH", "THROAT"};
    uint8_t vals[4] = {app->sam_pitch, app->sam_speed, app->sam_mouth, app->sam_throat};

    // Rows 0..3: PITCH, SPEED, MOUTH, THROAT (full-row black highlight with inverted white contents)
    for(uint8_t i = 0; i < 4; i++) {
        uint8_t y = 20 + i * 8;
        bool sel = (app->sam_sel == i);
        if(sel) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(canvas, 2, y - 7, 124, 8);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
        }

        canvas_draw_str(canvas, 4, y, labels[i]);

        uint8_t bar_x = 45;
        uint8_t bar_w = 58;
        canvas_draw_frame(canvas, bar_x, y - 6, bar_w, 6);
        uint8_t fill = (uint8_t)(((int)(vals[i] - 20) * (bar_w - 2)) / 200);
        if(fill > 0) {
            canvas_draw_box(canvas, bar_x + 1, y - 5, fill, 4);
        }

        char vbuf[8];
        snprintf(vbuf, sizeof(vbuf), "%u", vals[i]);
        canvas_draw_str_aligned(canvas, W - 4, y, AlignRight, AlignBottom, vbuf);
        canvas_set_color(canvas, ColorBlack);
    }

    // Row 4: "BANK:" text + bank pill (sub 0), "FLUX:" text + flux pill (sub 1)
    uint8_t r4y = 52;
    const char* bname = "AUTO";
    if(app->word_bank < BANK_COUNT) {
        bname = word_banks[app->word_bank].name;
    } else if(app->word_bank == BANK_SD_INDEX) {
        bname = "SD";
    } else if(app->word_bank == BANK_SELECT_INDEX) {
        bname = "SELECT";
    }

    const char* fnames[5] = {"OFF", "LOW", "MED", "HIGH", "RND"};
    const char* fname = fnames[app->flux_mode % 5];

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_str(canvas, 3, r4y, "BANK:");
    canvas_draw_str(canvas, 72, r4y, "FLUX:");

    const char* r4_vals[2] = {bname, fname};
    uint8_t r4_px[2] = {29, 98};
    uint8_t r4_pw[2] = {38, 26};

    for(uint8_t i = 0; i < 2; i++) {
        bool active = (i == 0) ? true : (app->flux_mode > 0);
        if(active) {
            canvas_draw_box(canvas, r4_px[i], r4y - 7, r4_pw[i], 8);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_draw_frame(canvas, r4_px[i], r4y - 7, r4_pw[i], 8);
        }
        canvas_draw_str_aligned(
            canvas, r4_px[i] + r4_pw[i] / 2, r4y, AlignCenter, AlignBottom, r4_vals[i]);
        canvas_set_color(canvas, ColorBlack);
        if(app->sam_sel == 4 && app->sam_sub_sel == i) {
            canvas_draw_frame(canvas, r4_px[i] - 2, r4y - 8, r4_pw[i] + 4, 10);
        }
    }

    // Row 5: Four side-by-side toggles: MOD (0), LOG (1), VIB (2), GFX (3)
    uint8_t my = 62;
    const char* pnames[4] = {"MOD", "LOG", "VIB", "GFX"};
    uint8_t pstates[4] = {
        app->voice_mod, app->log_enabled, app->vibro_enabled, app->skulls_enabled};
    uint8_t px[4] = {4, 35, 66, 97};

    for(uint8_t i = 0; i < 4; i++) {
        if(pstates[i]) {
            canvas_draw_box(canvas, px[i], my - 7, 28, 8);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_draw_frame(canvas, px[i], my - 7, 28, 8);
        }
        canvas_draw_str_aligned(canvas, px[i] + 14, my, AlignCenter, AlignBottom, pnames[i]);
        canvas_set_color(canvas, ColorBlack);
        if(app->sam_sel == 5 && app->sam_sub_sel == i) {
            canvas_draw_frame(canvas, px[i] - 2, my - 8, 32, 10);
        }
    }

    // Pop-up modal overlay for In-App Session Log Viewer
    if(app->log_menu_open) {
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 6, 4, 116, 56);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_frame(canvas, 6, 4, 116, 56);
        canvas_draw_frame(canvas, 8, 6, 112, 52);

        canvas_set_font(canvas, FontSecondary);
        if(app->log_entry_count == 0) {
            canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignCenter, "NO LOG ENTRIES");
            canvas_draw_str_aligned(canvas, 64, 42, AlignCenter, AlignCenter, "BACK: CLOSE");
        } else {
            uint8_t top = 0;
            if(app->log_menu_sel >= 5) {
                top = app->log_menu_sel - 4;
            }
            for(uint8_t row = 0; row < 5; row++) {
                uint8_t idx = top + row;
                if(idx >= app->log_entry_count) break;

                uint8_t ry = 15 + row * 9;
                bool sel = (idx == app->log_menu_sel);
                if(sel) {
                    canvas_draw_box(canvas, 10, ry - 7, 104, 9);
                    canvas_set_color(canvas, ColorWhite);
                }

                const char* raw = app->log_entries[idx];

                // Extract HH:MM from "[YYYY-MM-DD HH:MM:SS]"
                char hhmm[6] = "--:--";
                if(raw[0] == '[' && strlen(raw) >= 17) {
                    hhmm[0] = raw[12];
                    hhmm[1] = raw[13];
                    hhmm[2] = ':';
                    hhmm[3] = raw[15];
                    hhmm[4] = raw[16];
                    hhmm[5] = '\0';
                }

                const char* bptr = strstr(raw, "BANK:");
                const char* eptr = strstr(raw, "ENERGY:");
                const char* sptr = strstr(raw, "SURGE:");

                if(sel && app->log_menu_detail) {
                    // Page 1 (Detail): "EN:19 SG:12 BK:DARK"
                    int ev = eptr ? atoi(eptr + 7) : 0;
                    int sv = sptr ? atoi(sptr + 6) : 0;
                    char bbuf[10] = "AUTO";
                    if(bptr) {
                        const char* bs = bptr + 5;
                        while(*bs == ' ' || *bs == '"')
                            bs++;
                        size_t bl = strcspn(bs, " \"\r\n");
                        if(bl > 8) bl = 8;
                        if(bl > 0) {
                            memcpy(bbuf, bs, bl);
                            bbuf[bl] = '\0';
                        }
                    }
                    char disp[28];
                    snprintf(disp, sizeof(disp), "EN:%d SG:%d BK:%s", ev, sv, bbuf);
                    canvas_draw_str(canvas, 12, ry, disp);
                } else {
                    // Page 0 (Default): HH:MM left-aligned, WORD right-aligned
                    const char* q1 = strchr(raw, '"');
                    const char* wptr = strstr(raw, "WORD:");
                    char wbuf[16] = {0};

                    if(q1) {
                        const char* ws = q1 + 1;
                        size_t wl = strcspn(ws, "\"\r\n");
                        if(wl > 15) wl = 15;
                        memcpy(wbuf, ws, wl);
                    } else if(wptr) {
                        const char* ws = wptr + 5;
                        while(*ws == ' ' || *ws == '"')
                            ws++;
                        size_t wl = strcspn(ws, " \"\r\n");
                        if(wl > 15) wl = 15;
                        memcpy(wbuf, ws, wl);
                    }

                    if(wbuf[0]) {
                        canvas_draw_str(canvas, 12, ry, hhmm);
                        canvas_draw_str_aligned(canvas, 112, ry, AlignRight, AlignBottom, wbuf);
                    } else {
                        canvas_draw_str(canvas, 12, ry, raw);
                    }
                }

                canvas_set_color(canvas, ColorBlack);
            }

            // Slim scrollbar on right edge of pop-up when > 5 entries
            if(app->log_entry_count > 5) {
                uint8_t track_h = 44;
                uint8_t thumb_h = (track_h * 5) / app->log_entry_count;
                if(thumb_h < 6) thumb_h = 6;
                uint8_t thumb_y =
                    9 + ((track_h - thumb_h) * app->log_menu_sel) / (app->log_entry_count - 1);
                canvas_draw_box(canvas, 116, thumb_y, 2, thumb_h);
            }
        }
    }

    // Pop-up modal overlay when configuring SELECT word banks
    if(app->bank_menu_open) {
        char sd_label[16];
        snprintf(sd_label, sizeof(sd_label), "SD (%u)", (unsigned)app->sd_word_count);
        const char* names[5] = {"CLASSIC", "DARK", "SPIRIT", "CRYPTIC", sd_label};

        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 20, 4, 88, 56);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_frame(canvas, 20, 4, 88, 56);
        canvas_draw_frame(canvas, 22, 6, 84, 52);

        canvas_set_font(canvas, FontSecondary);
        for(uint8_t i = 0; i < 5; i++) {
            uint8_t ry = 15 + i * 9;
            bool checked = (app->bank_mask & (1u << i)) != 0;
            if(app->bank_menu_sel == i) {
                canvas_draw_box(canvas, 24, ry - 7, 80, 9);
                canvas_set_color(canvas, ColorWhite);
            }
            // Fixed 7x7 pixel checkbox so every row aligns cleanly
            canvas_draw_frame(canvas, 27, ry - 6, 7, 7);
            if(checked) {
                canvas_draw_box(canvas, 29, ry - 4, 3, 3);
            }
            canvas_draw_str(canvas, 38, ry, names[i]);
            canvas_set_color(canvas, ColorBlack);
        }
    }
}

static void draw_callback(Canvas* canvas, void* context) {
    App* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    if(app->boot) {
        draw_boot(canvas, app);
    } else if(app->credits_active) {
        draw_credits(canvas, app);
    } else {
        draw_tabs(canvas, app);
        switch(app->mode) {
        case ModeSense:
            draw_sense(canvas, app);
            break;
        case ModeBox:
            draw_box(canvas, app);
            break;
        case ModeVoice:
            draw_voice(canvas, app);
            break;
        case ModeSam:
            draw_sam(canvas, app);
            break;
        default:
            break;
        }
        if(app->flash) canvas_invert_color(canvas);
    }
    if(app->toast_left && !app->credits_active) {
        canvas_set_font(canvas, FontSecondary);
        int w = canvas_string_width(canvas, app->toast) + 8;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 64 - w / 2, 22, w, 13);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, 64 - w / 2, 22, w, 13, 2);
        canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignCenter, app->toast);
    }
    furi_mutex_release(app->mutex);
}

// ------------------------------------------------------------------------------------------------------------------------------ input

static void input_callback(InputEvent* event, void* context) {
    FuriMessageQueue* queue = context;
    furi_message_queue_put(queue, event, 0);
}

static void sam_adjust_selected(App* app, int delta) {
    if(app->sam_sel == 4) {
        int dir = (delta > 0) ? 1 : -1;
        if(app->sam_sub_sel == 0) {
            app->word_bank = (app->word_bank + BANK_MODE_COUNT + dir) % BANK_MODE_COUNT;
            if(app->word_bank == BANK_SD_INDEX) {
                app->sd_word_count = sd_words_count();
                app->sd_warned = 0;
            }
        } else {
            app->flux_mode = (app->flux_mode + 5 + dir) % 5;
        }
        return;
    }
    if(app->sam_sel == 5) {
        if(app->sam_sub_sel == 0) {
            app->voice_mod = app->voice_mod ? 0 : 1;
            toast(app, app->voice_mod ? "VOICE MODULATION ON" : "VOICE MODULATION OFF");
        } else if(app->sam_sub_sel == 1) {
            app->log_enabled = app->log_enabled ? 0 : 1;
            toast(app, app->log_enabled ? "LOGGING ON" : "LOGGING OFF");
        } else if(app->sam_sub_sel == 2) {
            app->vibro_enabled = app->vibro_enabled ? 0 : 1;
            if(app->vibro_enabled && app->notifications) {
                notification_message(app->notifications, &sequence_single_vibro);
            }
            toast(app, app->vibro_enabled ? "VIBRATION ON" : "VIBRATION OFF");
        } else {
            app->skulls_enabled = app->skulls_enabled ? 0 : 1;
            toast(app, app->skulls_enabled ? "SKULLS ON" : "SKULLS OFF");
        }
        return;
    }
    uint8_t* targets[4] = {&app->sam_pitch, &app->sam_speed, &app->sam_mouth, &app->sam_throat};
    uint8_t* val = targets[app->sam_sel % 4];
    int next = (int)(*val) + delta;
    if(next < 20) next = 20;
    if(next > 220) next = 220;
    *val = (uint8_t)next;
}

static void handle_input(App* app, const InputEvent* event) {
    if(app->boot) {
        if(event->type == InputTypeShort) {
            if(event->key == InputKeyOk) {
                app->boot = BOOT_TICKS;
            } else {
                app->boot = 1;
            }
        }
        return;
    }
    if(app->credits_active) {
        if(event->type == InputTypeShort) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->credits_active = 0;
            furi_mutex_release(app->mutex);
        }
        return;
    }
    if(app->mode == ModeSam && app->log_menu_open) {
        if(event->type == InputTypeLong && event->key == InputKeyOk) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            if(app->log_entry_count > 0) {
                if(!app->log_clear_confirm) {
                    app->log_clear_confirm = 1;
                    toast(app, "HOLD OK AGAIN: CLEAR");
                } else {
                    sd_log_clear(app);
                    toast(app, "LOG CLEARED");
                }
            }
            furi_mutex_release(app->mutex);
            return;
        }
        if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            if(event->key == InputKeyBack ||
               (event->key == InputKeyOk && event->type == InputTypeShort)) {
                app->log_menu_open = 0;
                app->log_clear_confirm = 0;
            } else if(event->key == InputKeyUp && app->log_entry_count > 0) {
                app->log_clear_confirm = 0;
                if(app->log_menu_sel > 0) {
                    app->log_menu_sel--;
                } else {
                    app->log_menu_sel = app->log_entry_count - 1;
                }
            } else if(event->key == InputKeyDown && app->log_entry_count > 0) {
                app->log_clear_confirm = 0;
                app->log_menu_sel = (app->log_menu_sel + 1) % app->log_entry_count;
            } else if(
                (event->key == InputKeyLeft || event->key == InputKeyRight) &&
                event->type == InputTypeShort && app->log_entry_count > 0) {
                app->log_clear_confirm = 0;
                app->log_menu_detail = app->log_menu_detail ? 0 : 1;
            }
            furi_mutex_release(app->mutex);
        }
        return;
    }
    if(event->type == InputTypeShort) {
        if(app->mode == ModeSense) {
            static const InputKey code[7] = {
                InputKeyUp,
                InputKeyUp,
                InputKeyDown,
                InputKeyDown,
                InputKeyUp,
                InputKeyDown,
                InputKeyOk,
            };
            if(event->key == code[app->secret_step]) {
                app->secret_step++;
                if(app->secret_step == 7) {
                    app->secret_step = 0;
                    furi_mutex_acquire(app->mutex, FuriWaitForever);
                    app->credits_active = 1;
                    app->credits_scroll = 0;
                    furi_mutex_release(app->mutex);
                    return;
                }
            } else {
                app->secret_step = (event->key == InputKeyUp) ? 1 : 0;
            }
        } else {
            app->secret_step = 0;
        }
    }

    if(app->mode == ModeSam && app->bank_menu_open) {
        if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            if(event->key == InputKeyBack && event->type == InputTypeShort) {
                app->bank_menu_open = 0;
            } else if(event->key == InputKeyUp) {
                app->bank_menu_sel = (app->bank_menu_sel + 4) % 5;
            } else if(event->key == InputKeyDown) {
                app->bank_menu_sel = (app->bank_menu_sel + 1) % 5;
            } else if(
                event->type == InputTypeShort &&
                (event->key == InputKeyOk || event->key == InputKeyLeft ||
                 event->key == InputKeyRight)) {
                uint8_t bit = (1u << app->bank_menu_sel);
                uint8_t next_mask = app->bank_mask ^ bit;
                if((next_mask & 0x1F) != 0) {
                    app->bank_mask = next_mask;
                    if(app->bank_menu_sel == BANK_SD_INDEX) {
                        app->sd_word_count = sd_words_count();
                        app->sd_warned = 0;
                    }
                } else {
                    toast(app, "MIN 1 BANK");
                }
            }
            furi_mutex_release(app->mutex);
        }
        return;
    }

    if(event->type == InputTypeLong && event->key == InputKeyOk) {
        if(app->mode == ModeSam && app->sam_sel == 4 && app->sam_sub_sel == 0 &&
           app->word_bank == BANK_SELECT_INDEX) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->sd_word_count = sd_words_count();
            app->bank_menu_open = 1;
            furi_mutex_release(app->mutex);
            return;
        }
        if(app->mode == ModeSam && app->sam_sel == 5 && app->sam_sub_sel == 1) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            sd_log_load_tail(app);
            app->log_menu_open = 1;
            furi_mutex_release(app->mutex);
            return;
        }
        app->sound = !app->sound;
        if(!app->sound) sound_quiet(app);
        toast(app, app->sound ? "SOUND ON" : "SOUND OFF");
        return;
    }
    if(event->type == InputTypeLong && event->key == InputKeyBack && app->mode == ModeSam) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(!app->reset_confirm) {
            app->reset_confirm = 1;
            toast(app, "HOLD BACK AGAIN: RESET");
        } else {
            sam_config_reset(app);
            toast(app, "DEFAULTS RESTORED");
        }
        furi_mutex_release(app->mutex);
        return;
    }
    if(event->type == InputTypeShort && app->reset_confirm) {
        app->reset_confirm = 0;
    }
    if((event->type == InputTypeLong || event->type == InputTypeRepeat) && app->mode == ModeSam &&
       (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        if(app->sam_sel >= 4) {
            if(event->type == InputTypeLong) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                uint8_t cols = (app->sam_sel == 4) ? 2 : 4;
                int dir = (event->key == InputKeyRight) ? 1 : (cols - 1);
                app->sam_sub_sel = (app->sam_sub_sel + dir) % cols;
                furi_mutex_release(app->mutex);
            }
            return;
        }
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        sam_adjust_selected(app, event->key == InputKeyRight ? 5 : -5);
        furi_mutex_release(app->mutex);
        return;
    }
    if(event->type == InputTypeLong && app->mode == ModeVoice &&
       (event->key == InputKeyUp || event->key == InputKeyDown)) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(event->key == InputKeyUp && app->sam_speed < 130) {
            app->sam_speed += 5;
        } else if(event->key == InputKeyDown && app->sam_speed > 50) {
            app->sam_speed -= 5;
        }
        char buf[24];
        snprintf(buf, sizeof(buf), "PITCH:%u SPEED:%u", app->sam_pitch, app->sam_speed);
        toast(app, buf);
        furi_mutex_release(app->mutex);
        return;
    }
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return;
    bool repeat = event->type == InputTypeRepeat;
    switch(event->key) {
    case InputKeyBack:
        if(!repeat) app->running = false;
        break;
    case InputKeyLeft:
        if(!repeat) {
            if(app->mode == ModeSam && app->sam_sel >= 4) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                uint8_t cols = (app->sam_sel == 4) ? 2 : 4;
                app->sam_sub_sel = (app->sam_sub_sel + cols - 1) % cols;
                furi_mutex_release(app->mutex);
            } else {
                mode_switch(app, -1);
            }
        }
        break;
    case InputKeyRight:
        if(!repeat) {
            if(app->mode == ModeSam && app->sam_sel >= 4) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                uint8_t cols = (app->sam_sel == 4) ? 2 : 4;
                app->sam_sub_sel = (app->sam_sub_sel + 1) % cols;
                furi_mutex_release(app->mutex);
            } else {
                mode_switch(app, 1);
            }
        }
        break;
    case InputKeyUp:
    case InputKeyDown:
        if(repeat) break;
        if(app->mode == ModeSense) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->sense_flux = app->sense_flux ? 0 : 1;
            toast(app, app->sense_flux ? "SENSE FLUX ON" : "SENSE FLUX OFF");
            furi_mutex_release(app->mutex);
        } else if(app->mode == ModeBox) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            int dir = event->key == InputKeyUp ? 1 : -1;
            app->band = (app->band + BAND_COUNT + dir) % BAND_COUNT;
            box_clear(app);
            furi_mutex_release(app->mutex);
        } else if(app->mode == ModeVoice) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            if(event->key == InputKeyUp && app->sam_pitch < 150) {
                app->sam_pitch += 5;
            } else if(event->key == InputKeyDown && app->sam_pitch > 40) {
                app->sam_pitch -= 5;
            }
            char buf[24];
            snprintf(buf, sizeof(buf), "PITCH:%u SPEED:%u", app->sam_pitch, app->sam_speed);
            toast(app, buf);
            furi_mutex_release(app->mutex);
        } else if(app->mode == ModeSam) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            int dir = event->key == InputKeyDown ? 1 : -1;
            app->sam_sel = (app->sam_sel + 6 + dir) % 6;
            if(app->sam_sel == 4 && app->sam_sub_sel > 1) {
                app->sam_sub_sel = 1;
            }
            furi_mutex_release(app->mutex);
        }
        break;
    case InputKeyOk:
        if(repeat) break;
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        switch(app->mode) {
        case ModeSense:
            app->peak = app->energy;
            app->temp0 = app->temp;
            app->cold = false;
            app->session_mood = 0;
            toast(app, "BASELINE RESET");
            break;
        case ModeBox:
            app->box_hold = !app->box_hold;
            break;
        case ModeVoice:
            voice_ask(app);
            break;
        case ModeSam:
            if(app->sam_sel >= 4) {
                sam_adjust_selected(app, 1);
                if(app->sam_sel == 4 && app->sam_sub_sel == 0 &&
                   app->word_bank == BANK_SELECT_INDEX) {
                    toast(app, "HOLD OK: EDIT");
                } else if(app->sam_sel == 5 && app->sam_sub_sel == 1 && app->log_enabled) {
                    toast(app, "HOLD OK: VIEW");
                }
            } else {
                voice_say_random(app);
            }
            break;
        default:
            break;
        }
        furi_mutex_release(app->mutex);
        break;
    default:
        break;
    }
}

// ------------------------------------------------------------------------------------------------------------------------------------ main

static void tick(App* app) {
    // hardware work happens here; the shared state is updated under the lock
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->boot) {
        if(--app->boot == 0) {
            furi_mutex_release(app->mutex);
            mode_start(app);
            furi_mutex_acquire(app->mutex, FuriWaitForever);
        }
    } else {
        mode_step(app);
    }
    app->frame++;
    if(app->flash) app->flash--;
    if(app->toast_left) app->toast_left--;
    if((app->frame % 16) == 0) {
        mood_step(app);
    }
    furi_mutex_release(app->mutex);
    led_update(app);

    view_port_update(app->view_port);
}

int32_t sp00kr_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->running = true;
    app->sound = true;
    app->band = 1;
    app->boot = BOOT_TICKS;
    app->noise = 8;
    app->sam_pitch = 84;
    app->sam_speed = 105;
    app->sam_mouth = 128;
    app->sam_throat = 128;
    app->sam_sel = 0;
    app->word_bank = BANK_AUTO_INDEX; // 0=CLASSIC, 1=DARK, 2=SPIRIT, 3=CRYPTIC, 4=AUTO
    app->sd_word_count = sd_words_count();
    app->flux_mode = 2; // MED
    app->voice_mod = 1; // ON
    app->log_enabled = 1; // Default to ON on first run
    app->sense_flux = 1;
    app->vibro_enabled = 1; // Default to ON
    app->skulls_enabled = 1; // Default to ON
    app->bank_mask = 0x1F; // All 5 banks (bits 0..4) enabled by default
    app->bank_menu_sel = 0;
    app->credits_active = 0;
    app->secret_step = 0;
    app->credits_scroll = 0;
    app->session_mood = 0;
    app->log_menu_open = 0;
    app->log_clear_confirm = 0;
    app->reset_confirm = 0;
    app->log_entry_count = 0;
    app->sd_warned = 0;
    sam_config_load(app);

    app->bank_menu_open = 0;

    led_init(app);
    box_clear(app);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app->queue);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, app->view_port, GuiLayerFullscreen);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    notification_message(app->notifications, &sequence_display_backlight_enforce_on);

    InputEvent event;
    uint32_t next = furi_get_tick();
    while(app->running) {
        uint32_t now = furi_get_tick();
        uint32_t wait = tick_reached(now, next) ? 0 : next - now;
        if(furi_message_queue_get(app->queue, &event, wait) == FuriStatusOk) {
            handle_input(app, &event);
            continue;
        }
        if(!app->running) break;
        next += TICK_MS;
        if(tick_reached(furi_get_tick(), next + 200)) next = furi_get_tick();
        tick(app);
    }

    if(!app->boot) mode_stop(app);
    sound_release(app);
    notification_message(app->notifications, &sequence_reset_rgb);
    notification_message(app->notifications, &sequence_display_backlight_enforce_auto);
    furi_record_close(RECORD_NOTIFICATION);
    gui_remove_view_port(gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);
    furi_message_queue_free(app->queue);
    furi_mutex_free(app->mutex);
    sam_config_save(app);
    free(app);
    return 0;
}
