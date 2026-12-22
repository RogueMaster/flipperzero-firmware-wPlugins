#include "auto_report.h"
#include <stdio.h>
#include <string.h>

void fw_auto_report_init(FwAutoReport* r, Storage* s, FwSaveScratch* scratch) {
    memset(r, 0, sizeof(*r));
    r->storage = s;
    r->scratch = scratch;
    r->text = storage_file_alloc(s);
    r->json = storage_file_alloc(s);
}
void fw_auto_report_close(FwAutoReport* r) {
    if(storage_file_is_open(r->text)) storage_file_close(r->text);
    if(storage_file_is_open(r->json)) storage_file_close(r->json);
}
bool fw_auto_report_open(FwAutoReport* r, const FwAuto* a) {
    if(storage_file_is_open(r->text) || storage_file_is_open(r->json)) return false;
    r->path[0] = r->json_path[0] = r->partial[0] = r->json_partial[0] = 0;
    if(!fw_store_directories(r->storage)) return false;
    FS_Error error = storage_common_mkdir(r->storage, FW_REPORTS);
    if(error != FSE_OK && error != FSE_EXIST) return false;
    bool found = false;
    for(unsigned suffix = 0; suffix <= 999999; ++suffix) {
        char name[FW_FILENAME_MAX + 1];
        if(!fw_capture_filename(name, a->ap.ssid, a->ap.mac, a->epoch, suffix)) return false;
        name[strlen(name) - 5] = 0;
        snprintf(r->path, sizeof(r->path), FW_REPORTS "/%s_auto.txt", name);
        snprintf(r->json_path, sizeof(r->json_path), FW_REPORTS "/%s_auto.jsonl", name);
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
        fw_auto_report_close(r);
        r->path[0] = r->json_path[0] = r->partial[0] = r->json_partial[0] = 0;
        return false;
    }
    return true;
}
static bool write_text(File* file, const char* text) {
    size_t n = strlen(text);
    return storage_file_write(file, text, n) == n;
}
/* Byte-preserving JSON strings: SSIDs and error text cannot inject JSON or lines. */
static void quote(const char* in, char* out, size_t capacity) {
    static const char digits[] = "0123456789abcdef";
    size_t used = 0;
    while(*in && used + 6 < capacity) {
        unsigned char c = (unsigned char)*in++;
        if(c < 32 || c >= 127 || c == '"' || c == '\\') {
            memcpy(out + used, "\\u00", 4);
            out[used + 4] = digits[c >> 4];
            out[used + 5] = digits[c & 15];
            used += 6;
        } else
            out[used++] = (char)c;
    }
    out[used] = 0;
}
static bool contents(FwAutoReport* r, const FwAuto* a, bool final) {
    char* buffer = r->scratch->buffer;
    char* ssid = r->scratch->ssid;
    char* reason = r->scratch->reason;
    char* stamp = r->scratch->stamp;
    quote(a->ap.ssid, ssid, sizeof(r->scratch->ssid));
    quote(a->reason, reason, sizeof(r->scratch->reason));
    if(!fw_utc_stamp(a->epoch, stamp)) strcpy(stamp, "utc-unset");
    int n = snprintf(
        buffer,
        sizeof(r->scratch->buffer),
        "{\"schema\":1,\"final\":%s,\"status\":\"%s\",\"ssid\":\"%s\","
        "\"bssid\":\"%s\",\"channel\":%u,\"started_utc\":\"%s\","
        "\"elapsed_ms\":%lu,\"watches\":%u,\"observed\":%u,\"overflow\":%lu,"
        "\"tried\":%u,\"saved\":%u,\"reason\":\"%s\",\"mic_verified\":false,\"clients\":[",
        final ? "true" : "false",
        fw_auto_phase_name(a->phase),
        ssid,
        a->ap.mac,
        a->ap.channel,
        stamp,
        (unsigned long)a->elapsed_ms,
        a->watches,
        a->count,
        (unsigned long)a->overflow,
        a->completed,
        a->saved,
        reason);
    if(n < 0 || (size_t)n >= sizeof(r->scratch->buffer) || !write_text(r->json, buffer))
        return false;
    for(unsigned i = 0; i < a->count; ++i) {
        const FwAutoClient* c = &a->clients[i];
        quote(c->reason, reason, sizeof(r->scratch->reason));
        n = snprintf(
            buffer,
            sizeof(r->scratch->buffer),
            "%s{\"mac\":\"%s\",\"rssi\":%d,\"rssi_known\":%s,\"tx\":%lu,\"rx\":%lu,"
            "\"age_ms\":%llu,\"outcome\":\"%s\",\"attempts\":%u,\"indicator_mask\":%u,"
            "\"validation\":\"%s\",\"saved\":%s,\"file\":\"%s%s\",\"packets\":%lu,"
            "\"bytes\":%lu,\"dropped\":%lu,\"reason\":\"%s\"}",
            i ? "," : "",
            c->client.mac,
            c->client.rssi,
            c->client.have_rssi ? "true" : "false",
            (unsigned long)c->client.tx,
            (unsigned long)c->client.rx,
            (unsigned long long)c->client.age_ms,
            fw_auto_outcome_name(c->outcome),
            c->attempts,
            c->mask,
            fw_validation_name(c->validation),
            c->saved ? "true" : "false",
            c->filename,
            c->filename[0] && !c->saved ? ".partial" : "",
            (unsigned long)c->packets,
            (unsigned long)c->bytes,
            (unsigned long)c->dropped,
            reason);
        if(n < 0 || (size_t)n >= sizeof(r->scratch->buffer) || !write_text(r->json, buffer))
            return false;
    }
    if(!write_text(r->json, "]}\n")) return false;
    n = snprintf(
        buffer,
        sizeof(r->scratch->buffer),
        "%s: %s | AP %s | %s | channel %u\n"
        "Started UTC: %s | elapsed %lu ms | watches %u | clients %u | overflow %lu\n"
        "Tried %u/%u | PCAPs saved %u | %s\n",
        final ? "RESULT" : "CHECKPOINT",
        fw_auto_phase_name(a->phase),
        ssid,
        a->ap.mac,
        a->ap.channel,
        stamp,
        (unsigned long)a->elapsed_ms,
        a->watches,
        a->count,
        (unsigned long)a->overflow,
        a->completed,
        a->count,
        a->saved,
        a->reason);
    if(n < 0 || (size_t)n >= sizeof(r->scratch->buffer) || !write_text(r->text, buffer))
        return false;
    if(final) {
        for(unsigned i = 0; i < a->count; ++i) {
            const FwAutoClient* c = &a->clients[i];
            n = snprintf(
                buffer,
                sizeof(r->scratch->buffer),
                "%u. %s: %s; attempts=%u M1=%u M2=%u M3=%u M4=%u validation=%s\n"
                "   file=%s%s packets=%lu bytes=%lu dropped=%lu reason=%s\n",
                i + 1,
                c->client.mac,
                fw_auto_outcome_name(c->outcome),
                c->attempts,
                (c->mask & 1) != 0,
                (c->mask & 2) != 0,
                (c->mask & 4) != 0,
                (c->mask & 8) != 0,
                fw_validation_name(c->validation),
                c->filename[0] ? c->filename : "none",
                c->filename[0] && !c->saved ? ".partial" : "",
                (unsigned long)c->packets,
                (unsigned long)c->bytes,
                (unsigned long)c->dropped,
                c->reason);
            if(n < 0 || (size_t)n >= sizeof(r->scratch->buffer) || !write_text(r->text, buffer))
                return false;
        }
        if(!write_text(
               r->text,
               "Validation is structural; MIC verification requires a candidate password.\n"))
            return false;
    }
    return true;
}
bool fw_auto_report_save(FwAutoReport* r, const FwAuto* a, bool final) {
    if(!storage_file_is_open(r->text) || !storage_file_is_open(r->json)) return false;
    bool ok = contents(r, a, final) && storage_file_sync(r->text) && storage_file_sync(r->json);
    if(final || !ok) {
        bool text_closed = storage_file_close(r->text);
        bool json_closed = storage_file_close(r->json);
        ok = ok && text_closed && json_closed;
        if(ok && final) {
            ok = !storage_common_exists(r->storage, r->path) &&
                 !storage_common_exists(r->storage, r->json_path) &&
                 storage_common_rename(r->storage, r->json_partial, r->json_path) == FSE_OK &&
                 storage_common_rename(r->storage, r->partial, r->path) == FSE_OK;
        }
    }
    return ok;
}
