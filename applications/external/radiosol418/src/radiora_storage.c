// SPDX-License-Identifier: AGPL-3.0-only
// Copyright © 2026 Jmaxxz

#include "radiora_protocol.h"

#include <furi.h>
#include <storage/storage.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool radiora_save_sub_file(const char* filepath, const RadioRaTimingBuf* buf, uint32_t freq_hz) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, "/ext/subghz");
    storage_simply_mkdir(storage, RADIORA_SUB_DIR);

    File* file = storage_file_alloc(storage);
    char* line = malloc(512);
    bool ok = (line != NULL) && storage_file_open(file, filepath, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    if(ok) {
        int len = snprintf(
            line,
            512,
            "Filetype: Flipper SubGhz RAW File\n"
            "Version: 1\n"
            "Frequency: %lu\n"
            "Preset: FuriHalSubGhzPresetCustom\n"
            "Custom_preset_module: CC1101\n"
            "Custom_preset_data: %s\n"
            "Protocol: RAW\n",
            (unsigned long)freq_hz,
            radiora_cc1101_preset_hex);
        if(len > 0) {
            ok = (storage_file_write(file, line, (size_t)len) == (size_t)len);
        }

        const size_t chunk = 32;
        for(size_t i = 0; ok && i < buf->count; i += chunk) {
            size_t pos = 0;
            pos += (size_t)snprintf(line + pos, 512 - pos, "RAW_Data:");
            size_t end = (i + chunk < buf->count) ? (i + chunk) : buf->count;
            for(size_t j = i; j < end; j++) {
                pos += (size_t)snprintf(line + pos, 512 - pos, " %ld", (long)buf->timings[j]);
            }
            pos += (size_t)snprintf(line + pos, 512 - pos, "\n");
            ok = (storage_file_write(file, line, pos) == pos);
        }
        storage_file_close(file);
    }

    free(line);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

void radiora_settings_defaults(RadioRaSettings* s) {
    memset(s, 0, sizeof(*s));
    s->header[0] = 0x19u;
}

bool radiora_settings_load(RadioRaSettings* s) {
    radiora_settings_defaults(s);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool ok = false;
    if(storage_file_open(file, RADIORA_SETTINGS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[160];
        size_t n = storage_file_read(file, buf, sizeof(buf) - 1u);
        buf[n] = '\0';
        storage_file_close(file);

        unsigned int h0, h1, h2, p0, p1, p2, p3, p4, freq, seq;
        int consumed = 0;
        if(sscanf(
               buf,
               "version=2\nheader=%2X%2X%2X\npayload=%2X%2X%2X%2X%2X\nfreq=%u\nseq=%u\n%n",
               &h0,
               &h1,
               &h2,
               &p0,
               &p1,
               &p2,
               &p3,
               &p4,
               &freq,
               &seq,
               &consumed) == 10 &&
           consumed == (int)n && h0 <= 0xFFu && h1 <= 0xFFu && h2 <= 0xFFu && p0 <= 0xFFu &&
           p1 <= 0xFFu && p2 <= 0xFFu && p3 <= 0xFFu && p4 <= 0xFFu && (h0 & 0x0Fu) == 9u &&
           freq < 3u && seq <= 1u && (!seq || h0 == 0x19u)) {
            s->header[0] = (uint8_t)h0;
            s->header[1] = (uint8_t)h1;
            s->header[2] = (uint8_t)h2;
            s->payload[0] = (uint8_t)p0;
            s->payload[1] = (uint8_t)p1;
            s->payload[2] = (uint8_t)p2;
            s->payload[3] = (uint8_t)p3;
            s->payload[4] = (uint8_t)p4;
            s->freq_idx = (uint8_t)freq;
            s->observed_sequence = seq != 0u;
            ok = true;
        } else {
            FURI_LOG_E("RadioRA", "Legacy/invalid settings; learn a packet again");
        }
    } else if(storage_file_get_error(file) != FSE_NOT_EXIST) {
        FURI_LOG_E("RadioRA", "Cannot read settings");
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

bool radiora_settings_save(const RadioRaSettings* s) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, RADIORA_SETTINGS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    if(!ok) {
        storage_simply_mkdir(storage, "/ext/apps_data");
        storage_simply_mkdir(storage, RADIORA_DATA_DIR);
        ok = storage_file_open(file, RADIORA_SETTINGS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    }
    if(ok) {
        char buf[160];
        int len = snprintf(
            buf,
            sizeof(buf),
            "version=2\nheader=%02X%02X%02X\npayload=%02X%02X%02X%02X%02X\nfreq=%u\nseq=%u\n",
            (unsigned)s->header[0],
            (unsigned)s->header[1],
            (unsigned)s->header[2],
            (unsigned)s->payload[0],
            (unsigned)s->payload[1],
            (unsigned)s->payload[2],
            (unsigned)s->payload[3],
            (unsigned)s->payload[4],
            (unsigned)s->freq_idx,
            s->observed_sequence ? 1u : 0u);
        ok = len > 0 && (size_t)len < sizeof(buf);
        if(ok) {
            ok = (storage_file_write(file, buf, (size_t)len) == (size_t)len);
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    if(!ok) {
        FURI_LOG_E("RadioRA", "Cannot save settings");
    }
    return ok;
}

bool radiora_devices_load(RadioRaDeviceList* list) {
    memset(list, 0, sizeof(*list));
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool ok = false;
    if(storage_file_open(file, RADIORA_DEVICES_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const size_t cap = 2048u;
        char* buf = malloc(cap);
        if(buf) {
            size_t n = storage_file_read(file, buf, cap - 1u);
            buf[n] = '\0';
            char* p = buf;
            if(strncmp(p, "version=1\n", 10) == 0) {
                p += 10;
                ok = true;
                while(*p != '\0' && list->count < RADIORA_MAX_DEVICES) {
                    char* nl = strchr(p, '\n');
                    if(nl) *nl = '\0';
                    RadioRaDevice dev = {0};
                    unsigned int house = 0, addr = 0, b0 = 0, b1 = 0, b2 = 0, b3 = 0;
                    int pos = 0;
                    if(sscanf(p, "H,%2X,%n", &house, &pos) == 1 && pos > 0) {
                        radiora_house_set_name(list, (uint8_t)house, p + pos);
                    } else if(sscanf(p, "D,%2X,%2X,%n", &house, &addr, &pos) == 2 && pos > 0) {
                        dev.is_btn = false;
                        dev.is_switch = false;
                        dev.house = (uint8_t)house;
                        dev.addr = (uint8_t)addr;
                        radiora_sanitize_device_name(p + pos, dev.name);
                        radiora_devices_upsert(list, &dev);
                    } else if(sscanf(p, "S,%2X,%2X,%n", &house, &addr, &pos) == 2 && pos > 0) {
                        dev.is_btn = false;
                        dev.is_switch = true;
                        dev.house = (uint8_t)house;
                        dev.addr = (uint8_t)addr;
                        radiora_sanitize_device_name(p + pos, dev.name);
                        radiora_devices_upsert(list, &dev);
                    } else if(sscanf(p, "M,%2X,%2X,%n", &house, &addr, &pos) == 2 && pos > 0) {
                        dev.is_master = true;
                        dev.house = (uint8_t)house;
                        dev.addr = (uint8_t)addr;
                        radiora_sanitize_device_name(p + pos, dev.name);
                        radiora_devices_upsert(list, &dev);
                    } else if(sscanf(p, "R,%2X,%2X,%n", &house, &addr, &pos) == 2 && pos > 0) {
                        dev.is_repeater = true;
                        dev.house = (uint8_t)house;
                        dev.addr = (uint8_t)addr;
                        radiora_sanitize_device_name(p + pos, dev.name);
                        radiora_devices_upsert(list, &dev);
                    } else if(
                        sscanf(
                            p,
                            "B,%2X,%2X,%2X%2X%2X%2X,%n",
                            &house,
                            &addr,
                            &b0,
                            &b1,
                            &b2,
                            &b3,
                            &pos) == 6 &&
                        pos > 0) {
                        dev.is_btn = true;
                        dev.house = (uint8_t)house;
                        dev.addr = (uint8_t)addr;
                        dev.btn_pay[0] = (uint8_t)b0;
                        dev.btn_pay[1] = (uint8_t)b1;
                        dev.btn_pay[2] = (uint8_t)b2;
                        dev.btn_pay[3] = (uint8_t)b3;
                        radiora_sanitize_device_name(p + pos, dev.name);
                        radiora_devices_upsert(list, &dev);
                    }
                    if(!nl) break;
                    p = nl + 1;
                }
            }
            free(buf);
        }
        storage_file_close(file);
    } else if(storage_file_get_error(file) != FSE_NOT_EXIST) {
        FURI_LOG_E("RadioRA", "Cannot read saved devices");
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

bool radiora_devices_save(const RadioRaDeviceList* list) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, RADIORA_DEVICES_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    if(!ok) {
        storage_simply_mkdir(storage, "/ext/apps_data");
        storage_simply_mkdir(storage, RADIORA_DATA_DIR);
        ok = storage_file_open(file, RADIORA_DEVICES_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    }
    if(ok) {
        const size_t cap = 2048u;
        char* buf = malloc(cap);
        if(buf) {
            size_t pos = (size_t)snprintf(buf, cap, "version=1\n");
            for(uint8_t i = 0; i < list->house_count && pos + 48u < cap; i++) {
                const RadioRaHouse* h = &list->houses[i];
                char clean[RADIORA_DEVICE_NAME_MAX];
                radiora_sanitize_device_name(h->name, clean);
                if(clean[0] != '\0') {
                    int w =
                        snprintf(buf + pos, cap - pos, "H,%02X,%s\n", (unsigned)h->house, clean);
                    if(w > 0 && pos + (size_t)w < cap) pos += (size_t)w;
                }
            }
            for(uint8_t i = 0; i < list->count && pos + 64u < cap; i++) {
                const RadioRaDevice* d = &list->items[i];
                char clean[RADIORA_DEVICE_NAME_MAX];
                radiora_sanitize_device_name(d->name, clean);
                int w = 0;
                if(d->is_repeater) {
                    w = snprintf(
                        buf + pos,
                        cap - pos,
                        "R,%02X,%02X,%s\n",
                        (unsigned)d->house,
                        (unsigned)d->addr,
                        clean);
                } else if(d->is_master) {
                    w = snprintf(
                        buf + pos,
                        cap - pos,
                        "M,%02X,%02X,%s\n",
                        (unsigned)d->house,
                        (unsigned)d->addr,
                        clean);
                } else if(d->is_btn) {
                    w = snprintf(
                        buf + pos,
                        cap - pos,
                        "B,%02X,%02X,%02X%02X%02X%02X,%s\n",
                        (unsigned)d->house,
                        (unsigned)d->addr,
                        (unsigned)d->btn_pay[0],
                        (unsigned)d->btn_pay[1],
                        (unsigned)d->btn_pay[2],
                        (unsigned)d->btn_pay[3],
                        clean);
                } else {
                    w = snprintf(
                        buf + pos,
                        cap - pos,
                        "%c,%02X,%02X,%s\n",
                        d->is_switch ? 'S' : 'D',
                        (unsigned)d->house,
                        (unsigned)d->addr,
                        clean);
                }
                if(w > 0 && pos + (size_t)w < cap) pos += (size_t)w;
            }
            ok = (storage_file_write(file, buf, pos) == pos);
            free(buf);
        } else {
            ok = false;
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    if(!ok) FURI_LOG_E("RadioRA", "Cannot save devices");
    return ok;
}

void radiora_sanitize_filename(const char* name, char* out, size_t out_size) {
    if(out_size == 0u) return;
    size_t j = 0u;
    bool prev_sep = true;
    for(size_t i = 0u; name && name[i] != '\0' && j + 1u < out_size; i++) {
        unsigned char c = (unsigned char)name[i];
        bool ok_char = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                       (c >= '0' && c <= '9') || c == '-';
        if(ok_char) {
            out[j++] = (char)c;
            prev_sep = false;
        } else if(!prev_sep) {
            out[j++] = '_';
            prev_sep = true;
        }
    }
    while(j > 0u && out[j - 1u] == '_')
        j--;
    if(j == 0u) {
        snprintf(out, out_size, "unnamed");
    } else {
        out[j] = '\0';
    }
}

static uint32_t export_master_files_per_device(RadioRaExportMastersMode mode) {
    if(mode == RadioRaExportMastersOnOff) return 30u;
    if(mode == RadioRaExportMastersLeds) return 60u;
    if(mode == RadioRaExportMastersFull) return 90u;
    return 0u;
}

uint32_t radiora_export_sub_tree_count(
    const RadioRaDeviceList* devices,
    size_t dim_pct_count,
    RadioRaExportMastersMode masters_mode) {
    if(!devices) return 0u;
    uint8_t houses[RADIORA_MAX_HOUSES];
    uint32_t total =
        (uint32_t)radiora_devices_list_houses(devices, houses, RADIORA_MAX_HOUSES) * 2u;
    uint32_t per_master = export_master_files_per_device(masters_mode);
    for(uint8_t i = 0u; i < devices->count; i++) {
        const RadioRaDevice* d = &devices->items[i];
        if(d->is_repeater) continue;
        if(d->is_master) {
            total += per_master;
            continue;
        }
        total += 2u; // on.sub + off.sub
        if(!d->is_btn && !d->is_switch) total += (uint32_t)dim_pct_count;
    }
    return total;
}

static bool export_sub_single(
    const char* path,
    const uint8_t hdr[3],
    const uint8_t pay[5],
    uint32_t freq_hz,
    RadioRaTimingBuf* buf,
    uint32_t* count,
    uint32_t total,
    RadioRaExportProgressCb progress_cb,
    void* progress_ctx) {
    RadioRaPacket p = {.len = 10u, .pkt_type = (uint8_t)(hdr[0] >> 4), .checksum_ok = true};
    radiora_build_packet(p.bytes, hdr, pay);
    if(!radiora_encode_packet(buf, &p)) return false;
    if(!radiora_save_sub_file(path, buf, freq_hz)) return false;
    if(count) {
        (*count)++;
        if(progress_cb) progress_cb(*count, total, progress_ctx);
    }
    return true;
}

static bool export_sub_cmd(
    const char* path,
    const uint8_t hdr[3],
    const uint8_t pay[5],
    uint32_t freq_hz,
    RadioRaTimingBuf* buf,
    uint32_t* count,
    uint32_t total,
    RadioRaExportProgressCb progress_cb,
    void* progress_ctx) {
    if(!radiora_encode_observed_sequence(buf, hdr, pay)) return false;
    if(!radiora_save_sub_file(path, buf, freq_hz)) return false;
    if(count) {
        (*count)++;
        if(progress_cb) progress_cb(*count, total, progress_ctx);
    }
    return true;
}

bool radiora_export_sub_tree(
    const RadioRaDeviceList* devices,
    const uint8_t* dim_pcts,
    size_t dim_pct_count,
    RadioRaExportMastersMode masters_mode,
    uint32_t freq_hz,
    RadioRaTimingBuf* scratch_buf,
    uint32_t* files_written,
    RadioRaExportProgressCb progress_cb,
    void* progress_ctx) {
    if(files_written) *files_written = 0u;
    if(!devices || !scratch_buf) return false;

    uint8_t houses[RADIORA_MAX_HOUSES];
    uint8_t house_count = radiora_devices_list_houses(devices, houses, RADIORA_MAX_HOUSES);
    if(house_count == 0u) return false;

    uint32_t total =
        radiora_export_sub_tree_count(devices, dim_pcts ? dim_pct_count : 0u, masters_mode);
    if(progress_cb) progress_cb(0u, total, progress_ctx);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, "/ext/subghz");
    storage_simply_mkdir(storage, RADIORA_SUB_DIR);
    storage_simply_remove_recursive(storage, RADIORA_SUB_GEN_DIR);
    bool ok = storage_simply_mkdir(storage, RADIORA_SUB_GEN_DIR);

    char(*used_houses)[32] = calloc(RADIORA_MAX_HOUSES, 32u);
    char(*used_devs)[32] = calloc(RADIORA_MAX_DEVICES, 32u);
    char* path = malloc(160u);
    if(!used_houses || !used_devs || !path) ok = false;

    for(uint8_t hi = 0u; ok && hi < house_count; hi++) {
        uint8_t h = houses[hi];
        char raw_hname[RADIORA_DEVICE_NAME_MAX];
        radiora_house_get_name(devices, h, raw_hname, sizeof(raw_hname));
        char hdir[32];
        radiora_sanitize_filename(raw_hname, hdir, 26u);
        for(uint8_t k = 0u; k < hi; k++) {
            if(strcmp(used_houses[k], hdir) == 0) {
                size_t len = strlen(hdir);
                snprintf(hdir + len, sizeof(hdir) - len, "_%02X", (unsigned)h);
                break;
            }
        }
        snprintf(used_houses[hi], 32u, "%s", hdir);

        snprintf(path, 160u, "%s/%s", RADIORA_SUB_GEN_DIR, hdir);
        storage_simply_mkdir(storage, path);

        uint8_t hdr[3], pay[5];
        if(radiora_build_all_command(h, true, hdr, pay)) {
            snprintf(path, 160u, "%s/%s/all_on.sub", RADIORA_SUB_GEN_DIR, hdir);
            if(!export_sub_cmd(
                   path,
                   hdr,
                   pay,
                   freq_hz,
                   scratch_buf,
                   files_written,
                   total,
                   progress_cb,
                   progress_ctx))
                ok = false;
        }
        if(ok && radiora_build_all_command(h, false, hdr, pay)) {
            snprintf(path, 160u, "%s/%s/all_off.sub", RADIORA_SUB_GEN_DIR, hdir);
            if(!export_sub_cmd(
                   path,
                   hdr,
                   pay,
                   freq_hz,
                   scratch_buf,
                   files_written,
                   total,
                   progress_cb,
                   progress_ctx))
                ok = false;
        }

        uint8_t dev_seen = 0u;
        for(uint8_t di = 0u; ok && di < devices->count; di++) {
            const RadioRaDevice* d = &devices->items[di];
            if(d->house != h || d->is_repeater) continue;
            if(d->is_master && masters_mode == RadioRaExportMastersOff) continue;

            char ddir[32];
            radiora_sanitize_filename(d->name, ddir, 26u);
            for(uint8_t k = 0u; k < dev_seen; k++) {
                if(strcmp(used_devs[k], ddir) == 0) {
                    size_t len = strlen(ddir);
                    snprintf(ddir + len, sizeof(ddir) - len, "_%02X", (unsigned)d->addr);
                    break;
                }
            }
            if(dev_seen < RADIORA_MAX_DEVICES) {
                snprintf(used_devs[dev_seen++], 32u, "%s", ddir);
            }

            snprintf(path, 160u, "%s/%s/%s", RADIORA_SUB_GEN_DIR, hdir, ddir);
            storage_simply_mkdir(storage, path);

            if(d->is_master) {
                for(uint8_t bi = 0u; ok && bi < 15u; bi++) {
                    snprintf(
                        path,
                        160u,
                        "%s/%s/%s/btn_%02u",
                        RADIORA_SUB_GEN_DIR,
                        hdir,
                        ddir,
                        (unsigned)(bi + 1u));
                    storage_simply_mkdir(storage, path);

                    if(radiora_build_master_button_command(h, d->addr, bi, true, hdr, pay)) {
                        snprintf(
                            path,
                            160u,
                            "%s/%s/%s/btn_%02u/on.sub",
                            RADIORA_SUB_GEN_DIR,
                            hdir,
                            ddir,
                            (unsigned)(bi + 1u));
                        if(!export_sub_cmd(
                               path,
                               hdr,
                               pay,
                               freq_hz,
                               scratch_buf,
                               files_written,
                               total,
                               progress_cb,
                               progress_ctx))
                            ok = false;
                    }
                    if(ok &&
                       radiora_build_master_button_command(h, d->addr, bi, false, hdr, pay)) {
                        snprintf(
                            path,
                            160u,
                            "%s/%s/%s/btn_%02u/off.sub",
                            RADIORA_SUB_GEN_DIR,
                            hdir,
                            ddir,
                            (unsigned)(bi + 1u));
                        if(!export_sub_cmd(
                               path,
                               hdr,
                               pay,
                               freq_hz,
                               scratch_buf,
                               files_written,
                               total,
                               progress_cb,
                               progress_ctx))
                            ok = false;
                    }
                    if(ok && masters_mode >= RadioRaExportMastersLeds) {
                        if(radiora_build_master_led_command(h, d->addr, bi, true, hdr, pay)) {
                            snprintf(
                                path,
                                160u,
                                "%s/%s/%s/btn_%02u/led_on.sub",
                                RADIORA_SUB_GEN_DIR,
                                hdir,
                                ddir,
                                (unsigned)(bi + 1u));
                            if(!export_sub_cmd(
                                   path,
                                   hdr,
                                   pay,
                                   freq_hz,
                                   scratch_buf,
                                   files_written,
                                   total,
                                   progress_cb,
                                   progress_ctx))
                                ok = false;
                        }
                        if(ok &&
                           radiora_build_master_led_command(h, d->addr, bi, false, hdr, pay)) {
                            snprintf(
                                path,
                                160u,
                                "%s/%s/%s/btn_%02u/led_off.sub",
                                RADIORA_SUB_GEN_DIR,
                                hdir,
                                ddir,
                                (unsigned)(bi + 1u));
                            if(!export_sub_cmd(
                                   path,
                                   hdr,
                                   pay,
                                   freq_hz,
                                   scratch_buf,
                                   files_written,
                                   total,
                                   progress_cb,
                                   progress_ctx))
                                ok = false;
                        }
                    }
                    if(ok && masters_mode >= RadioRaExportMastersFull) {
                        if(radiora_build_master_raise_lower(h, d->addr, bi, true, true, hdr, pay)) {
                            snprintf(
                                path,
                                160u,
                                "%s/%s/%s/btn_%02u/raise.sub",
                                RADIORA_SUB_GEN_DIR,
                                hdir,
                                ddir,
                                (unsigned)(bi + 1u));
                            if(!export_sub_single(
                                   path,
                                   hdr,
                                   pay,
                                   freq_hz,
                                   scratch_buf,
                                   files_written,
                                   total,
                                   progress_cb,
                                   progress_ctx))
                                ok = false;
                        }
                        if(ok && radiora_build_master_raise_lower(
                                     h, d->addr, bi, false, true, hdr, pay)) {
                            snprintf(
                                path,
                                160u,
                                "%s/%s/%s/btn_%02u/lower.sub",
                                RADIORA_SUB_GEN_DIR,
                                hdir,
                                ddir,
                                (unsigned)(bi + 1u));
                            if(!export_sub_single(
                                   path,
                                   hdr,
                                   pay,
                                   freq_hz,
                                   scratch_buf,
                                   files_written,
                                   total,
                                   progress_cb,
                                   progress_ctx))
                                ok = false;
                        }
                    }
                }
                continue;
            }

            if(radiora_device_build_command(d, 0xFFu, hdr, pay)) {
                snprintf(path, 160u, "%s/%s/%s/on.sub", RADIORA_SUB_GEN_DIR, hdir, ddir);
                if(!export_sub_cmd(
                       path,
                       hdr,
                       pay,
                       freq_hz,
                       scratch_buf,
                       files_written,
                       total,
                       progress_cb,
                       progress_ctx))
                    ok = false;
            }

            if(ok && radiora_device_build_command(d, 0x00u, hdr, pay)) {
                snprintf(path, 160u, "%s/%s/%s/off.sub", RADIORA_SUB_GEN_DIR, hdir, ddir);
                if(!export_sub_cmd(
                       path,
                       hdr,
                       pay,
                       freq_hz,
                       scratch_buf,
                       files_written,
                       total,
                       progress_cb,
                       progress_ctx))
                    ok = false;
            }

            if(ok && !d->is_btn && !d->is_switch && dim_pcts) {
                for(size_t pi = 0u; ok && pi < dim_pct_count; pi++) {
                    uint8_t pct = dim_pcts[pi];
                    if(pct == 0u || pct >= 100u) continue;
                    uint8_t lvl = (uint8_t)(((uint32_t)pct * 255u + 50u) / 100u);
                    if(lvl == 0u) lvl = 1u;
                    if(radiora_device_build_command(d, lvl, hdr, pay)) {
                        snprintf(
                            path,
                            160u,
                            "%s/%s/%s/dim_%02u.sub",
                            RADIORA_SUB_GEN_DIR,
                            hdir,
                            ddir,
                            (unsigned)pct);
                        if(!export_sub_cmd(
                               path,
                               hdr,
                               pay,
                               freq_hz,
                               scratch_buf,
                               files_written,
                               total,
                               progress_cb,
                               progress_ctx)) {
                            ok = false;
                        }
                    }
                }
            }
        }
    }

    free(path);
    free(used_devs);
    free(used_houses);
    furi_record_close(RECORD_STORAGE);
    return ok;
}
