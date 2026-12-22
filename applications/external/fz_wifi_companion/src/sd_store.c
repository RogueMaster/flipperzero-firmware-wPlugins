#include "sd_store.h"
#include "version.h"
#include <stdio.h>
#include <string.h>

bool fw_store_directories(Storage* storage) {
    const char* paths[] = {"/ext/apps_data", FW_FOLDER, FW_CAPTURES, FW_LOGS};
    for(unsigned i = 0; i < 4; ++i) {
        FS_Error e = storage_common_mkdir(storage, paths[i]);
        if(e != FSE_OK && e != FSE_EXIST) return false;
    }
    return true;
}

void fw_store_init(FwStore* s, Storage* storage, FwSaveScratch* scratch) {
    memset(s, 0, sizeof(*s));
    s->storage = storage;
    s->scratch = scratch;
    s->file = storage_file_alloc(storage);
}

void fw_store_close(FwStore* s) {
    if(storage_file_is_open(s->file)) storage_file_close(s->file);
}

bool fw_store_create(File* file, const char* path) {
    if(storage_file_is_open(file)) return false;
    if(storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_NEW)) return true;
    /* On SDK 1.5.1 even a failed open can retain a backend handle. */
    if(storage_file_is_open(file)) storage_file_close(file);
    return false;
}

static void log_path(char path[FW_LOG_PATH_SIZE], unsigned index) {
    snprintf(path, FW_LOG_PATH_SIZE, FW_LOGS "/session_%06u.log", index);
}

bool fw_store_log_path(Storage* storage, char path[FW_LOG_PATH_SIZE]) {
    /* Most cards have a dense sequence starting at one. Find a free upper
     * bound by doubling, then narrow it without probing every existing log.
     * Gaps may be skipped. The caller still opens with FSOM_CREATE_NEW. */
    enum {
        Last = 999999
    };
    unsigned low = 0, high = 1;
    for(;;) {
        log_path(path, high);
        if(!storage_common_exists(storage, path)) break;
        if(high == Last) {
            /* A stray high number must not force a scan of the dense prefix.
             * Walk back over the occupied tail to find a free upper bound. */
            while(--high) {
                log_path(path, high);
                if(!storage_common_exists(storage, path)) break;
            }
            if(!high) return false;
            low = 0;
            break;
        }
        low = high;
        high = high > Last / 2 ? Last : high * 2;
    }
    while(high - low > 1) {
        unsigned mid = low + (high - low) / 2;
        log_path(path, mid);
        if(storage_common_exists(storage, path))
            low = mid;
        else
            high = mid;
    }
    log_path(path, high);
    return true;
}

static void paths(FwStore* s, const char* name) {
    snprintf(s->name, sizeof(s->name), "%s", name);
    snprintf(s->path, sizeof(s->path), FW_CAPTURES "/%s", name);
    snprintf(s->partial, sizeof(s->partial), "%s.partial", s->path);
    snprintf(s->metadata, sizeof(s->metadata), "%s.json", s->path);
    snprintf(s->metadata_partial, sizeof(s->metadata_partial), "%s.partial", s->metadata);
}

static void clear_paths(FwStore* s) {
    s->name[0] = s->path[0] = s->partial[0] = s->metadata[0] = s->metadata_partial[0] = 0;
}

static bool unused(FwStore* s) {
    const char* names[] = {s->path, s->partial, s->metadata, s->metadata_partial};
    for(unsigned i = 0; i < 4; ++i)
        if(storage_common_exists(s->storage, names[i])) return false;
    return true;
}

bool fw_store_open(FwStore* s, const char* name) {
    return fw_store_open_budget(s, name, 1);
}
bool fw_store_open_budget(FwStore* s, const char* name, unsigned attempts) {
    if(!attempts || attempts > 3) return false;
    if(storage_file_is_open(s->file)) return false;
    clear_paths(s);
    if(!fw_store_directories(s->storage)) return false;
    s->named_capture = s->automatic = false;
    s->pcapng = !name || !*name ||
                (strlen(name) >= 7 && !strcmp(name + strlen(name) - 7, ".pcapng"));
    s->file_bytes = 0;
    memset(&s->ng, 0, sizeof(s->ng));
    s->ssid[0] = s->bssid[0] = 0;
    s->epoch = 0;
    s->clock_source = FwClockElapsed;
    uint64_t total, free_space;
    if(storage_common_fs_info(s->storage, "/ext", &total, &free_space) != FSE_OK ||
       free_space < (uint64_t)attempts * FW_BYTE_LIMIT * (s->pcapng ? 2u : 1u) +
                        (s->pcapng ? 16384u : 4096u))
        return false;
    if(name && *name) {
        if(!fw_filename(name)) return false;
        paths(s, name);
        if(!unused(s)) {
            clear_paths(s);
            return false;
        }
    } else {
        bool found = false;
        for(unsigned i = 1; i <= 999999; ++i) {
            char generated[32];
            snprintf(
                generated, sizeof(generated), "capture_%06u.pcap%s", i, s->pcapng ? "ng" : "");
            paths(s, generated);
            if(unused(s)) {
                found = true;
                break;
            }
        }
        if(!found) {
            clear_paths(s);
            return false;
        }
    }
    if(!fw_store_create(s->file, s->partial)) {
        clear_paths(s);
        return false;
    }
    return true;
}

static bool
    automatic_paths(FwStore* s, const char* ssid, const char* bssid, uint32_t epoch, bool pcapng) {
    for(unsigned suffix = 0; suffix <= 999999; ++suffix) {
        char name[FW_FILENAME_MAX + 1];
        if(!fw_capture_filename(name, ssid, bssid, epoch, suffix)) return false;
        if(pcapng) {
            if(strlen(name) + 2 > FW_FILENAME_MAX) return false;
            memcpy(name + strlen(name), "ng", 3);
        }
        paths(s, name);
        if(unused(s)) return true;
    }
    return false;
}

bool fw_store_open_capture(
    FwStore* s,
    const char* name,
    unsigned attempts,
    const char* ssid,
    const char* bssid,
    uint32_t epoch,
    FwClockSource clock_source) {
    if(storage_file_is_open(s->file) || epoch > FW_EPOCH_MAX ||
       (epoch == 0) != (clock_source == FwClockElapsed) ||
       (clock_source != FwClockElapsed && clock_source != FwClockSupplied &&
        clock_source != FwClockVilnius))
        return false;
    bool automatic = !name || !*name;
    char generated[FW_FILENAME_MAX + 1];
    if(automatic) {
        if(!automatic_paths(s, ssid, bssid, epoch, true)) {
            clear_paths(s);
            return false;
        }
        strcpy(generated, s->name);
        name = generated;
    }
    if(!fw_store_open_budget(s, name, attempts)) {
        clear_paths(s);
        return false;
    }
    s->named_capture = true;
    s->automatic = automatic;
    s->epoch = epoch;
    s->clock_source = clock_source;
    snprintf(s->ssid, sizeof(s->ssid), "%.32s", ssid ? ssid : "");
    if(bssid && fw_mac(bssid)) snprintf(s->bssid, sizeof(s->bssid), "%s", bssid);
    return true;
}

static bool raw_write(void* ctx, const uint8_t* data, size_t size) {
    FwStore* s = ctx;
    if(size > UINT32_MAX - s->file_bytes || storage_file_write(s->file, data, size) != size)
        return false;
    s->file_bytes += (uint32_t)size;
    return true;
}
bool fw_store_write(FwStore* s, const uint8_t* data, size_t size) {
    if(!s->pcapng) return raw_write(s, data, size) && storage_file_sync(s->file);
    FwNg next = s->ng;
    if(!fw_ng_chunk(&next, data, size, raw_write, s) || !storage_file_sync(s->file)) return false;
    s->ng = next;
    return true;
}
static bool embed_metadata(FwStore* s) {
    File* metadata = storage_file_alloc(s->storage);
    bool ok = storage_file_open(metadata, s->metadata_partial, FSAM_READ, FSOM_OPEN_EXISTING);
    if(ok) {
        uint64_t remaining = storage_file_size(metadata);
        FwNgSummary summary;
        ok = remaining <= 16000 &&
             fw_ng_summary_begin(&s->ng, (size_t)remaining, &summary, raw_write, s);
        uint8_t bytes[256];
        while(ok && remaining) {
            size_t n = remaining < sizeof(bytes) ? (size_t)remaining : sizeof(bytes);
            ok = storage_file_read(metadata, bytes, n) == n && raw_write(s, bytes, n);
            remaining -= n;
        }
        if(ok)
            ok = fw_ng_summary_end(&summary, raw_write, s) &&
                 storage_file_size(s->file) == s->file_bytes && storage_file_sync(s->file);
        if(!storage_file_close(metadata)) ok = false;
    }
    storage_file_free(metadata);
    if(!storage_file_close(s->file)) ok = false;
    if(ok) ok = storage_common_remove(s->storage, s->metadata_partial) == FSE_OK;
    return ok;
}

bool fw_store_finish(FwStore* s, const FwCaptureInfo* info) {
    if(s->named_capture && s->epoch != info->epoch) return false;
    if(s->pcapng) {
        if(!s->ng.started || s->ng.remaining || s->ng.source_bytes != info->bytes ||
           s->ng.records != info->records)
            return false;
    } else if(storage_file_size(s->file) != info->bytes)
        return false;
    if(storage_file_size(s->file) != s->file_bytes || !storage_file_sync(s->file)) return false;
    if(!s->pcapng && !storage_file_close(s->file)) return false;
    /* Terminal-only captures learn the target during recorder preflight. Keep
     * the original partial path; publish under its BSSID if no AP was known. */
    if(s->automatic && !s->bssid[0] && !s->ssid[0] && fw_mac(info->bssid)) {
        char partial[sizeof(s->partial)];
        strcpy(partial, s->partial);
        bool found = automatic_paths(s, NULL, info->bssid, s->epoch, s->pcapng);
        strcpy(s->partial, partial);
        if(!found) return false;
        strcpy(s->bssid, info->bssid);
    }
    if(storage_common_exists(s->storage, s->path) ||
       storage_common_exists(s->storage, s->metadata))
        return false;
    char* json = s->scratch->buffer;
    int count = snprintf(
        json,
        sizeof(s->scratch->buffer),
        "{\n  \"schema_version\": 3,\n  \"recorder\": \"fz-wifi-companion/" FW_VERSION "\",\n"
        "  \"format\": \"pcap-radiotap\",\n  \"bssid\": \"%s\",\n  \"channel\": %u,\n"
        "  \"epoch\": %lu,\n  \"timestamp_anchor\": \"%s\",\n"
        "  \"capture_id\": %lu,\n  \"records\": %lu,\n  \"bytes\": %lu,\n"
        "  \"dropped\": %lu,\n  \"reason\": \"%s\",\n  \"eapol_observed\": %lu,\n"
        "  \"messages_observed\": [%lu, %lu, %lu, %lu],\n"
        "  \"traffic_attempt\": %lu, \"traffic_limit\": %lu,\n"
        "  \"deauth_requested\": %s, \"indicator_source\": \"%s\",\n"
        "  \"indicator_client\": \"%s\", \"indicator_mask\": %u,\n"
        "  \"ssid_source\": \"captured_management_frames\",\n"
        "  \"exchange_validation\": \"%s\",\n",
        info->bssid,
        info->channel,
        (unsigned long)info->epoch,
        s->named_capture ? fw_clock_source_name(s->clock_source) :
        info->epoch      ? "user_supplied" :
                           "elapsed_only",
        (unsigned long)info->id,
        (unsigned long)info->records,
        (unsigned long)info->bytes,
        (unsigned long)info->dropped,
        info->reason,
        (unsigned long)info->eapol,
        (unsigned long)info->messages[0],
        (unsigned long)info->messages[1],
        (unsigned long)info->messages[2],
        (unsigned long)info->messages[3],
        (unsigned long)info->traffic_attempt,
        (unsigned long)info->traffic_limit,
        info->deauth_requested ? "true" : "false",
        info->traffic_attempt ? "sd_packets" : "not_tracked",
        info->indicator_client[0] ? info->indicator_client : "none",
        info->indicator_mask,
        fw_validation_name(info->validation.state));
    if(count < 0 || (size_t)count >= sizeof(s->scratch->buffer)) return false;
    File* metadata = storage_file_alloc(s->storage);
    bool ok = storage_file_open(metadata, s->metadata_partial, FSAM_WRITE, FSOM_CREATE_NEW);
    if(ok) {
        ok = storage_file_write(metadata, json, (size_t)count) == (size_t)count &&
             storage_file_sync(metadata);
        if(ok) {
            const FwSecurityProfile* profile = &info->validation.profile;
            if(info->validation.state == FwValidationPair && profile->akm == 2) {
                char management[24] = "null";
                if(profile->management_present)
                    snprintf(
                        management,
                        sizeof(management),
                        "[%u,%u,%u,%u]",
                        profile->management[0],
                        profile->management[1],
                        profile->management[2],
                        profile->management[3]);
                count = snprintf(
                    json,
                    sizeof(s->scratch->buffer),
                    "  \"security_profile\": {\"protocol\": \"RSN\", \"akm\": \"PSK\", "
                    "\"pairwise_cipher\": \"%s\", \"group_cipher\": \"%s\", "
                    "\"descriptor_type\": %u, \"descriptor_version\": %u, "
                    "\"client_pmf\": \"%s\", \"group_management_cipher\": %s},\n",
                    fw_cipher_name(profile->pairwise),
                    fw_cipher_name(profile->group),
                    profile->descriptor_type,
                    profile->descriptor_version,
                    profile->pmf == 3 ? "required" :
                    profile->pmf == 2 ? "capable" :
                                        "disabled",
                    management);
            } else {
                count =
                    snprintf(json, sizeof(s->scratch->buffer), "  \"security_profile\": null,\n");
            }
            ok = count > 0 && (size_t)count < sizeof(s->scratch->buffer) &&
                 storage_file_write(metadata, json, (size_t)count) == (size_t)count;
        }
        if(ok) {
            char ssid_hex[65] = {0};
            for(unsigned i = 0; i < 32 && s->ssid[i]; ++i)
                snprintf(ssid_hex + 2 * i, 3, "%02x", (unsigned char)s->ssid[i]);
            char stamp[FW_UTC_STAMP_SIZE], utc_json[FW_UTC_STAMP_SIZE + 2] = "null";
            if(fw_utc_stamp(info->epoch, stamp))
                snprintf(utc_json, sizeof(utc_json), "\"%s\"", stamp);
            count = snprintf(
                json,
                sizeof(s->scratch->buffer),
                "  \"selected_ssid_hex\": \"%s\", \"selected_ssid_source\": %s,\n"
                "  \"filename\": \"%s\", \"capture_started_utc\": %s,\n"
                "  \"clock_timezone\": %s,\n"
                "  \"mic_verified\": false, \"pair_attempt\": %u, \"m2_record\": %lu, "
                "\"peer_record\": %lu,\n"
                "  \"peer_message\": %u, \"timestamp_alignment\": \"%s\",\n  \"attempts\": [",
                ssid_hex,
                s->ssid[0] ? "\"menu_scan\"" : "null",
                s->name,
                utc_json,
                s->named_capture && s->clock_source == FwClockVilnius ? "\"Europe/Vilnius\"" :
                                                                        "null",
                info->validation.attempt,
                (unsigned long)info->validation.m2_record,
                (unsigned long)info->validation.peer_record,
                info->validation.peer_message,
                info->traffic_attempt ? "flipper_capture_start_ms" : "board_elapsed");
            ok = count > 0 && (size_t)count < sizeof(s->scratch->buffer) &&
                 storage_file_write(metadata, json, (size_t)count) == (size_t)count;
        }
        if(info->traffic_attempt > 3) ok = false;
        for(unsigned i = 0; ok && i < info->traffic_attempt; ++i) {
            const FwAttemptInfo* a = &info->attempts[i];
            count = snprintf(
                json,
                sizeof(s->scratch->buffer),
                "%s{\"id\": %lu, \"offset_ms\": %lu, \"records\": %lu, \"bytes\": %lu, "
                "\"dropped\": %lu, \"reason\": \"%s\", \"deauth_requested\": %s}",
                i ? ", " : "",
                (unsigned long)a->id,
                (unsigned long)a->offset_ms,
                (unsigned long)a->records,
                (unsigned long)a->bytes,
                (unsigned long)a->dropped,
                a->reason,
                a->deauth_requested ? "true" : "false");
            ok = count > 0 && (size_t)count < sizeof(s->scratch->buffer) &&
                 storage_file_write(metadata, json, (size_t)count) == (size_t)count;
        }
        if(ok) ok = storage_file_write(metadata, "]\n}\n", 4) == 4 && storage_file_sync(metadata);
        if(!storage_file_close(metadata)) ok = false;
    }
    storage_file_free(metadata);
    if(!ok) return false;
    if(s->pcapng) {
        if(!embed_metadata(s)) return false;
    } else if(storage_common_rename(s->storage, s->metadata_partial, s->metadata) != FSE_OK)
        return false;
    /* Publish capture last. FAT is not transactional: errors retain diagnostic files. */
    return storage_common_rename(s->storage, s->partial, s->path) == FSE_OK;
}
