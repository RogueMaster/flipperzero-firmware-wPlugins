#include "ir_storage.h"

#include <flipper_format/flipper_format.h>
#include <furi.h>
#include <infrared_transmit.h>
#include <storage/storage.h>
#include <stdlib.h>
#include <string.h>

#define IR_FILE_HEADER  "IR signals file"
#define IR_FILE_VERSION 1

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
static FuriMutex* cache_mutex = NULL;
static IrStorageNameFilter cache_filter = NULL;

static inline void cache_lock(void) {
    furi_check(cache_mutex);
    furi_check(furi_mutex_acquire(cache_mutex, FuriWaitForever) == FuriStatusOk);
}

static inline void cache_unlock(void) {
    furi_check(furi_mutex_release(cache_mutex) == FuriStatusOk);
}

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

static void cache_clear(void) {
    CachedSignal* cur = cache_head;
    while(cur) {
        CachedSignal* next = cur->next;
        free_cached_signal(cur);
        cur = next;
    }
    cache_head = NULL;
}

void ir_storage_init(IrStorageNameFilter filter) {
    furi_check(filter);
    cache_filter = filter;
    if(!cache_mutex) {
        cache_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    }
}

void ir_storage_free(void) {
    if(!cache_mutex) return;
    cache_lock();
    cache_clear();
    cache_unlock();
    furi_mutex_free(cache_mutex);
    cache_mutex = NULL;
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

/* Returns false if a leftover copy exists but could not be restored. */
bool ir_storage_recover(Storage* storage, const char* path) {
    FuriString* tmp_path = furi_string_alloc_printf("%s.tmp", path);
    const char* tmp = furi_string_get_cstr(tmp_path);
    bool ok = true;

    if(storage_file_exists(storage, tmp)) {
        if(storage_file_exists(storage, path)) {
            storage_common_remove(storage, tmp);
        } else {
            ok = storage_common_rename(storage, tmp, path) == FSE_OK;
        }
    }

    furi_string_free(tmp_path);
    return ok;
}

static void ir_storage_reload_cache(void) {
    cache_clear();

    Storage* storage = furi_record_open(RECORD_STORAGE);
    ir_storage_recover(storage, active_ir_path);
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
            /* Skip before reading the data: raw signals can be large. */
            if(!cache_filter(furi_string_get_cstr(cur_name))) continue;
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

    cache_lock();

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

    cache_unlock();
}

void ir_storage_get_name(char* out, size_t out_size) {
    if(!out || out_size == 0) return;
    cache_lock();
    strlcpy(out, active_ir_name, out_size);
    cache_unlock();
}

static bool ir_storage_write_signal(FlipperFormat* ff, const CachedSignal* sig) {
    if(!flipper_format_write_comment_cstr(ff, "")) return false;
    if(!flipper_format_write_string_cstr(ff, "name", sig->name)) return false;

    if(sig->is_raw) {
        return flipper_format_write_string_cstr(ff, "type", "raw") &&
               flipper_format_write_uint32(ff, "frequency", &sig->raw_frequency, 1) &&
               flipper_format_write_float(ff, "duty_cycle", &sig->raw_duty_cycle, 1) &&
               flipper_format_write_uint32(ff, "data", sig->raw_timings, (uint16_t)sig->raw_cnt);
    }

    const InfraredMessage* msg = &sig->message;
    const char* protocol = infrared_get_protocol_name(msg->protocol);
    return flipper_format_write_string_cstr(ff, "type", "parsed") &&
           flipper_format_write_string_cstr(ff, "protocol", protocol) &&
           flipper_format_write_hex(ff, "address", (const uint8_t*)&msg->address, 4) &&
           flipper_format_write_hex(ff, "command", (const uint8_t*)&msg->command, 4);
}

static bool ir_storage_copy_signal(
    FlipperFormat* ff_in,
    FlipperFormat* ff_out,
    FuriString* cur_name,
    FuriString* sig_type,
    FuriString* proto_str,
    bool keep) {
    if(!flipper_format_read_string(ff_in, "type", sig_type)) return false;

    if(furi_string_cmp_str(sig_type, "parsed") == 0) {
        uint8_t addr_bytes[4] = {0};
        uint8_t cmd_bytes[4] = {0};

        if(!flipper_format_read_string(ff_in, "protocol", proto_str)) return false;
        if(!flipper_format_read_hex(ff_in, "address", addr_bytes, 4)) return false;
        if(!flipper_format_read_hex(ff_in, "command", cmd_bytes, 4)) return false;
        if(!keep) return true;

        return flipper_format_write_comment_cstr(ff_out, "") &&
               flipper_format_write_string(ff_out, "name", cur_name) &&
               flipper_format_write_string_cstr(ff_out, "type", "parsed") &&
               flipper_format_write_string(ff_out, "protocol", proto_str) &&
               flipper_format_write_hex(ff_out, "address", addr_bytes, 4) &&
               flipper_format_write_hex(ff_out, "command", cmd_bytes, 4);
    }

    if(furi_string_cmp_str(sig_type, "raw") == 0) {
        uint32_t frequency = INFRARED_COMMON_CARRIER_FREQUENCY;
        float duty_cycle = INFRARED_COMMON_DUTY_CYCLE;
        uint32_t data_cnt = 0;

        if(!flipper_format_read_uint32(ff_in, "frequency", &frequency, 1)) return false;
        if(!flipper_format_read_float(ff_in, "duty_cycle", &duty_cycle, 1)) return false;
        if(!flipper_format_get_value_count(ff_in, "data", &data_cnt)) return false;
        if(data_cnt == 0 || data_cnt > UINT16_MAX) return false;

        uint32_t* data = malloc(data_cnt * sizeof(uint32_t));
        if(!data) return false;

        bool ok = flipper_format_read_uint32(ff_in, "data", data, (uint16_t)data_cnt);
        if(ok && keep) {
            ok = flipper_format_write_comment_cstr(ff_out, "") &&
                 flipper_format_write_string(ff_out, "name", cur_name) &&
                 flipper_format_write_string_cstr(ff_out, "type", "raw") &&
                 flipper_format_write_uint32(ff_out, "frequency", &frequency, 1) &&
                 flipper_format_write_float(ff_out, "duty_cycle", &duty_cycle, 1) &&
                 flipper_format_write_uint32(ff_out, "data", data, (uint16_t)data_cnt);
        }
        free(data);
        return ok;
    }
    return false;
}

static bool ir_storage_replace_signal(Storage* storage, const CachedSignal* sig) {
    if(!storage_file_exists(storage, active_ir_path)) return false;

    FuriString* tmp_path = furi_string_alloc_printf("%s.tmp", active_ir_path);
    const char* tmp = furi_string_get_cstr(tmp_path);
    FlipperFormat* ff_in = flipper_format_file_alloc(storage);
    FlipperFormat* ff_out = flipper_format_file_alloc(storage);
    FuriString* header = furi_string_alloc();
    FuriString* cur_name = furi_string_alloc();
    FuriString* sig_type = furi_string_alloc();
    FuriString* proto_str = furi_string_alloc();

    bool rewritten = false;

    do {
        if(!flipper_format_file_open_existing(ff_in, active_ir_path)) break;
        if(!flipper_format_file_open_always(ff_out, tmp)) break;

        uint32_t version = 0;
        if(!flipper_format_read_header(ff_in, header, &version)) break;
        if(furi_string_cmp_str(header, IR_FILE_HEADER) != 0 || version != IR_FILE_VERSION) break;
        if(!flipper_format_write_header_cstr(ff_out, IR_FILE_HEADER, IR_FILE_VERSION)) break;

        bool copy_ok = true;
        while(copy_ok && flipper_format_read_string(ff_in, "name", cur_name)) {
            bool keep = (furi_string_cmp_str(cur_name, sig->name) != 0);
            copy_ok = ir_storage_copy_signal(ff_in, ff_out, cur_name, sig_type, proto_str, keep);
        }

        rewritten = copy_ok && ir_storage_write_signal(ff_out, sig);
    } while(false);

    flipper_format_file_close(ff_in);
    bool closed_ok = flipper_format_file_close(ff_out);
    flipper_format_free(ff_in);
    flipper_format_free(ff_out);
    furi_string_free(proto_str);
    furi_string_free(sig_type);
    furi_string_free(cur_name);
    furi_string_free(header);

    bool ok = rewritten && closed_ok;
    if(!ok) {
        storage_common_remove(storage, tmp);
    } else {
        /* If the rename fails, the copy is kept for ir_storage_recover(). */
        ok = storage_common_remove(storage, active_ir_path) == FSE_OK &&
             storage_common_rename(storage, tmp, active_ir_path) == FSE_OK;
        if(!ok) FURI_LOG_E("SweetIR", "Failed to replace %s", active_ir_path);
    }

    furi_string_free(tmp_path);
    return ok;
}

void ir_storage_ensure_file(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, SWEETIR_IR_DIR);

    if(ir_storage_recover(storage, active_ir_path) &&
       !storage_file_exists(storage, active_ir_path)) {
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
    bool found = false;
    cache_lock();
    for(CachedSignal* sig = cache_head; sig; sig = sig->next) {
        if(strcmp(sig->name, name) == 0) {
            found = true;
            break;
        }
    }
    cache_unlock();
    return found;
}

bool ir_storage_send_button(const char* name) {
    bool sent = false;
    cache_lock();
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
        sent = true;
        break;
    }
    cache_unlock();
    return sent;
}

bool ir_storage_save_parsed(const char* name, const InfraredMessage* message) {
    if(!message || !infrared_is_protocol_valid(message->protocol)) return false;

    ir_storage_ensure_file();

    const CachedSignal sig = {.name = (char*)name, .message = *message};
    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool saved = ir_storage_replace_signal(storage, &sig);
    furi_record_close(RECORD_STORAGE);

    if(saved) {
        cache_lock();
        cache_put_parsed(name, message);
        cache_unlock();
    }

    return saved;
}

bool ir_storage_save_raw(const char* name, const uint32_t* timings, size_t timings_cnt) {
    if(!timings || timings_cnt == 0 || timings_cnt > UINT16_MAX) return false;

    ir_storage_ensure_file();

    uint32_t frequency = INFRARED_COMMON_CARRIER_FREQUENCY;
    float duty_cycle = INFRARED_COMMON_DUTY_CYCLE;

    const CachedSignal sig = {
        .name = (char*)name,
        .is_raw = true,
        .raw_timings = (uint32_t*)timings,
        .raw_cnt = timings_cnt,
        .raw_frequency = frequency,
        .raw_duty_cycle = duty_cycle,
    };
    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool saved = ir_storage_replace_signal(storage, &sig);
    furi_record_close(RECORD_STORAGE);

    if(saved) {
        cache_lock();
        cache_put_raw(name, timings, timings_cnt, frequency, duty_cycle);
        cache_unlock();
    }

    return saved;
}
