#include "detail_view.h"
#include <gui/modules/text_box.h>
#include <stdio.h>

struct DetailView {
    TextBox* text_box;
    FuriString* text;
};

static void format_hex(const uint8_t* data, size_t len, char* out, size_t out_size) {
    if(!out || out_size == 0) return;
    out[0] = '\0';
    if(!data || len == 0) return;
    size_t pos = 0;
    for(size_t i = 0; i < len && (pos + 2) < out_size; i++) {
        int written = snprintf(out + pos, out_size - pos, "%02X", data[i]);
        if(written <= 0) break;
        pos += (size_t)written;
    }
}

DetailView* detail_view_alloc(void) {
    DetailView* instance = malloc(sizeof(DetailView));
    furi_check(instance != NULL);

    instance->text_box = text_box_alloc();
    instance->text = furi_string_alloc();

    text_box_set_font(instance->text_box, TextBoxFontText);
    text_box_set_focus(instance->text_box, TextBoxFocusStart);

    return instance;
}

void detail_view_free(DetailView* instance) {
    if(!instance) return;
    text_box_free(instance->text_box);
    furi_string_free(instance->text);
    free(instance);
}

View* detail_view_get_view(DetailView* instance) {
    return text_box_get_view(instance->text_box);
}

void detail_view_set_finding(DetailView* instance, const BeaconFinding* finding) {
    if(!instance || !finding) return;

    furi_string_reset(instance->text);

    uint32_t mhz = finding->frequency_hz / 1000000UL;
    uint32_t khz = (finding->frequency_hz % 1000000UL) / 10000UL;

    furi_string_cat_printf(
        instance->text,
        "Proto: %s\n"
        "Freq: %lu.%02lu MHz\n"
        "Mod: %s\n"
        "RSSI: %d dBm (Max %d)\n"
        "Hits: %lu\n"
        "Seen: %04u-%02u-%02u %02u:%02u:%02u\n",
        finding->protocol,
        (unsigned long)mhz,
        (unsigned long)khz,
        finding->modulation,
        (int)finding->rssi_last,
        (int)finding->rssi_best,
        (unsigned long)finding->hit_count,
        (unsigned)finding->last_seen.year,
        (unsigned)finding->last_seen.month,
        (unsigned)finding->last_seen.day,
        (unsigned)finding->last_seen.hour,
        (unsigned)finding->last_seen.minute,
        (unsigned)finding->last_seen.second);

    if(finding->payload_summary[0] != '\0') {
        furi_string_cat_printf(instance->text, "Info: %s\n", finding->payload_summary);
    }

    if(finding->raw_payload_len > 0) {
        char hex[BEACON_RAW_PAYLOAD_MAX * 2 + 1];
        format_hex(finding->raw_payload, finding->raw_payload_len, hex, sizeof(hex));
        furi_string_cat_printf(instance->text, "Hash: 0x%s\n", hex);
    }

    text_box_reset(instance->text_box);
    text_box_set_font(instance->text_box, TextBoxFontText);
    text_box_set_text(instance->text_box, furi_string_get_cstr(instance->text));
    text_box_set_focus(instance->text_box, TextBoxFocusStart);
}
