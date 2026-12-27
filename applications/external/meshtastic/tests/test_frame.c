// Host test for the framer and the FromRadio / ToRadio round trip.
// build: see run_tests.sh
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../src/mt_frame.h"
#include <pb_decode.h>
#include <pb_encode.h>
#include <meshtastic/mesh.pb.h>
#include <meshtastic/telemetry.pb.h>

static size_t frame_msg(uint8_t* out, const pb_msgdesc_t* fields, const void* msg) {
    pb_ostream_t s = pb_ostream_from_buffer(out + 4, 600);
    assert(pb_encode(&s, fields, msg));
    mt_frame_header(out, (uint16_t)s.bytes_written);
    return 4 + s.bytes_written;
}

int main(void) {
    static uint8_t stream[8192];
    size_t n = 0;

    // Debug text from the firmware before the first frame
    const char* noise = "INFO  | 12:00:01 Booting...\r\n";
    memcpy(stream + n, noise, strlen(noise));
    n += strlen(noise);

    // 1: my_info
    static meshtastic_FromRadio fr;
    memset(&fr, 0, sizeof fr);
    fr.which_payload_variant = meshtastic_FromRadio_my_info_tag;
    fr.my_info.my_node_num = 0x12345678;
    n += frame_msg(stream + n, meshtastic_FromRadio_fields, &fr);

    // A lone 0x94 then an oversize header (resync check)
    stream[n++] = 0x94;
    stream[n++] = 0x94;
    stream[n++] = 0xC3;
    stream[n++] = 0x7F;
    stream[n++] = 0xFF;

    // 2: node_info with names and device metrics
    memset(&fr, 0, sizeof fr);
    fr.which_payload_variant = meshtastic_FromRadio_node_info_tag;
    fr.node_info.num = 0x12345678;
    fr.node_info.has_user = true;
    strcpy(fr.node_info.user.long_name, "Flipper Mesh");
    strcpy(fr.node_info.user.short_name, "FZM");
    fr.node_info.has_device_metrics = true;
    fr.node_info.device_metrics.has_battery_level = true;
    fr.node_info.device_metrics.battery_level = 87;
    n += frame_msg(stream + n, meshtastic_FromRadio_fields, &fr);

    // 3: a telemetry packet carrying local stats
    static meshtastic_Telemetry t;
    memset(&t, 0, sizeof t);
    t.which_variant = meshtastic_Telemetry_local_stats_tag;
    t.variant.local_stats.num_online_nodes = 5;
    t.variant.local_stats.num_total_nodes = 23;
    memset(&fr, 0, sizeof fr);
    fr.which_payload_variant = meshtastic_FromRadio_packet_tag;
    fr.packet.from = 0x12345678;
    fr.packet.which_payload_variant = meshtastic_MeshPacket_decoded_tag;
    fr.packet.decoded.portnum = meshtastic_PortNum_TELEMETRY_APP;
    pb_ostream_t ts = pb_ostream_from_buffer(
        fr.packet.decoded.payload.bytes, sizeof fr.packet.decoded.payload.bytes);
    assert(pb_encode(&ts, meshtastic_Telemetry_fields, &t));
    fr.packet.decoded.payload.size = ts.bytes_written;
    n += frame_msg(stream + n, meshtastic_FromRadio_fields, &fr);

    // 4: config_complete
    memset(&fr, 0, sizeof fr);
    fr.which_payload_variant = meshtastic_FromRadio_config_complete_id_tag;
    fr.config_complete_id = 4242;
    n += frame_msg(stream + n, meshtastic_FromRadio_fields, &fr);

    // Feed it byte by byte and decode each frame
    static MtFramer f;
    memset(&f, 0, sizeof f);
    mt_framer_reset(&f);
    int seen[4] = {0};
    int idx = 0;
    for(size_t i = 0; i < n; i++) {
        if(!mt_framer_push(&f, stream[i])) continue;
        memset(&fr, 0, sizeof fr);
        pb_istream_t is = pb_istream_from_buffer(f.buf, f.len);
        assert(pb_decode(&is, meshtastic_FromRadio_fields, &fr));
        switch(idx++) {
        case 0:
            assert(
                fr.which_payload_variant == meshtastic_FromRadio_my_info_tag &&
                fr.my_info.my_node_num == 0x12345678);
            seen[0] = 1;
            break;
        case 1:
            assert(
                fr.which_payload_variant == meshtastic_FromRadio_node_info_tag &&
                !strcmp(fr.node_info.user.short_name, "FZM") &&
                fr.node_info.device_metrics.battery_level == 87);
            seen[1] = 1;
            break;
        case 2: {
            assert(fr.which_payload_variant == meshtastic_FromRadio_packet_tag);
            memset(&t, 0, sizeof t);
            pb_istream_t ps = pb_istream_from_buffer(
                fr.packet.decoded.payload.bytes, fr.packet.decoded.payload.size);
            assert(pb_decode(&ps, meshtastic_Telemetry_fields, &t));
            assert(
                t.which_variant == meshtastic_Telemetry_local_stats_tag &&
                t.variant.local_stats.num_total_nodes == 23);
            seen[2] = 1;
            break;
        }
        case 3:
            assert(
                fr.which_payload_variant == meshtastic_FromRadio_config_complete_id_tag &&
                fr.config_complete_id == 4242);
            seen[3] = 1;
            break;
        default:
            assert(0);
        }
    }
    assert(seen[0] && seen[1] && seen[2] && seen[3]);
    assert(f.frames == 4 && f.oversize == 1);
    assert(f.noise >= strlen(noise));

    // ToRadio want_config encodes into one small frame
    static meshtastic_ToRadio tr;
    memset(&tr, 0, sizeof tr);
    tr.which_payload_variant = meshtastic_ToRadio_want_config_id_tag;
    tr.want_config_id = 4242;
    uint8_t out[600];
    size_t len = frame_msg(out, meshtastic_ToRadio_fields, &tr);
    assert(out[0] == 0x94 && out[1] == 0xC3 && ((out[2] << 8) | out[3]) == (int)(len - 4));

    printf(
        "framer: %u frames, %u oversize, %u noise bytes - all tests passed\n",
        (unsigned)f.frames,
        (unsigned)f.oversize,
        (unsigned)f.noise);
    return 0;
}
