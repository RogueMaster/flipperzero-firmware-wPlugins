#include "sdlog.h"
#include "radio.h"

#define LOG_PATH APP_DATA_PATH("packets.csv")

bool sdlog_packet(
    Storage* storage,
    const DateTime* now,
    int rssi,
    LoraStatus status,
    const LoraPacket* lora,
    const MeshPacket* mesh) {
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, LOG_PATH, FSAM_WRITE, FSOM_OPEN_APPEND);
    FuriString* s = furi_string_alloc();
    if(ok && storage_file_size(file) == 0) {
        furi_string_set_str(s, "time,rssi_dbm,result,type,hops,text,hex\n");
    }
    furi_string_cat_printf(
        s,
        "%04u-%02u-%02u %02u:%02u:%02u,%d,%s,",
        now->year,
        now->month,
        now->day,
        now->hour,
        now->minute,
        now->second,
        rssi,
        status == LoraOk     ? "ok" :
        status == LoraBadCrc ? "bad_crc" :
                               "not_decoded");
    if(mesh) {
        furi_string_cat_str(s, mesh_type_name(mesh->type));
        if(mesh->channel) furi_string_cat_printf(s, " %s", mesh->channel->name);
        furi_string_cat_printf(s, ",%u,\"", mesh->hops);
        /* text comes from strangers: do not let a spreadsheet run it as a formula */
        if(mesh->text[0] && strchr("=+-@", mesh->text[0])) furi_string_push_back(s, '\'');
        for(const char* c = mesh->text; *c; c++) {
            if(*c == '"') furi_string_push_back(s, '"');
            furi_string_push_back(s, *c);
        }
        furi_string_cat_str(s, "\",");
    } else {
        furi_string_cat_str(s, ",,,");
    }
    for(size_t i = 0; i < lora->len; i++)
        furi_string_cat_printf(s, "%02x", lora->data[i]);
    furi_string_push_back(s, '\n');
    size_t len = furi_string_size(s);
    ok = ok && storage_file_write(file, furi_string_get_cstr(s), len) == len;
    furi_string_free(s);
    storage_file_close(file);
    storage_file_free(file);
    return ok;
}

bool sdlog_capture(Storage* storage, const DateTime* now, const uint16_t* pulses, size_t count) {
    char path[64];
    snprintf(
        path,
        sizeof(path),
        APP_DATA_PATH("cap_%04u%02u%02u_%02u%02u%02u.sub"),
        now->year,
        now->month,
        now->day,
        now->hour,
        now->minute,
        now->second);

    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    FuriString* text = furi_string_alloc_printf(
        "Filetype: Flipper SubGhz RAW File\nVersion: 1\nFrequency: %lu\n"
        "Preset: FuriHalSubGhzPresetCustom\nProtocol: RAW\n",
        (uint32_t)RADIO_FREQUENCY_HZ);

    int32_t run = 0; /* signed duration of the current level */
    uint32_t values = 0;
    for(size_t i = 0; ok && i <= count; i++) {
        int32_t d = 0;
        if(i < count) {
            d = pulses[i] & PULSE_MAX;
            if(!(pulses[i] & PULSE_LEVEL)) d = -d;
        }
        if(i < count && (run == 0 || (run > 0) == (d > 0))) {
            run += d;
            continue;
        }
        if(run) {
            if(values % 256 == 0) furi_string_cat_str(text, values ? "\nRAW_Data:" : "RAW_Data:");
            furi_string_cat_printf(text, " %ld", run);
            values++;
        }
        run = d;
        if(furi_string_size(text) > 512 || i == count) {
            size_t len = furi_string_size(text);
            ok = storage_file_write(file, furi_string_get_cstr(text), len) == len;
            furi_string_reset(text);
        }
    }
    if(ok) ok = storage_file_write(file, "\n", 1) == 1;

    furi_string_free(text);
    storage_file_close(file);
    storage_file_free(file);
    return ok;
}
