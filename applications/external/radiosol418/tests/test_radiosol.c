// SPDX-License-Identifier: AGPL-3.0-only
// Copyright © 2026 Jmaxxz

#include "radiora_capture.h"
#include "radiora_detail_input.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

char host_storage[1024];
bool host_exists;
bool host_write_fail;

static RadioRaPacket make_pkt(
    uint8_t h0,
    uint8_t h1,
    uint8_t h2,
    uint8_t p0,
    uint8_t p1,
    uint8_t p2,
    uint8_t p3,
    uint8_t p4) {
    RadioRaPacket p = {.len = 10u, .pkt_type = (uint8_t)(h0 >> 4), .checksum_ok = true};
    uint8_t hdr[3] = {h0, h1, h2};
    uint8_t pay[5] = {p0, p1, p2, p3, p4};
    radiora_build_packet(p.bytes, hdr, pay);
    assert(radiora_verify_checksum(p.bytes));
    return p;
}

static RadioRaPacket sample_btn_cmd(void) {
    return make_pkt(0x19u, 0xAAu, 0x04u, 0x91u, 0xB0u, 0x00u, 0x10u, 0x16u);
}

static void test_button_sequence(void) {
    RadioRaCapture capture = {0};
    RadioRaPacket packet = sample_btn_cmd();
    RadioRaPacket link = {.bytes = {0x09u, 0xAAu, 0x04u}, .len = 3u, .pkt_type = 0u};
    assert(!radiora_capture_feed(&capture, &link, 0, 1200));
    assert(radiora_capture_feed(&capture, &packet, 112, 1200));
    link.bytes[0] = 0x29u;
    link.pkt_type = 2u;
    assert(!radiora_capture_feed(&capture, &link, 772, 1200));
    packet = make_pkt(0x39u, 0xAAu, 0x04u, 0x91u, 0xB0u, 0x00u, 0x10u, 0x16u);
    assert(!radiora_capture_feed(&capture, &packet, 884, 1200));
    const RadioRaEvent* event = radiora_capture_get(&capture, 0);
    assert(capture.count == 1 && capture.total_pkts == 4);
    assert(event->seen_count == 2 && event->variant_count == 2);
    assert(memcmp(event->variants[1].bytes, packet.bytes, 10) == 0);
}

static void test_interleaved_variants_and_identity(void) {
    RadioRaCapture capture = {0};
    RadioRaPacket packet = sample_btn_cmd();
    assert(radiora_capture_feed(&capture, &packet, 100, 1200));
    RadioRaPacket status = make_pkt(0x49u, 0xAAu, 0x04u, 0x21u, 0x8Fu, 0xFFu, 0xFFu, 0x00u);
    assert(radiora_capture_feed(&capture, &status, 200, 1200));
    packet.bytes[2] = 0xD4u;
    assert(!radiora_capture_feed(&capture, &packet, 300, 1200));
    assert(!radiora_capture_feed(&capture, &packet, 400, 1200));
    const RadioRaEvent* event = radiora_capture_get(&capture, 1);
    assert(capture.count == 2);
    assert(event->seen_count == 3 && event->variant_count == 2);
    assert(event->variants[1].bytes[2] == 0xD4u && event->variant_seen[1] == 2);
    packet.bytes[2] = 0x06u;
    assert(radiora_capture_feed(&capture, &packet, 500, 1200));
    packet.bytes[1] = 0xABu;
    assert(radiora_capture_feed(&capture, &packet, 600, 1200));
    packet.bytes[3] = 0xA1u;
    assert(radiora_capture_feed(&capture, &packet, 700, 1200));
    packet.pkt_type = 4u;
    packet.bytes[0] = 0x49u;
    assert(radiora_capture_feed(&capture, &packet, 800, 1200));
    assert(capture.count == 6);
}

static void test_fixed_window_and_tick_wrap(void) {
    RadioRaCapture capture = {0};
    RadioRaPacket packet = sample_btn_cmd();
    assert(radiora_capture_feed(&capture, &packet, 100, 1200));
    assert(!radiora_capture_feed(&capture, &packet, 1300, 1200));
    assert(radiora_capture_feed(&capture, &packet, 1301, 1200));
    assert(capture.count == 2);
    memset(&capture, 0, sizeof(capture));
    assert(radiora_capture_feed(&capture, &packet, UINT32_MAX - 100, 1200));
    assert(!radiora_capture_feed(&capture, &packet, 100, 1200));
    assert(radiora_capture_feed(&capture, &packet, 1200, 1200));
}

static void test_raw_and_history_limits(void) {
    RadioRaCapture capture = {.raw = true};
    RadioRaPacket packet = sample_btn_cmd();
    RadioRaPacket link = {.bytes = {0x09u, 0xAAu, 0x04u}, .len = 3u, .pkt_type = 0u};
    assert(radiora_capture_feed(&capture, &link, 0, 1200));
    assert(radiora_capture_feed(&capture, &packet, 10, 1200));
    assert(radiora_capture_feed(&capture, &packet, 20, 1200));
    assert(capture.count == 3);
    for(unsigned i = 0; i < RADIORA_EVENT_HISTORY + 2; i++) {
        packet.bytes[3] = (uint8_t)i;
        assert(radiora_capture_feed(&capture, &packet, 30 + i, 1200));
    }
    assert(capture.count == RADIORA_EVENT_HISTORY);
    assert(radiora_capture_get(&capture, 0)->pkt.bytes[3] == RADIORA_EVENT_HISTORY + 1);
    assert(radiora_capture_get(&capture, RADIORA_EVENT_HISTORY - 1)->pkt.bytes[3] == 2);
    assert(radiora_capture_get(&capture, RADIORA_EVENT_HISTORY) == NULL);
}

static void test_detail_button_events(void) {
    InputEvent event = {.key = InputKeyUp, .type = InputTypePress};
    assert(radiora_detail_input(&event) == RadioRaDetailInputOther);
    event.type = InputTypeShort;
    assert(radiora_detail_input(&event) == RadioRaDetailInputPrevious);
    event.key = InputKeyDown;
    assert(radiora_detail_input(&event) == RadioRaDetailInputNext);
    for(unsigned key = InputKeyUp; key <= InputKeyDown; key++) {
        event.key = (InputKey)key;
        event.type = InputTypeLong;
        assert(
            radiora_detail_input(&event) ==
            (key == InputKeyUp ? RadioRaDetailInputOn : RadioRaDetailInputOff));
        event.type = InputTypeRepeat;
        for(unsigned i = 0; i < 10; i++) {
            assert(radiora_detail_input(&event) == RadioRaDetailInputConsume);
        }
        event.type = InputTypeRelease;
        assert(radiora_detail_input(&event) == RadioRaDetailInputOther);
    }
}

static void test_command_variant_and_status_detection(void) {
    RadioRaPacket on_cmd = sample_btn_cmd();
    uint8_t hdr[3], pay[5];
    assert(radiora_build_command_variant(&on_cmd, false, hdr, pay));
    assert(hdr[0] == 0x19 && hdr[1] == 0xAA && hdr[2] == 0x04);
    assert(pay[0] == 0xA1 && pay[1] == 0xB0 && pay[4] == 0x16);

    RadioRaPacket rep_off = make_pkt(0x39u, 0xAAu, 0xD4u, 0xA1u, 0xB0u, 0x00u, 0x10u, 0x16u);
    assert(radiora_build_command_variant(&rep_off, true, hdr, pay));
    assert(hdr[0] == 0x19 && hdr[1] == 0xAA && hdr[2] == 0x04 && pay[0] == 0x91);

    RadioRaPacket st_on = make_pkt(0x19u, 0xAAu, 0x06u, 0x01u, 0xFFu, 0xFFu, 0x00u, 0x90u);
    assert(radiora_is_status_packet(&st_on));
    assert(radiora_build_command_variant(&st_on, true, hdr, pay));
    assert(pay[0] == 0x45 && pay[1] == 0x90 && pay[2] == 0xFF && pay[3] == 0x10 && pay[4] == 0x46);
    assert(radiora_build_command_variant(&st_on, false, hdr, pay));
    assert(pay[0] == 0x55 && pay[1] == 0x90 && pay[2] == 0x00 && pay[3] == 0x10 && pay[4] == 0x46);

    assert(radiora_build_dim_command(&st_on, 0x80u, hdr, pay));
    assert(pay[0] == 0x45 && pay[1] == 0x90 && pay[2] == 0x08 && pay[3] == 0x10 && pay[4] == 0x46);
    assert(radiora_level_from_wire(0xE3u) == 0x3Eu);
    assert(radiora_level_from_wire(0xDEu) == 0xEDu);
    assert(radiora_level_to_wire(0xBFu) == 0xFBu);
}

static void test_decoder_distorted_pulses_and_preamble_recovery(void) {
    RadioRaPacket orig = sample_btn_cmd();
    RadioRaTimingBuf buf;
    assert(radiora_encode_packet(&buf, &orig));

    RadioRaDecoder dec;
    radiora_decoder_reset(&dec);
    RadioRaPacket decoded;
    assert(!radiora_decoder_feed(&dec, true, 500, &decoded));
    assert(!radiora_decoder_feed(&dec, false, 60, &decoded));
    bool got = false;
    for(size_t i = 0; i < buf.count; i++) {
        int32_t v = buf.timings[i];
        bool level = v > 0;
        uint32_t dur = (uint32_t)(level ? v : -v);
        if(dur < 1000u) {
            dur = level ? (dur + 18u) : (dur > 18u ? dur - 18u : 1u);
        }
        if(radiora_decoder_feed(&dec, level, dur, &decoded)) {
            got = true;
            break;
        }
    }
    assert(got && decoded.len == 10u && memcmp(decoded.bytes, orig.bytes, 10) == 0);
}

static void test_saved_devices_and_protocol_builders(void) {
    RadioRaDeviceList list = {0};
    RadioRaPacket st = make_pkt(0x19u, 0xAAu, 0x06u, 0x01u, 0xE3u, 0xFFu, 0x00u, 0x90u);
    RadioRaDevice dev;
    assert(radiora_device_from_packet(&st, "Kitchen, Main", &dev));
    assert(!dev.is_btn && dev.house == 0xAA && dev.addr == 0x90 && dev.last_level == 0x3E);
    assert(strcmp(dev.name, "Kitchen  Main") == 0);
    assert(radiora_devices_upsert(&list, &dev));
    strcpy(dev.name, "Kitchen");
    assert(radiora_devices_upsert(&list, &dev));
    assert(list.count == 1 && strcmp(list.items[0].name, "Kitchen") == 0);

    RadioRaPacket btn_pkt = sample_btn_cmd();
    RadioRaDevice btn_dev;
    assert(radiora_device_from_packet(&btn_pkt, "Wall Btn", &btn_dev));
    assert(radiora_devices_upsert(&list, &btn_dev));

    RadioRaDevice sw = {.house = 0xAAu, .addr = 0x20u, .is_btn = false, .is_switch = true};
    strcpy(sw.name, "Porch");
    assert(radiora_devices_upsert(&list, &sw));

    RadioRaPacket all_on_pkt = make_pkt(0x19u, 0xAAu, 0x04u, 0x71u, 0xF0u, 0x00u, 0x02u, 0x26u);
    RadioRaDevice mdev;
    assert(radiora_device_from_packet(&all_on_pkt, "Wall Keypad", &mdev));
    assert(mdev.is_master && mdev.addr == 0x26u);
    assert(radiora_devices_upsert(&list, &mdev));

    RadioRaDevice rptr = {.house = 0xAAu, .addr = 0x07u, .is_repeater = true};
    strcpy(rptr.name, "Main Rptr");
    assert(radiora_devices_upsert(&list, &rptr));

    char hname[RADIORA_DEVICE_NAME_MAX];
    radiora_house_get_name(&list, 0xAAu, hname, sizeof(hname));
    assert(strcmp(hname, "House AA") == 0);
    assert(radiora_house_set_name(&list, 0xAAu, "Test House"));

    assert(radiora_devices_save(&list));
    RadioRaDeviceList loaded = {0};
    assert(radiora_devices_load(&loaded));
    radiora_house_get_name(&loaded, 0xAAu, hname, sizeof(hname));
    assert(strcmp(hname, "Test House") == 0);
    assert(
        loaded.count == 5 && !loaded.items[0].is_switch && loaded.items[1].is_btn &&
        loaded.items[2].is_switch && loaded.items[3].is_master && loaded.items[3].addr == 0x26u &&
        loaded.items[4].is_repeater && loaded.items[4].addr == 0x07u);

    uint8_t hdr[3], pay[5];
    assert(radiora_device_build_timed_command(&loaded.items[0], false, 15u, 0x7Du, hdr, pay));
    assert(pay[0] == 0x99 && pay[1] == 0x98 && pay[2] == 0xF0 && pay[3] == 0x10 && pay[4] == 0xD7);
    assert(radiora_device_build_timed_command(&loaded.items[0], true, 5u, 0x00u, hdr, pay));
    assert(pay[0] == 0x99 && pay[1] == 0x94 && pay[2] == 0x50 && pay[3] == 0x10 && pay[4] == 0x00);

    assert(radiora_device_build_status_spoof(&loaded.items[0], 0x80u, hdr, pay));
    assert(pay[0] == 0x01 && pay[1] == 0x08 && pay[2] == 0xFF && pay[3] == 0x00 && pay[4] == 0x90);
    assert(radiora_device_build_status_spoof(&loaded.items[0], 0x00u, hdr, pay));
    assert(pay[0] == 0x11 && pay[1] == 0x00 && pay[2] == 0xFF && pay[3] == 0x00 && pay[4] == 0x90);

    assert(radiora_build_all_command(0xAAu, true, hdr, pay) && pay[0] == 0x71 && pay[1] == 0xF0);
    assert(radiora_build_all_command(0xAAu, false, hdr, pay) && pay[0] == 0x81 && pay[1] == 0x01);
    assert(radiora_build_lockout_command(0xAAu, true, hdr, pay) && pay[0] == 0xA0);
    assert(radiora_build_lockout_command(0xAAu, false, hdr, pay) && pay[0] == 0xF0);
    assert(radiora_build_flash_command(0xAAu, true, hdr, pay) && pay[0] == 0x62 && pay[4] == 0x07);
    assert(
        radiora_build_flash_command(0xAAu, false, hdr, pay) && pay[0] == 0x72 && pay[4] == 0x07);
    assert(radiora_build_security_command(0xAAu, false, true, hdr, pay) && pay[0] == 0x06);
    assert(radiora_build_security_command(0xAAu, false, false, hdr, pay) && pay[0] == 0x16);
    assert(radiora_build_security_command(0xAAu, true, true, hdr, pay) && pay[0] == 0x26);
    assert(radiora_build_security_command(0xAAu, true, false, hdr, pay) && pay[0] == 0x36);
    assert(radiora_build_master_button_command(0xAAu, 0x16u, 11u, true, hdr, pay));
    assert(pay[0] == 0x91 && pay[1] == 0xB0 && pay[3] == 0x10 && pay[4] == 0x16);
    assert(radiora_build_master_button_command(0xAAu, 0x46u, 0u, false, hdr, pay));
    assert(pay[0] == 0xA1 && pay[1] == 0x00 && pay[3] == 0x10 && pay[4] == 0x46);
    assert(!radiora_build_master_button_command(0xAAu, 0x15u, 0u, true, hdr, pay));

    assert(radiora_build_master_raise_lower(0xAAu, 0x46u, 14u, true, false, hdr, pay));
    assert(
        hdr[0] == 0x39 && hdr[2] == 0x00 && pay[0] == 0x02 && pay[1] == 0xE0 && pay[2] == 0x01 &&
        pay[4] == 0x46);
    assert(
        radiora_build_master_raise_lower(0xAAu, 0x46u, 14u, true, true, hdr, pay) &&
        pay[2] == 0x03);
    assert(
        radiora_build_master_raise_lower(0xAAu, 0x46u, 14u, false, false, hdr, pay) &&
        pay[2] == 0xFE);
    assert(
        radiora_build_master_raise_lower(0xAAu, 0x46u, 14u, false, true, hdr, pay) &&
        pay[2] == 0xDC);

    assert(radiora_build_master_led_command(0xAAu, 0x16u, 14u, true, hdr, pay));
    assert(pay[0] == 0x69 && pay[1] == 0x16 && pay[2] == 0xE2 && pay[3] == 0x10 && pay[4] == 0x46);
    assert(radiora_build_master_led_command(0xAAu, 0x16u, 4u, false, hdr, pay));
    assert(pay[0] == 0x69 && pay[1] == 0x16 && pay[2] == 0x40 && pay[3] == 0x10 && pay[4] == 0x46);

    assert(radiora_device_build_timed_command(&loaded.items[1], false, 10u, 0xFFu, hdr, pay));
    assert(pay[0] == 0x91 && pay[1] == 0xB8 && pay[2] == 0xA0 && pay[3] == 0x10 && pay[4] == 0x16);
    assert(radiora_device_build_timed_command(&loaded.items[1], true, 10u, 0x00u, hdr, pay));
    assert(pay[0] == 0xA1 && pay[1] == 0xB4 && pay[2] == 0xA0 && pay[3] == 0x10 && pay[4] == 0x16);

    assert(radiora_addr_from_id(0u) == 0x00u && radiora_addr_from_id(15u) == 0xF0u);
    assert(radiora_addr_from_id(16u) == 0x01u && radiora_addr_from_id(31u) == 0xF1u);
    assert(radiora_devices_remove(&loaded, 0) && loaded.count == 4);
}

static void
    encode_manchester_into(uint8_t* chips, unsigned start, const uint8_t* bytes, unsigned n) {
    unsigned pos = start;
    for(unsigned b = 0; b < n; b++) {
        uint8_t nibs[2] = {(uint8_t)(bytes[b] & 0x0Fu), (uint8_t)(bytes[b] >> 4)};
        for(unsigned ni = 0; ni < 2; ni++) {
            uint8_t bits5[5] = {
                1u,
                (uint8_t)((nibs[ni] >> 0) & 1u),
                (uint8_t)((nibs[ni] >> 1) & 1u),
                (uint8_t)((nibs[ni] >> 2) & 1u),
                (uint8_t)((nibs[ni] >> 3) & 1u),
            };
            for(unsigned bi = 0; bi < 5; bi++) {
                chips[pos++] = bits5[bi] ? 0u : 1u;
                chips[pos++] = bits5[bi] ? 1u : 0u;
            }
        }
    }
}

static void test_repeater_status_bitmap_decode(void) {
    // Build a synthetic 200-chip 0x79 bitmap for house 0xAA: dimmer 0 ON, dimmer 3 OFF
    uint8_t chips[200];
    uint8_t body[12] = {0x79u, 0xAAu, 0x20u, 0x12u};
    encode_manchester_into(chips, 0, body, 4);

    for(unsigned ch = 0; ch < 8; ch++) {
        unsigned base = 80 + ch * 10;
        chips[base] = 0u;
        chips[base + 1] = 1u;
        for(unsigned k = 0; k < 4; k++) {
            unsigned id = ch * 4 + k;
            if(id == 0) {
                chips[base + 2 + k * 2] = 1u;
                chips[base + 3 + k * 2] = 0u;
            } // ON
            else if(id == 3) {
                chips[base + 2 + k * 2] = 0u;
                chips[base + 3 + k * 2] = 1u;
            } // OFF
            else {
                uint8_t nr = (uint8_t)((k & 1u) ? 0u : 1u);
                chips[base + 2 + k * 2] = nr;
                chips[base + 3 + k * 2] = nr;
            }
        }
        const uint8_t* c = &chips[base + 2];
        uint8_t hi =
            (uint8_t)(((1u - c[3]) << 3) | ((1u - c[2]) << 2) | ((1u - c[1]) << 1) | (1u - c[0]));
        uint8_t lo =
            (uint8_t)(((1u - c[7]) << 3) | ((1u - c[6]) << 2) | ((1u - c[5]) << 1) | (1u - c[4]));
        body[4 + ch] = (uint8_t)((hi << 4) | lo);
    }

    uint32_t s1 = 0, s2 = 0;
    for(uint32_t i = 0; i < 12; i++) {
        s1 += body[i];
        s2 += (i + 1u) * body[i];
    }
    uint8_t tail[2] = {
        (uint8_t)(((s2 + 255u - 9u) % 255u) ? ((s2 + 255u - 9u) % 255u) : 0xFFu),
        (uint8_t)(((s1 + 255u - 9u) % 255u) ? ((s1 + 255u - 9u) % 255u) : 0xFFu),
    };
    encode_manchester_into(chips, 160, tail, 2);

    RadioRaDecoder dec;
    RadioRaPacket pkt;
    radiora_decoder_reset(&dec);
    radiora_decoder_feed(&dec, true, 573, &pkt);
    radiora_decoder_feed(&dec, false, 64, &pkt);
    radiora_decoder_feed(&dec, true, 64, &pkt);
    radiora_decoder_feed(&dec, false, 573, &pkt);
    bool got = false;
    unsigned idx = 1;
    while(idx < 200 && !got) {
        uint8_t lv = chips[idx];
        unsigned run = 0;
        while(idx < 200 && chips[idx] == lv) {
            run++;
            idx++;
        }
        if(radiora_decoder_feed(&dec, lv != 0, run * 64u, &pkt)) got = true;
    }
    assert(got && radiora_packet_is_status_map(&pkt));
    assert(pkt.bytes[1] == 0xAAu);
    assert(radiora_status_map_on_mask(&pkt) == (1u << 0));
    assert(radiora_status_map_off_mask(&pkt) == (1u << 3));

    // Corrupt checksum must fail
    tail[0] ^= 0x01u;
    encode_manchester_into(chips, 160, tail, 2);
    radiora_decoder_reset(&dec);
    radiora_decoder_feed(&dec, true, 573, &pkt);
    radiora_decoder_feed(&dec, false, 64, &pkt);
    radiora_decoder_feed(&dec, true, 64, &pkt);
    radiora_decoder_feed(&dec, false, 573, &pkt);
    got = false;
    idx = 1;
    while(idx < 200 && !got) {
        uint8_t lv = chips[idx];
        unsigned run = 0;
        while(idx < 200 && chips[idx] == lv) {
            run++;
            idx++;
        }
        if(radiora_decoder_feed(&dec, lv != 0, run * 64u, &pkt)) got = true;
    }
    assert(!got);
}

static void test_sanitize_filename(void) {
    char out[32];
    radiora_sanitize_filename("Living Room / Main!", out, sizeof(out));
    assert(strcmp(out, "Living_Room_Main") == 0);
    radiora_sanitize_filename("  ___Kitchen---1___  ", out, sizeof(out));
    assert(strcmp(out, "Kitchen---1") == 0);
    radiora_sanitize_filename("///   ...", out, sizeof(out));
    assert(strcmp(out, "unnamed") == 0);
}

int main(void) {
    test_button_sequence();
    test_interleaved_variants_and_identity();
    test_fixed_window_and_tick_wrap();
    test_raw_and_history_limits();
    test_detail_button_events();
    test_command_variant_and_status_detection();
    test_decoder_distorted_pulses_and_preamble_recovery();
    test_saved_devices_and_protocol_builders();
    test_repeater_status_bitmap_decode();
    test_sanitize_filename();
    puts("RadioSol418 C unit tests passed");
    return 0;
}
