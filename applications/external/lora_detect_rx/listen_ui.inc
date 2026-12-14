/* Shared packet screen. The including app supplies Model, Heard,
 * listen_extra_status(), and LORA_LISTEN_HINT. */
static void draw_listen(Canvas* canvas, const Model* m) {
    const LoraProfile* p = &lora_profiles[m->active];
    char text[80];
    canvas_set_font(canvas, FontSecondary);
    snprintf(
        text,
        sizeof(text),
        "%s %lu.%04lu %c%s",
        m->active == 0 ? "MC" : "MT",
        (unsigned long)(p->frequency / 1000000),
        (unsigned long)((p->frequency % 1000000) / 100),
        m->survey ? 'S' : 'W',
        m->log_error ? " ERR" : (m->logging ? " REC" : ""));
    canvas_draw_str(canvas, 0, 8, text);
    unsigned shown = m->scroll < m->count ? m->scroll : 0;
    if(shown == 0 && m->count > 1 &&
       (m->heard[0].payload_state == 6 || m->heard[0].payload_state == 1) &&
       m->heard[1].packet_type == 18 &&
       (int32_t)(m->hold_private_until - furi_get_tick()) > 0)
        shown = 1;
    const Heard* h = m->count ? &m->heard[shown] : NULL;
    bool chat = h && m->details && (h->packet_type == 16 || h->packet_type == 17 ||
                                   h->packet_type == 18 || h->packet_type == 33) &&
                h->name[0];
    bool private_message = h && m->details && h->packet_type == 2;
    const char* heading = p->name;
    if(h && m->details) {
        if(chat || (private_message && h->name[0])) heading = h->name;
        else if(private_message) heading = "Private message";
        else if(h->packet_type >= 0) heading = traffic_type(h->packet_type);
        else heading = "LoRa packet";
    }
    canvas_draw_str(canvas, 0, 18, heading);
    canvas_draw_line(canvas, 0, 20, 127, 20);
    if(m->radio_error)
        canvas_draw_str(canvas, 0, 34, "Radio unavailable");
    else if(!m->count) {
        canvas_draw_str(canvas, 0, 32, "Listening for LoRa...");
        snprintf(
            text,
            sizeof(text),
            "%lu edges/s free %lu",
            (unsigned long)m->rate,
            (unsigned long)m->headroom);
        canvas_draw_str(canvas, 0, 43, text);
        snprintf(text, sizeof(text), "Lost pulses: %lu", (unsigned long)m->drops);
        canvas_draw_str(canvas, 0, 54, text);
    } else {
        if(m->details && (h->payload_state || h->event.sync == 0x12)) {
            const char* status = h->payload_state == 4 ? "CRC OK / sig unchecked" :
                                 h->payload_state == 3 ? "Partial decode?" :
                                 h->payload_state == 2 ? "Header not recovered" :
                                 h->payload_state == 5 ? "Decode interrupted" :
                                 h->payload_state == 1 ? "Decoding..." :
                                 h->payload_state == 6 ? "Capturing..." :
                                 h->payload_state == 7 ? "Skipped while busy" :
                                 h->payload_state == 8 ? "No payload recovered" :
                                 !m->decode_mode       ? "Decode: Off" :
                                 m->decode_available   ? "Unsupported PHY" :
                                                         "Decode: low memory";
            const char* content = h->name[0] && !chat && !private_message ? h->name :
                                  h->detail[0] ? h->detail : status;
            snprintf(text, sizeof(text), "%.22s", chat ? h->detail : content);
            canvas_draw_str(canvas, 0, 30, text);
            if(chat)
                snprintf(text, sizeof(text), "%.22s", strlen(h->detail) > 22 ? h->detail + 22 : "");
            else if(h->name[0] && !private_message && h->detail[0])
                snprintf(text, sizeof(text), "%.22s", h->detail);
            else
                snprintf(text, sizeof(text), "%.22s", strlen(content) > 22 ? content + 22 : "");
            canvas_draw_str(canvas, 0, 41, text);
            if(h->payload_state == 4)
                snprintf(text, sizeof(text), "%ddBm %uB CRC OK", h->rssi, h->payload_length);
            else if(h->crc_corrections)
                snprintf(
                    text,
                    sizeof(text),
                    "%ddBm %uB repair? %u",
                    h->rssi,
                    h->payload_length,
                    h->crc_corrections);
            else
                snprintf(text, sizeof(text), "%ddBm %uB tentative", h->rssi, h->payload_length);
            if(chat)
                snprintf(text, sizeof(text), "%.22s", strlen(h->detail) > 44 ? h->detail + 44 : "");
            canvas_draw_str(canvas, 0, 52, text);
            if(listen_extra_status(m, text, sizeof(text))) {
                /* App-specific status has filled text. */
            } else if(m->decoding) {
                snprintf(
                    text,
                    sizeof(text),
                    "Decode %u%% %lus",
                    m->decode_progress,
                    (unsigned long)(ticks_to_ms(furi_get_tick() - m->decode_started) / 1000));
            } else if(m->decode_progress == 100) {
                snprintf(
                    text, sizeof(text), "Done / %lu skipped", (unsigned long)m->decode_skipped);
            } else {
                snprintf(text, sizeof(text), LORA_LISTEN_HINT);
            }
            canvas_draw_str(canvas, 0, 64, text);
            return;
        }
        snprintf(
            text,
            sizeof(text),
            "%s x%lu",
            lora_detection_label(&h->event),
            (unsigned long)h->count);
        canvas_draw_str(canvas, 0, 31, text);
        snprintf(
            text,
            sizeof(text),
            "SF%u %lu.%luk %ddBm",
            h->event.sf,
            (unsigned long)(h->event.bandwidth / 1000),
            (unsigned long)((h->event.bandwidth % 1000) / 100),
            h->rssi);
        canvas_draw_str(canvas, 0, 42, text);
        snprintf(
            text,
            sizeof(text),
            "%lu.%03lu %lus ago%s",
            (unsigned long)(h->frequency / 1000000),
            (unsigned long)((h->frequency % 1000000) / 1000),
            (unsigned long)(ticks_to_ms(furi_get_tick() - h->tick) / 1000),
            m->drops ? " !loss" : "");
        canvas_draw_str(canvas, 0, 53, text);
    }
    if(listen_extra_status(m, text, sizeof(text)))
        canvas_draw_str(canvas, 0, 64, text);
    else
        canvas_draw_str(canvas, 0, 64, LORA_LISTEN_HINT);
}
