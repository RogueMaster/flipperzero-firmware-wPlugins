#include "ir_storage.h"

#include <flipper_format/flipper_format.h>
#include <furi.h>
#include <infrared_transmit.h>
#include <storage/storage.h>
#include <stdlib.h>
#include <string.h>

#define IR_FILE_HEADER  "IR signals file"
#define IR_FILE_VERSION 1
#define IR_FILE_TMP     EXT_PATH("infrared/.sweetir.ir.tmp")

typedef struct CachedSignal {
    char* name;
    bool is_raw;
    InfraredMessage message;
    uint32_t* raw_timings;
    size_t raw_cnt;
    uint32_t raw_frequency;
    float raw_duty_cycle;
    struct CachedSignal* next;
} CachedSignal;

static char active_ir_path[256] = SWEETIR_DEFAULT_IR_FILE;
static char active_ir_name[64] = "Remote";
static CachedSignal* cache_head = NULL;

static char* dup_cstr(const char* s) {
    size_t len = strlen(s) + 1;
    char* copy = malloc(len);
    if(copy) memcpy(copy, s, len);
    return copy;
}

static void free_cached_signal(CachedSignal* sig) {
    if(!sig) return;
    free(sig->name);
    free(sig->raw_timings);
    free(sig);
}

void ir_storage_free(void) {
    CachedSignal* cur = cache_head;
    while(cur) {
        CachedSignal* next = cur->next;
        free_cached_signal(cur);
        cur = next;
    }
    cache_head = NULL;
}

static void cache_remove(const char* name) {
    CachedSignal** pp = &cache_head;
    while(*pp) {
        if(strcmp((*pp)->name, name) == 0) {
            CachedSignal* dead = *pp;
            *pp = dead->next;
            free_cached_signal(dead);
            return;
        }
        pp = &(*pp)->next;
    }
}

static void cache_put_parsed(const char* name, const InfraredMessage* msg) {
    cache_remove(name);
    CachedSignal* sig = calloc(1, sizeof(CachedSignal));
    if(!sig) return;
    sig->name = dup_cstr(name);
    if(!sig->name) {
        free(sig);
        return;
    }
    sig->is_raw = false;
    sig->message = *msg;
    sig->message.repeat = false;
    sig->next = cache_head;
    cache_head = sig;
}

static void cache_put_raw(
    const char* name,
    const uint32_t* timings,
    size_t timings_cnt,
    uint32_t frequency,
    float duty_cycle) {
    cache_remove(name);
    CachedSignal* sig = calloc(1, sizeof(CachedSignal));
    if(!sig) return;
    sig->name = dup_cstr(name);
    sig->raw_timings = malloc(timings_cnt * sizeof(uint32_t));
    if(!sig->name || !sig->raw_timings) {
        free_cached_signal(sig);
        return;
    }
    memcpy(sig->raw_timings, timings, timings_cnt * sizeof(uint32_t));
    sig->is_raw = true;
    sig->raw_cnt = timings_cnt;
    sig->raw_frequency = frequency;
    sig->raw_duty_cycle = duty_cycle;
    sig->next = cache_head;
    cache_head = sig;
}

static void ir_storage_reload_cache(void) {
    ir_storage_free();

    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(!storage_file_exists(storage, active_ir_path)) {
        furi_record_close(RECORD_STORAGE);
        return;
    }

    FlipperFormat* ff = flipper_format_file_alloc(storage);
    FuriString* header = furi_string_alloc();
    FuriString* cur_name = furi_string_alloc();
    FuriString* sig_type = furi_string_alloc();
    FuriString* proto_str = furi_string_alloc();

    do {
        if(!flipper_format_file_open_existing(ff, active_ir_path)) break;

        uint32_t version = 0;
        if(!flipper_format_read_header(ff, header, &version)) break;
        if(furi_string_cmp_str(header, IR_FILE_HEADER) != 0 || version != IR_FILE_VERSION) break;

        while(flipper_format_read_string(ff, "name", cur_name)) {
            if(!flipper_format_read_string(ff, "type", sig_type)) break;

            if(furi_string_cmp_str(sig_type, "parsed") == 0) {
                uint8_t addr_bytes[4] = {0};
                uint8_t cmd_bytes[4] = {0};

                if(!flipper_format_read_string(ff, "protocol", proto_str)) break;
                if(!flipper_format_read_hex(ff, "address", addr_bytes, 4)) break;
                if(!flipper_format_read_hex(ff, "command", cmd_bytes, 4)) break;

                InfraredProtocol protocol =
                    infrared_get_protocol_by_name(furi_string_get_cstr(proto_str));
                if(!infrared_is_protocol_valid(protocol)) continue;

                InfraredMessage msg = {
                    .protocol = protocol,
                    .address = ((uint32_t)addr_bytes[0]) | ((uint32_t)addr_bytes[1] << 8) |
                               ((uint32_t)addr_bytes[2] << 16) | ((uint32_t)addr_bytes[3] << 24),
                    .command = ((uint32_t)cmd_bytes[0]) | ((uint32_t)cmd_bytes[1] << 8) |
                               ((uint32_t)cmd_bytes[2] << 16) | ((uint32_t)cmd_bytes[3] << 24),
                    .repeat = false,
                };
                cache_put_parsed(furi_string_get_cstr(cur_name), &msg);
            } else if(furi_string_cmp_str(sig_type, "raw") == 0) {
                uint32_t frequency = INFRARED_COMMON_CARRIER_FREQUENCY;
                float duty_cycle = INFRARED_COMMON_DUTY_CYCLE;
                uint32_t data_cnt = 0;

                if(!flipper_format_read_uint32(ff, "frequency", &frequency, 1)) break;
                if(!flipper_format_read_float(ff, "duty_cycle", &duty_cycle, 1)) break;
                if(!flipper_format_get_value_count(ff, "data", &data_cnt)) break;
                if(data_cnt == 0) continue;

                uint32_t* data = malloc(data_cnt * sizeof(uint32_t));
                if(!data) break;

                if(flipper_format_read_uint32(ff, "data", data, (uint16_t)data_cnt)) {
                    cache_put_raw(
                        furi_string_get_cstr(cur_name), data, data_cnt, frequency, duty_cycle);
                }
                free(data);
            }
        }
    } while(false);

    flipper_format_file_close(ff);
    flipper_format_free(ff);
    furi_string_free(proto_str);
    furi_string_free(sig_type);
    furi_string_free(cur_name);
    furi_string_free(header);
    furi_record_close(RECORD_STORAGE);
}

void ir_storage_set_path(const char* path) {
    if(!path || path[0] == '\0') return;
    strlcpy(active_ir_path, path, sizeof(active_ir_path));

    const char* slash = strrchr(active_ir_path, '/');
    const char* base = slash ? (slash + 1) : active_ir_path;
    strlcpy(active_ir_name, base, sizeof(active_ir_name));

    char* dot = strrchr(active_ir_name, '.');
    if(dot && strcmp(dot, ".ir") == 0) {
        *dot = '\0';
    }
    if(active_ir_name[0] == '\0') {
        strlcpy(active_ir_name, "Remote", sizeof(active_ir_name));
    } else if(strlen(active_ir_name) > 8) {
        active_ir_name[5] = '.';
        active_ir_name[6] = '.';
        active_ir_name[7] = '.';
        active_ir_name[8] = '\0';
    }

    ir_storage_reload_cache();
}

const char* ir_storage_get_name(void) {
    return active_ir_name;
}

static void ir_storage_remove_button(Storage* storage, const char* name) {
    if(!storage_file_exists(storage, active_ir_path)) return;

    FlipperFormat* ff_in = flipper_format_file_alloc(storage);
    FlipperFormat* ff_out = flipper_format_file_alloc(storage);
    FuriString* header = furi_string_alloc();
    FuriString* cur_name = furi_string_alloc();
    FuriString* sig_type = furi_string_alloc();
    FuriString* proto_str = furi_string_alloc();

    bool replaced = false;

    do {
        if(!flipper_format_file_open_existing(ff_in, active_ir_path)) break;
        if(!flipper_format_file_open_always(ff_out, IR_FILE_TMP)) break;

        uint32_t version = 0;
        if(!flipper_format_read_header(ff_in, header, &version)) break;
        if(furi_string_cmp_str(header, IR_FILE_HEADER) != 0 || version != IR_FILE_VERSION) break;
        if(!flipper_format_write_header_cstr(ff_out, IR_FILE_HEADER, IR_FILE_VERSION)) break;

        while(flipper_format_read_string(ff_in, "name", cur_name)) {
            if(!flipper_format_read_string(ff_in, "type", sig_type)) break;

            bool keep = (furi_string_cmp_str(cur_name, name) != 0);

            if(furi_string_cmp_str(sig_type, "parsed") == 0) {
                uint8_t addr_bytes[4] = {0};
                uint8_t cmd_bytes[4] = {0};

                if(!flipper_format_read_string(ff_in, "protocol", proto_str)) break;
                if(!flipper_format_read_hex(ff_in, "address", addr_bytes, 4)) break;
                if(!flipper_format_read_hex(ff_in, "command", cmd_bytes, 4)) break;

                if(keep) {
                    flipper_format_write_comment_cstr(ff_out, "");
                    flipper_format_write_string(ff_out, "name", cur_name);
                    flipper_format_write_string_cstr(ff_out, "type", "parsed");
                    flipper_format_write_string(ff_out, "protocol", proto_str);
                    flipper_format_write_hex(ff_out, "address", addr_bytes, 4);
                    flipper_format_write_hex(ff_out, "command", cmd_bytes, 4);
                }
            } else if(furi_string_cmp_str(sig_type, "raw") == 0) {
                uint32_t frequency = INFRARED_COMMON_CARRIER_FREQUENCY;
                float duty_cycle = INFRARED_COMMON_DUTY_CYCLE;
                uint32_t data_cnt = 0;

                if(!flipper_format_read_uint32(ff_in, "frequency", &frequency, 1)) break;
                if(!flipper_format_read_float(ff_in, "duty_cycle", &duty_cycle, 1)) break;
                if(!flipper_format_get_value_count(ff_in, "data", &data_cnt)) break;
                if(data_cnt == 0) break;

                uint32_t* data = malloc(data_cnt * sizeof(uint32_t));
                if(!data) break;

                bool ok = flipper_format_read_uint32(ff_in, "data", data, (uint16_t)data_cnt);
                if(ok && keep) {
                    flipper_format_write_comment_cstr(ff_out, "");
                    flipper_format_write_string(ff_out, "name", cur_name);
                    flipper_format_write_string_cstr(ff_out, "type", "raw");
                    flipper_format_write_uint32(ff_out, "frequency", &frequency, 1);
                    flipper_format_write_float(ff_out, "duty_cycle", &duty_cycle, 1);
                    flipper_format_write_uint32(ff_out, "data", data, (uint16_t)data_cnt);
                }
                free(data);
                if(!ok) break;
            }
        }

        replaced = true;
    } while(false);

    flipper_format_file_close(ff_in);
    flipper_format_file_close(ff_out);
    flipper_format_free(ff_in);
    flipper_format_free(ff_out);
    furi_string_free(proto_str);
    furi_string_free(sig_type);
    furi_string_free(cur_name);
    furi_string_free(header);

    if(replaced) {
        storage_common_remove(storage, active_ir_path);
        storage_common_rename(storage, IR_FILE_TMP, active_ir_path);
    } else {
        storage_common_remove(storage, IR_FILE_TMP);
    }
}

void ir_storage_ensure_file(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, SWEETIR_IR_DIR);

    if(!storage_file_exists(storage, active_ir_path)) {
        FlipperFormat* ff = flipper_format_file_alloc(storage);
        if(flipper_format_file_open_new(ff, active_ir_path)) {
            flipper_format_write_header_cstr(ff, IR_FILE_HEADER, IR_FILE_VERSION);
            flipper_format_file_close(ff);
        }
        flipper_format_free(ff);
    }

    furi_record_close(RECORD_STORAGE);
}

bool ir_storage_has_button(const char* name) {
    for(CachedSignal* sig = cache_head; sig; sig = sig->next) {
        if(strcmp(sig->name, name) == 0) return true;
    }
    return false;
}

bool ir_storage_send_button(const char* name) {
    for(CachedSignal* sig = cache_head; sig; sig = sig->next) {
        if(strcmp(sig->name, name) != 0) continue;

        if(!sig->is_raw) {
            size_t repeats = infrared_get_protocol_min_repeat_count(sig->message.protocol);
            if(repeats < 1) repeats = 1;
            infrared_send(&sig->message, (int)repeats);
        } else {
            infrared_send_raw_ext(
                sig->raw_timings, sig->raw_cnt, true, sig->raw_frequency, sig->raw_duty_cycle);
        }
        return true;
    }
    return false;
}

bool ir_storage_save_parsed(const char* name, const InfraredMessage* message) {
    if(!message || !infrared_is_protocol_valid(message->protocol)) return false;

    ir_storage_ensure_file();

    Storage* storage = furi_record_open(RECORD_STORAGE);
    ir_storage_remove_button(storage, name);
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    bool saved = false;

    do {
        if(!flipper_format_file_open_append(ff, active_ir_path)) break;

        uint8_t addr_bytes[4] = {
            (uint8_t)(message->address & 0xFF),
            (uint8_t)((message->address >> 8) & 0xFF),
            (uint8_t)((message->address >> 16) & 0xFF),
            (uint8_t)((message->address >> 24) & 0xFF),
        };
        uint8_t cmd_bytes[4] = {
            (uint8_t)(message->command & 0xFF),
            (uint8_t)((message->command >> 8) & 0xFF),
            (uint8_t)((message->command >> 16) & 0xFF),
            (uint8_t)((message->command >> 24) & 0xFF),
        };

        const char* proto_name = infrared_get_protocol_name(message->protocol);
        if(!proto_name) break;

        if(!flipper_format_write_comment_cstr(ff, "")) break;
        if(!flipper_format_write_string_cstr(ff, "name", name)) break;
        if(!flipper_format_write_string_cstr(ff, "type", "parsed")) break;
        if(!flipper_format_write_string_cstr(ff, "protocol", proto_name)) break;
        if(!flipper_format_write_hex(ff, "address", addr_bytes, 4)) break;
        if(!flipper_format_write_hex(ff, "command", cmd_bytes, 4)) break;

        saved = true;
    } while(false);

    flipper_format_file_close(ff);
    flipper_format_free(ff);
    furi_record_close(RECORD_STORAGE);

    if(saved) {
        cache_put_parsed(name, message);
    }

    return saved;
}

bool ir_storage_save_raw(const char* name, const uint32_t* timings, size_t timings_cnt) {
    if(!timings || timings_cnt == 0) return false;

    ir_storage_ensure_file();

    Storage* storage = furi_record_open(RECORD_STORAGE);
    ir_storage_remove_button(storage, name);
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    bool saved = false;

    uint32_t frequency = INFRARED_COMMON_CARRIER_FREQUENCY;
    float duty_cycle = INFRARED_COMMON_DUTY_CYCLE;

    do {
        if(!flipper_format_file_open_append(ff, active_ir_path)) break;

        if(!flipper_format_write_comment_cstr(ff, "")) break;
        if(!flipper_format_write_string_cstr(ff, "name", name)) break;
        if(!flipper_format_write_string_cstr(ff, "type", "raw")) break;
        if(!flipper_format_write_uint32(ff, "frequency", &frequency, 1)) break;
        if(!flipper_format_write_float(ff, "duty_cycle", &duty_cycle, 1)) break;
        if(!flipper_format_write_uint32(ff, "data", timings, (uint16_t)timings_cnt)) break;

        saved = true;
    } while(false);

    flipper_format_file_close(ff);
    flipper_format_free(ff);
    furi_record_close(RECORD_STORAGE);

    if(saved) {
        cache_put_raw(name, timings, timings_cnt, frequency, duty_cycle);
    }

    return saved;
}
