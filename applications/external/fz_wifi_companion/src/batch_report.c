#include "batch_report.h"
#include <stdio.h>
#include <string.h>

void fw_batch_report_init(FwBatchReport* r, Storage* s, FwSaveScratch* scratch) {
    fw_auto_report_init(r, s, scratch);
}
void fw_batch_report_close(FwBatchReport* r) {
    fw_auto_report_close(r);
}
bool fw_batch_report_open(FwBatchReport* r, const FwBatch* b) {
    if(storage_file_is_open(r->text) || storage_file_is_open(r->json)) return false;
    r->path[0] = r->json_path[0] = r->partial[0] = r->json_partial[0] = 0;
    if(!fw_store_directories(r->storage)) return false;
    FS_Error error = storage_common_mkdir(r->storage, FW_REPORTS);
    if(error != FSE_OK && error != FSE_EXIST) return false;
    if(!fw_utc_stamp(b->epoch, r->scratch->stamp)) strcpy(r->scratch->stamp, "utc-unset");
    bool found = false;
    for(unsigned suffix = 0; suffix <= 999999; ++suffix) {
        snprintf(
            r->path, sizeof(r->path), FW_REPORTS "/batch_%s_%u.txt", r->scratch->stamp, suffix);
        snprintf(
            r->json_path,
            sizeof(r->json_path),
            FW_REPORTS "/batch_%s_%u.jsonl",
            r->scratch->stamp,
            suffix);
        snprintf(r->partial, sizeof(r->partial), "%s.partial", r->path);
        snprintf(r->json_partial, sizeof(r->json_partial), "%s.partial", r->json_path);
        if(!storage_common_exists(r->storage, r->path) &&
           !storage_common_exists(r->storage, r->json_path) &&
           !storage_common_exists(r->storage, r->partial) &&
           !storage_common_exists(r->storage, r->json_partial)) {
            found = true;
            break;
        }
    }
    if(!found) {
        r->path[0] = r->json_path[0] = r->partial[0] = r->json_partial[0] = 0;
        return false;
    }
    if(!storage_file_open(r->text, r->partial, FSAM_WRITE, FSOM_CREATE_NEW) ||
       !storage_file_open(r->json, r->json_partial, FSAM_WRITE, FSOM_CREATE_NEW)) {
        fw_batch_report_close(r);
        r->path[0] = r->json_path[0] = r->partial[0] = r->json_partial[0] = 0;
        return false;
    }
    return true;
}
static bool write_text(File* file, const char* text) {
    size_t n = strlen(text);
    return storage_file_write(file, text, n) == n;
}
static void quote(const char* in, char* out, size_t size) {
    static const char hex[] = "0123456789abcdef";
    size_t n = 0;
    while(*in && n + 6 < size) {
        unsigned char c = (unsigned char)*in++;
        if(c < 32 || c >= 127 || c == '"' || c == '\\') {
            memcpy(out + n, "\\u00", 4);
            out[n + 4] = hex[c >> 4];
            out[n + 5] = hex[c & 15];
            n += 6;
        } else
            out[n++] = (char)c;
    }
    out[n] = 0;
}
static bool contents(FwBatchReport* r, const FwBatch* b, bool final) {
    quote(b->reason, r->scratch->reason, sizeof(r->scratch->reason));
    if(!fw_utc_stamp(b->epoch, r->scratch->stamp)) strcpy(r->scratch->stamp, "utc-unset");
    int n = snprintf(
        r->scratch->buffer,
        sizeof(r->scratch->buffer),
        "{\"schema\":1,\"kind\":\"batch\",\"final\":%s,\"status\":\"%s\",\"started_utc\":\"%s\","
        "\"elapsed_ms\":%lu,\"ap_limit_ms\":%lu,\"limit_ms\":%lu,\"selected\":%u,\"completed\":%u,"
        "\"reason\":\"%s\",\"aps\":[",
        final ? "true" : "false",
        fw_batch_phase_name(b->phase),
        r->scratch->stamp,
        (unsigned long)b->elapsed_ms,
        (unsigned long)b->ap_limit_ms,
        (unsigned long)b->limit_ms,
        b->count,
        b->completed,
        r->scratch->reason);
    if(n < 0 || (size_t)n >= sizeof(r->scratch->buffer) ||
       !write_text(r->json, r->scratch->buffer))
        return false;
    n = snprintf(
        r->scratch->buffer,
        sizeof(r->scratch->buffer),
        "%s: %s | UTC %s | finished %u/%u | elapsed %lu ms\nReason: %s\n",
        final ? "RESULT" : "CHECKPOINT",
        fw_batch_phase_name(b->phase),
        r->scratch->stamp,
        b->completed,
        b->count,
        (unsigned long)b->elapsed_ms,
        r->scratch->reason);
    if(n < 0 || (size_t)n >= sizeof(r->scratch->buffer) ||
       !write_text(r->text, r->scratch->buffer))
        return false;
    for(unsigned i = 0; i < b->count; ++i) {
        const FwBatchEntry* e = &b->entries[i];
        quote(e->ap.ssid, r->scratch->ssid, sizeof(r->scratch->ssid));
        n = snprintf(
            r->scratch->buffer,
            sizeof(r->scratch->buffer),
            "%s{\"ssid\":\"%s\",\"bssid\":\"%s\",\"channel\":%u,\"outcome\":\"%s\","
            "\"elapsed_ms\":%lu,\"clients\":%u,\"tried\":%u,\"saved\":%u,\"report\":\"%s\"}",
            i ? "," : "",
            r->scratch->ssid,
            e->ap.mac,
            e->ap.channel,
            fw_batch_outcome_name(e->outcome),
            (unsigned long)e->elapsed_ms,
            e->clients,
            e->tried,
            e->saved,
            e->report);
        if(n < 0 || (size_t)n >= sizeof(r->scratch->buffer) ||
           !write_text(r->json, r->scratch->buffer))
            return false;
        n = snprintf(
            r->scratch->buffer,
            sizeof(r->scratch->buffer),
            "%u. %s | %s ch%u | %s | clients %u/%u; PCAPs %u; elapsed %lu ms\n   report=%s\n",
            i + 1,
            r->scratch->ssid,
            e->ap.mac,
            e->ap.channel,
            fw_batch_outcome_label(e->outcome),
            e->tried,
            e->clients,
            e->saved,
            (unsigned long)e->elapsed_ms,
            e->report[0] ? e->report : "none");
        if(n < 0 || (size_t)n >= sizeof(r->scratch->buffer) ||
           !write_text(r->text, r->scratch->buffer))
            return false;
    }
    return write_text(r->json, "]}\n");
}
bool fw_batch_report_save(FwBatchReport* r, const FwBatch* b, bool final) {
    if(!storage_file_is_open(r->text) || !storage_file_is_open(r->json)) return false;
    bool ok = contents(r, b, final) && storage_file_sync(r->text) && storage_file_sync(r->json);
    if(final || !ok) {
        bool text_closed = storage_file_close(r->text);
        bool json_closed = storage_file_close(r->json);
        ok = ok && text_closed && json_closed;
        if(ok && final)
            ok = !storage_common_exists(r->storage, r->path) &&
                 !storage_common_exists(r->storage, r->json_path) &&
                 storage_common_rename(r->storage, r->json_partial, r->json_path) == FSE_OK &&
                 storage_common_rename(r->storage, r->partial, r->path) == FSE_OK;
    }
    return ok;
}
