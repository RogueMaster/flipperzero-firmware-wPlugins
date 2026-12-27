// SPDX-License-Identifier: GPL-3.0-only
#include "mt_proto.h"
#include "mt_prof.h"
#include "mt_emoji.h"
#include "mt_sha256.h"
#include "mt_store_file.h"

#include <furi_hal_rtc.h>
#include "mt_frame.h"
#include "mt_serial.h"
#include "mt_text.h"

#include <furi_hal_random.h>
#include <pb_decode.h>
#include <pb_encode.h>
#include <meshtastic/channel.pb.h>
#include <meshtastic/mesh.pb.h>
#include <meshtastic/portnums.pb.h>
#include <meshtastic/telemetry.pb.h>

#define TAG "MtProto"

#define MT_WORKER_STACK 2048 // it was seen to need 1.4 KB at most, with all it does
#define MT_RX_STREAM_SIZE \
    2048 // 0.18 s of the radio at 115200 (the worker drains it 30-90 times a second)

#define MT_HEARTBEAT_MS    (60 * 1000)
#define MT_SYNC_RETRY_MS   (20 * 1000) // no config_complete in this time: ask again
#define MT_NODE_REFRESH_MS (10 * 60 * 1000) // same cadence as the Wio Terminal dashboard

// The firmware treats these want_config nonces as special (config only / nodes only).
#define MT_NONCE_ONLY_CONFIG 69420
#define MT_NONCE_ONLY_NODES  69421

typedef enum {
    MtFlagRx = (1 << 0),
    MtFlagStop = (1 << 1),
    MtFlagSync = (1 << 2),
    MtFlagTx = (1 << 3),
    MtFlagTrace = (1 << 4),
} MtFlag;

#define MT_FLAGS_ALL (MtFlagRx | MtFlagStop | MtFlagSync | MtFlagTx | MtFlagTrace)

#define MT_OUTBOX_SIZE 4

// AdminMessage fields, read and written by hand: the full message is not generated
// for the app (it drags in every config struct).
#define MT_ADMIN_GET_CANNED_REQUEST    10 // bool
#define MT_ADMIN_GET_CANNED_RESPONSE   11 // string
#define MT_ADMIN_GET_RINGTONE_REQUEST  14 // bool
#define MT_ADMIN_GET_RINGTONE_RESPONSE 15 // string
#define MT_ADMIN_SET_MODULE_CONFIG     35 // ModuleConfig
#define MT_ADMIN_ADD_CONTACT           66 // SharedContact
#define MT_ADMIN_SET_TIME_ONLY         43 // fixed32, epoch seconds
#define MT_ADMIN_SET_CHANNEL           33 // Channel
#define MT_ADMIN_SET_CANNED            36 // string
#define MT_ADMIN_SET_FIXED_POSITION    41 // Position
#define MT_ADMIN_SET_CONFIG            34 // Config
#define MT_ADMIN_BEGIN_EDIT            64 // bool
#define MT_ADMIN_COMMIT_EDIT           65 // bool
#define MT_CONFIG_LORA                 6
// Between the settings of one batch: the radio saves each as it comes.
#define MT_ADMIN_BATCH_GAP_MS          150

// The Flipper's clock counts when it has been set at all.
#define MT_CLOCK_SANE           1704067200u // 2024-01-01
// Packets the radio stamped, before the offset between the two clocks is believed.
#define MT_CLOCK_SAMPLES        3
#define MT_CLOCK_OFFSET_MAX     (14 * 3600)
#define MT_ROUTING_ERROR_REASON 3 // enum; 0 = NONE = delivered

typedef struct {
    uint32_t to;
    uint8_t channel;
    // A text message, or when contact_len is set a SharedContact's bytes for the radio.
    char text[MT_MESSAGE_LEN];
    uint16_t contact_len;
} MtOutgoing;

_Static_assert(MT_CONTACT_RAW_LEN <= MT_MESSAGE_LEN, "a contact goes out in MtOutgoing.text");

struct MtProto {
    MtModel* model;
    uint32_t baud;
    FuriThread* thread;
    FuriStreamBuffer* rx_stream;
    FuriMessageQueue* outbox; // MtOutgoing, from the UI to the worker
    MtSerial* serial;
    MtFramer framer;

    MtStoreFile* store; // worker thread only: the node store, while the worker runs
    uint32_t store_flushed; // tick: the last flush started
    bool store_flushing; // a flush under way, a few records a pass
    uint16_t store_cursor; // where it has got to in the node table
    volatile bool store_flush_wanted; // set by mt_proto_store_scan
    FuriSemaphore* store_flushed_sem; // given when that flush is done
    MtProtoFrameCallback frame_cb;
    void* frame_ctx;
    MtProtoChangedCallback changed_cb;
    void* changed_ctx;

    // worker-only state
    uint32_t config_nonce;
    uint32_t sync_started;
    uint32_t last_heartbeat;
    uint32_t last_sync_done;
    uint32_t heartbeat_nonce;
    volatile uint32_t trace_to; // set by mt_proto_traceroute, taken by the worker
    // set by mt_proto_set_position, taken by the worker
    volatile bool position_pending;
    volatile int32_t position_lat_i, position_lon_i, position_alt_m;
    volatile bool position_has_alt;
    char* volatile canned_pending; // set by mt_proto_set_canned, taken (and freed) by the worker
    // set by mt_proto_send_environment, taken by the worker
    volatile bool env_pending;
    volatile int16_t env_temperature_c10;
    volatile uint8_t env_humidity;
    volatile bool speaker_wanted; // set by mt_proto_set_speaker
    volatile bool baud_pending; // set by mt_proto_set_baud, taken by the worker
    bool extnotif_set; // the radio was told once: not again, whatever it then says
    meshtastic_ModuleConfig_ExternalNotificationConfig extnotif; // as the radio has it
    MtChannelPlan* volatile channel_plan; // set by mt_proto_apply_channels, the same
    // set by mt_proto_set_clock
    volatile bool clock_enabled;
    volatile bool clock_offset_known;
    volatile int32_t clock_offset_s;
    bool clock_sent; // to this radio, since it (re)started talking
    int32_t clock_diff_min; // the smallest Flipper-minus-radio difference seen
    uint8_t clock_samples;

    // Big decode/encode buffers live here, not on the worker's stack.
    meshtastic_FromRadio from_radio;
    meshtastic_ToRadio to_radio;
    // One packet is decoded at a time: these share their room.
    union {
        meshtastic_Telemetry telemetry;
        meshtastic_User user;
        meshtastic_RouteDiscovery route;
        meshtastic_Position position;
    };
    MtOutgoing outgoing;
    char text[sizeof(((meshtastic_Data*)0)->payload.bytes) + 1];
    uint8_t tx_buf[MT_FRAME_HEADER_SIZE + meshtastic_ToRadio_size];
};

static void mt_copy_str(char* dst, size_t dst_size, const char* src);

/* ---------- sending ---------- */

static bool mt_proto_send(MtProto* proto) {
    pb_ostream_t stream = pb_ostream_from_buffer(
        proto->tx_buf + MT_FRAME_HEADER_SIZE, sizeof(proto->tx_buf) - MT_FRAME_HEADER_SIZE);
    if(!pb_encode(&stream, meshtastic_ToRadio_fields, &proto->to_radio)) {
        FURI_LOG_E(TAG, "encode: %s", PB_GET_ERROR(&stream));
        return false;
    }
    mt_frame_header(proto->tx_buf, (uint16_t)stream.bytes_written);
    mt_serial_write(proto->serial, proto->tx_buf, MT_FRAME_HEADER_SIZE + stream.bytes_written);
    proto->model->to_radio_tick = furi_get_tick();
    return true;
}

static void mt_proto_send_want_config(MtProto* proto) {
    uint32_t nonce;
    do {
        nonce = furi_hal_random_get();
    } while(nonce == 0 || nonce == MT_NONCE_ONLY_CONFIG || nonce == MT_NONCE_ONLY_NODES);
    proto->config_nonce = nonce;
    proto->sync_started = furi_get_tick();

    memset(&proto->to_radio, 0, sizeof(proto->to_radio));
    proto->to_radio.which_payload_variant = meshtastic_ToRadio_want_config_id_tag;
    proto->to_radio.want_config_id = nonce;
    mt_proto_send(proto);

    mt_model_lock(proto->model);
    if(proto->model->link == MtLinkReady) proto->model->link = MtLinkSyncing;
    proto->model->nodes_received = 0;
    mt_model_unlock(proto->model);
    FURI_LOG_I(TAG, "want_config %lu", nonce);
}

static uint32_t mt_proto_packet_id(void) {
    uint32_t id;
    do {
        id = furi_hal_random_get();
    } while(id == 0);
    return id;
}

// A packet from this radio's own node; the caller has zeroed to_radio and fills decoded.
static meshtastic_MeshPacket* mt_proto_new_packet(MtProto* proto, uint32_t to, uint8_t channel) {
    memset(&proto->to_radio, 0, sizeof(proto->to_radio));
    proto->to_radio.which_payload_variant = meshtastic_ToRadio_packet_tag;
    meshtastic_MeshPacket* packet = &proto->to_radio.packet;
    packet->to = to;
    packet->channel = channel;
    packet->id = mt_proto_packet_id();
    packet->which_payload_variant = meshtastic_MeshPacket_decoded_tag;
    return packet;
}

// Asks the radio for its canned messages. The answer is an ADMIN_APP packet from itself.
static void mt_proto_request_canned(MtProto* proto, uint32_t my_node_num) {
    meshtastic_MeshPacket* packet = mt_proto_new_packet(proto, my_node_num, 0);
    packet->decoded.portnum = meshtastic_PortNum_ADMIN_APP;
    packet->decoded.want_response = true;
    packet->decoded.payload.bytes[0] = (MT_ADMIN_GET_CANNED_REQUEST << 3) | 0; // varint
    packet->decoded.payload.bytes[1] = 1; // true
    packet->decoded.payload.size = 2;
    mt_proto_send(proto);
}

// AdminMessage.add_contact, to the radio itself.
static void mt_proto_send_contact(MtProto* proto, const MtOutgoing* out, uint32_t my_node_num) {
    meshtastic_MeshPacket* packet = mt_proto_new_packet(proto, my_node_num, 0);
    packet->decoded.portnum = meshtastic_PortNum_ADMIN_APP;
    pb_byte_t* p = packet->decoded.payload.bytes;
    size_t n = 0;
    uint32_t key = (MT_ADMIN_ADD_CONTACT << 3) | 2; // length-delimited; two bytes as a varint
    p[n++] = (pb_byte_t)(key | 0x80);
    p[n++] = (pb_byte_t)(key >> 7);
    if(out->contact_len >= 0x80) {
        p[n++] = (pb_byte_t)(out->contact_len | 0x80);
        p[n++] = (pb_byte_t)(out->contact_len >> 7);
    } else {
        p[n++] = (pb_byte_t)out->contact_len;
    }
    memcpy(p + n, out->text, out->contact_len);
    packet->decoded.payload.size = (pb_size_t)(n + out->contact_len);
    bool sent = mt_proto_send(proto);
    FURI_LOG_I(TAG, "contact %08lx: %s", out->to, sent ? "given to the radio" : "not sent");
}

// A reading from a sensor this radio speaks for: its own environment telemetry, to all.
static void mt_proto_send_env(MtProto* proto) {
    MtModel* model = proto->model;
    mt_model_lock(model);
    uint8_t hop_limit = model->hop_limit;
    mt_model_unlock(model);

    memset(&proto->telemetry, 0, sizeof(proto->telemetry));
    uint32_t local = furi_hal_rtc_get_timestamp();
    if(proto->clock_offset_known && local >= MT_CLOCK_SANE) {
        proto->telemetry.time = (uint32_t)((int64_t)local - proto->clock_offset_s);
    }
    proto->telemetry.which_variant = meshtastic_Telemetry_environment_metrics_tag;
    meshtastic_EnvironmentMetrics* env = &proto->telemetry.variant.environment_metrics;
    env->has_temperature = true;
    env->temperature = (float)proto->env_temperature_c10 / 10.0f;
    if(proto->env_humidity != 0xFF) {
        env->has_relative_humidity = true;
        env->relative_humidity = (float)proto->env_humidity;
    }

    meshtastic_MeshPacket* packet = mt_proto_new_packet(proto, MT_BROADCAST, 0);
    packet->hop_limit = hop_limit;
    packet->decoded.portnum = meshtastic_PortNum_TELEMETRY_APP;
    pb_ostream_t out = pb_ostream_from_buffer(
        packet->decoded.payload.bytes, sizeof(packet->decoded.payload.bytes));
    if(!pb_encode(&out, meshtastic_Telemetry_fields, &proto->telemetry)) return;
    packet->decoded.payload.size = (pb_size_t)out.bytes_written;
    bool sent = mt_proto_send(proto);
    mt_model_lock(model);
    model->last_mesh_tx_tick = furi_get_tick();
    mt_model_unlock(model);
    FURI_LOG_I(
        TAG, "environment: %d/10 C%s", proto->env_temperature_c10, sent ? "" : " (not sent)");
}

// Asks the radio for its ringtone. The answer is an ADMIN_APP packet from itself.
static void mt_proto_request_ringtone(MtProto* proto, uint32_t my_node_num) {
    meshtastic_MeshPacket* packet = mt_proto_new_packet(proto, my_node_num, 0);
    packet->decoded.portnum = meshtastic_PortNum_ADMIN_APP;
    packet->decoded.want_response = true;
    packet->decoded.payload.bytes[0] = (MT_ADMIN_GET_RINGTONE_REQUEST << 3) | 0; // varint
    packet->decoded.payload.bytes[1] = 1; // true
    packet->decoded.payload.size = 2;
    mt_proto_send(proto);
}

static void mt_proto_send_outgoing(MtProto* proto, const MtOutgoing* out) {
    MtModel* model = proto->model;
    mt_model_lock(model);
    uint8_t hop_limit = model->hop_limit;
    uint32_t my_node_num = model->my_node_num;
    mt_model_unlock(model);

    if(out->contact_len) {
        mt_proto_send_contact(proto, out, my_node_num);
        return;
    }

    meshtastic_MeshPacket* packet = mt_proto_new_packet(proto, out->to, out->channel);
    packet->want_ack = true;
    packet->hop_limit = hop_limit;
    packet->decoded.portnum = meshtastic_PortNum_TEXT_MESSAGE_APP;
    // On the air an emoji is UTF-8 again. (proto->text is as long as a payload, and one.)
    size_t len = mt_emoji_expand(proto->text, sizeof(proto->text), out->text);
    memcpy(packet->decoded.payload.bytes, proto->text, len);
    packet->decoded.payload.size = (pb_size_t)len;
    uint32_t id = packet->id;
    bool sent = mt_proto_send(proto);
    mt_model_lock(proto->model);
    proto->model->last_mesh_tx_tick = furi_get_tick();
    mt_model_unlock(proto->model);

    mt_model_lock(model);
    MtMessage* message = mt_model_message_add(model, out->text);
    message->id = id;
    message->status = sent ? MtMessageSending : MtMessageFailed;
    message->from = my_node_num;
    message->to = out->to;
    message->channel = out->channel;
    message->rx_time = mt_model_now(model);
    mt_model_unlock(model);
    FURI_LOG_I(TAG, "text to %08lx ch %u, id %08lx", out->to, out->channel, id);
    if(proto->changed_cb) proto->changed_cb(proto->changed_ctx);
}

// A traceroute request: an empty RouteDiscovery that every node on the way adds itself to.
static void mt_proto_send_trace(MtProto* proto, uint32_t to) {
    MtModel* model = proto->model;
    mt_model_lock(model);
    uint8_t hop_limit = model->hop_limit;
    mt_model_unlock(model);

    meshtastic_MeshPacket* packet = mt_proto_new_packet(proto, to, 0);
    packet->want_ack = true;
    packet->hop_limit = hop_limit;
    packet->decoded.portnum = meshtastic_PortNum_TRACEROUTE_APP;
    packet->decoded.want_response = true;
    uint32_t id = packet->id;
    bool sent = mt_proto_send(proto);
    mt_model_lock(proto->model);
    proto->model->last_mesh_tx_tick = furi_get_tick();
    mt_model_unlock(proto->model);

    mt_model_lock(model);
    memset(&model->trace, 0, sizeof(model->trace));
    model->trace.state = sent ? MtTraceWaiting : MtTraceFailed;
    model->trace.to = to;
    model->trace.id = id;
    model->trace.started_tick = furi_get_tick();
    mt_model_unlock(model);
    FURI_LOG_I(TAG, "traceroute to %08lx, id %08lx", to, id);
    if(proto->changed_cb) proto->changed_cb(proto->changed_ctx);
}

// An AdminMessage to the radio itself, already encoded.
static bool
    mt_proto_send_admin(MtProto* proto, uint32_t my_node_num, const uint8_t* admin, size_t len) {
    meshtastic_MeshPacket* packet = mt_proto_new_packet(proto, my_node_num, 0);
    packet->decoded.portnum = meshtastic_PortNum_ADMIN_APP;
    if(len > sizeof(packet->decoded.payload.bytes)) return false;
    memcpy(packet->decoded.payload.bytes, admin, len);
    packet->decoded.payload.size = (pb_size_t)len;
    return mt_proto_send(proto);
}

// A plan from a channel link: begin, each channel, the LoRa settings, commit.
static void
    mt_proto_send_channels(MtProto* proto, const MtChannelPlan* plan, uint32_t my_node_num) {
    uint8_t admin[8 + 8 + MT_CHANNEL_LORA_LEN + MT_CHANNEL_SETTINGS_LEN];
    size_t n = mt_pb_put_key(admin, MT_ADMIN_BEGIN_EDIT, 0, 0);
    admin[n++] = 1;
    bool ok = mt_proto_send_admin(proto, my_node_num, admin, n);

    for(uint8_t i = 0; i < plan->count && ok; i++) {
        const MtChannelWrite* write = &plan->writes[i];
        // Channel: index = 1, settings = 2, role = 3.
        uint8_t channel[8 + MT_CHANNEL_SETTINGS_LEN];
        size_t c = 0;
        channel[c++] = 0x08;
        channel[c++] = write->index;
        if(write->role != MT_CHANNEL_DISABLED) {
            c += mt_pb_put_key(channel + c, 2, 2, write->settings.len);
            memcpy(channel + c, write->settings.bytes, write->settings.len);
            c += write->settings.len;
            channel[c++] = 0x18;
            channel[c++] = write->role;
        }
        n = mt_pb_put_key(admin, MT_ADMIN_SET_CHANNEL, 2, (uint32_t)c);
        memcpy(admin + n, channel, c);
        furi_delay_ms(MT_ADMIN_BATCH_GAP_MS);
        ok = mt_proto_send_admin(proto, my_node_num, admin, n + c);
    }
    if(plan->lora_len && ok) {
        uint8_t config[4 + MT_CHANNEL_LORA_LEN];
        size_t c = mt_pb_put_key(config, MT_CONFIG_LORA, 2, plan->lora_len);
        memcpy(config + c, plan->lora, plan->lora_len);
        c += plan->lora_len;
        n = mt_pb_put_key(admin, MT_ADMIN_SET_CONFIG, 2, (uint32_t)c);
        memcpy(admin + n, config, c);
        furi_delay_ms(MT_ADMIN_BATCH_GAP_MS);
        ok = mt_proto_send_admin(proto, my_node_num, admin, n + c);
    }
    n = mt_pb_put_key(admin, MT_ADMIN_COMMIT_EDIT, 0, 0);
    admin[n++] = 1;
    furi_delay_ms(MT_ADMIN_BATCH_GAP_MS);
    ok = mt_proto_send_admin(proto, my_node_num, admin, n) && ok;
    FURI_LOG_I(
        TAG,
        "channels: %u written%s%s",
        plan->count,
        plan->lora_len ? ", LoRa settings too" : "",
        ok ? "" : " (not all sent)");
    // What the radio has now. (One that restarts for its LoRa settings says so itself,
    // and is read again then.)
    furi_delay_ms(MT_ADMIN_BATCH_GAP_MS);
    mt_proto_send_want_config(proto);
}

// The speaker is wanted and the radio's External Notification module does not alert on
// messages and the bell: it is told to, with everything else in its settings as it was.
static void mt_proto_send_extnotif(MtProto* proto, uint32_t my_node_num) {
    uint8_t admin[8 + meshtastic_ModuleConfig_ExternalNotificationConfig_size];
    uint8_t config[meshtastic_ModuleConfig_ExternalNotificationConfig_size];
    proto->extnotif.enabled = true;
    proto->extnotif.alert_message = true;
    proto->extnotif.alert_bell = true;
    pb_ostream_t out = pb_ostream_from_buffer(config, sizeof(config));
    if(!pb_encode(
           &out, meshtastic_ModuleConfig_ExternalNotificationConfig_fields, &proto->extnotif)) {
        return;
    }
    // ModuleConfig.external_notification inside AdminMessage.set_module_config.
    size_t inner = mt_pb_put_key(
        admin + 4,
        meshtastic_ModuleConfig_external_notification_tag,
        2,
        (uint32_t)out.bytes_written);
    memcpy(admin + 4 + inner, config, out.bytes_written);
    inner += out.bytes_written;
    uint8_t key[4];
    size_t key_len = mt_pb_put_key(key, MT_ADMIN_SET_MODULE_CONFIG, 2, (uint32_t)inner);
    memmove(admin + key_len, admin + 4, inner);
    memcpy(admin, key, key_len);
    proto->extnotif_set = mt_proto_send_admin(proto, my_node_num, admin, key_len + inner);
    FURI_LOG_I(TAG, "External Notification: alerts switched on");
}

// Gives the radio the time: AdminMessage.set_time_only, to itself.
static void mt_proto_send_time(MtProto* proto, uint32_t my_node_num) {
    uint32_t local = furi_hal_rtc_get_timestamp();
    if(!proto->clock_enabled || !proto->clock_offset_known || local < MT_CLOCK_SANE) return;
    uint32_t utc = (uint32_t)((int64_t)local - proto->clock_offset_s);

    meshtastic_MeshPacket* packet = mt_proto_new_packet(proto, my_node_num, 0);
    packet->decoded.portnum = meshtastic_PortNum_ADMIN_APP;
    pb_byte_t* p = packet->decoded.payload.bytes;
    uint32_t key = (MT_ADMIN_SET_TIME_ONLY << 3) | 5; // 32-bit; two bytes as a varint
    p[0] = (pb_byte_t)(key | 0x80);
    p[1] = (pb_byte_t)(key >> 7);
    p[2] = (pb_byte_t)utc;
    p[3] = (pb_byte_t)(utc >> 8);
    p[4] = (pb_byte_t)(utc >> 16);
    p[5] = (pb_byte_t)(utc >> 24);
    packet->decoded.payload.size = 6;
    proto->clock_sent = mt_proto_send(proto);
    FURI_LOG_I(
        TAG, "radio clock set to %lu (the Flipper's, %ld s off UTC)", utc, proto->clock_offset_s);
}

// A packet the radio stamped with its own clock: how far the Flipper's is from it. A
// packet that waited in the radio makes the difference look bigger, so the smallest counts.
static void mt_proto_clock_sample(MtProto* proto, uint32_t rx_time) {
    uint32_t local = furi_hal_rtc_get_timestamp();
    if(rx_time < MT_CLOCK_SANE || local < MT_CLOCK_SANE) return;
    int64_t diff = (int64_t)local - rx_time;
    if(diff > MT_CLOCK_OFFSET_MAX + 3600 || diff < -MT_CLOCK_OFFSET_MAX) return;
    if(!proto->clock_samples || diff < proto->clock_diff_min)
        proto->clock_diff_min = (int32_t)diff;
    if(proto->clock_samples < MT_CLOCK_SAMPLES) proto->clock_samples++;
    if(proto->clock_samples < MT_CLOCK_SAMPLES) return;
    // To the quarter hour: time zones are that coarse, and the clocks a little apart.
    int32_t rounded = proto->clock_diff_min >= 0 ? (proto->clock_diff_min + 450) / 900 * 900 :
                                                   -((-proto->clock_diff_min + 450) / 900 * 900);
    proto->model->clock_offset_learned = true;
    proto->model->clock_offset_s = rounded;
}

static void mt_proto_send_heartbeat(MtProto* proto) {
    memset(&proto->to_radio, 0, sizeof(proto->to_radio));
    proto->to_radio.which_payload_variant = meshtastic_ToRadio_heartbeat_tag;
    proto->to_radio.heartbeat.nonce = ++proto->heartbeat_nonce;
    mt_proto_send(proto);
    proto->last_heartbeat = furi_get_tick();
}

/* ---------- receiving ---------- */

static void mt_copy_str(char* dst, size_t dst_size, const char* src) {
    strncpy(dst, src, dst_size - 1);
    dst[dst_size - 1] = '\0';
}

// A position counts when it has both coordinates and is not the 0, 0 of "no fix".
static void mt_apply_position(MtNode* node, const meshtastic_Position* p) {
    if(!p->has_latitude_i || !p->has_longitude_i) return;
    if(p->latitude_i == 0 && p->longitude_i == 0) return;
    node->has_position = true;
    node->latitude_i = p->latitude_i;
    node->longitude_i = p->longitude_i;
}

static void mt_apply_device_metrics(MtNode* node, const meshtastic_DeviceMetrics* m) {
    if(m->has_battery_level) {
        node->battery_level = (uint8_t)MIN(m->battery_level, 101u);
        node->metrics |= MT_METRIC_BATTERY;
    }
    if(m->has_voltage) {
        node->voltage = m->voltage;
        node->metrics |= MT_METRIC_VOLTAGE;
    }
    if(m->has_channel_utilization) {
        node->channel_utilization = m->channel_utilization;
        node->metrics |= MT_METRIC_CH_UTIL;
    }
    if(m->has_air_util_tx) {
        node->air_util_tx = m->air_util_tx;
        node->metrics |= MT_METRIC_AIR_UTIL;
    }
}

static void mt_apply_env_metrics(MtNode* node, const meshtastic_EnvironmentMetrics* m) {
    if(m->has_temperature) {
        node->temperature = m->temperature;
        node->metrics |= MT_METRIC_TEMPERATURE;
    }
    if(m->has_relative_humidity) {
        node->relative_humidity = m->relative_humidity;
        node->metrics |= MT_METRIC_HUMIDITY;
    }
    if(m->has_barometric_pressure) {
        node->barometric_pressure = m->barometric_pressure;
        node->metrics |= MT_METRIC_PRESSURE;
    }
}

// The short name as the emoji-drawing screens show it: kept only when it has an emoji.
static void mt_apply_short_emoji(MtModel* model, MtNode* node, const char* short_utf8) {
    char name[MT_SHORT_NAME_LEN];
    size_t len = mt_text_emoji(name, sizeof(name), short_utf8, mt_emoji_lookup, NULL);
    if(!mt_text_has_emoji(name, len)) name[0] = '\0';
    mt_model_set_emoji(model, node, name, NULL);
}

static uint32_t mt_user_hash(const meshtastic_User* user) {
    uint32_t h = 2166136261u;
    for(const char* c = user->short_name; *c; c++)
        h = (h ^ (uint8_t)*c) * 16777619u;
    h = (h ^ 0xFF) * 16777619u;
    for(const char* c = user->long_name; *c; c++)
        h = (h ^ (uint8_t)*c) * 16777619u;
    for(size_t i = 0; i < user->public_key.size; i++) {
        h = (h ^ user->public_key.bytes[i]) * 16777619u;
    }
    return h ? h : 1;
}

static void mt_apply_user(MtModel* model, MtNode* node, const meshtastic_User* user) {
    // The same User again (it comes every few minutes): what it gives is all there already.
    uint32_t user_hash = mt_user_hash(user);
    if(node->user_hash == user_hash) return;
    node->user_hash = user_hash;
    // A name with nothing the fonts can draw (an emoji short name) leaves the id-based
    // one, for the screens that draw only letters.
    char name[MT_LONG_NAME_LEN];
    if(mt_text_ascii(name, MT_SHORT_NAME_LEN, user->short_name)) {
        mt_copy_str(node->short_name, sizeof(node->short_name), name);
    }
    mt_apply_short_emoji(model, node, user->short_name);
    // The key's fingerprint, for comparing in person: the start of its SHA-256.
    if(user->public_key.size == 32) {
        uint8_t hash[32];
        mt_sha256(user->public_key.bytes, 32, hash);
        memcpy(node->key_fp, hash, sizeof(node->key_fp));
        node->has_key = true;
    }
    char long_emoji[MT_LONG_NAME_LEN];
    size_t len =
        mt_text_emoji(long_emoji, sizeof(long_emoji), user->long_name, mt_emoji_lookup, NULL);
    if(!mt_text_has_emoji(long_emoji, len)) long_emoji[0] = '\0';
    mt_model_set_emoji(model, node, NULL, long_emoji);
    if(mt_text_ascii(name, sizeof(name), user->long_name)) {
        mt_copy_str(node->long_name, sizeof(node->long_name), name);
    }
}

static void mt_handle_node_info(MtProto* proto, const meshtastic_NodeInfo* info) {
    MtModel* model = proto->model;
    MtNode* node = mt_model_node_upsert(model, info->num);
    if(info->has_user) mt_apply_user(model, node, &info->user);
    node->favorite = info->is_favorite;
    node->dirty = true;
    if(info->has_user && info->num == model->my_node_num) {
        // SharedContact by hand: node_num = 1, user = 2.
        uint8_t* raw = model->my_contact;
        pb_ostream_t user = pb_ostream_from_buffer(raw + 8, MT_MY_CONTACT_LEN - 8);
        model->my_contact_len = 0;
        if(pb_encode(&user, meshtastic_User_fields, &info->user) && user.bytes_written < 0x80) {
            pb_ostream_t out = pb_ostream_from_buffer(raw, 8);
            if(pb_encode_tag(&out, PB_WT_VARINT, 1) && pb_encode_varint(&out, info->num) &&
               pb_encode_tag(&out, PB_WT_STRING, 2) &&
               pb_encode_varint(&out, user.bytes_written)) {
                memmove(raw + out.bytes_written, raw + 8, user.bytes_written);
                model->my_contact_len = (uint16_t)(out.bytes_written + user.bytes_written);
            }
        }
    }
    if(info->last_heard) node->last_heard = info->last_heard;
    node->snr = info->snr;
    node->hops_away = info->has_hops_away ? (int8_t)info->hops_away : -1;
    if(info->has_device_metrics) mt_apply_device_metrics(node, &info->device_metrics);
    if(info->has_position) mt_apply_position(node, &info->position);
    if(model->link != MtLinkReady) model->nodes_received++;
}

// Finds a field in an encoded message without its generated struct. On true, stream
// stands at the field's value (for a string: at its length).
static bool mt_pb_find(pb_istream_t* stream, uint32_t field, pb_wire_type_t type) {
    pb_wire_type_t wire_type;
    uint32_t tag;
    bool eof;
    while(pb_decode_tag(stream, &wire_type, &tag, &eof)) {
        if(tag == field && wire_type == type) return true;
        if(!pb_skip_field(stream, wire_type)) return false;
    }
    return false;
}

// The radio's answer about a packet we sent: delivered, or given up on.
static void mt_handle_routing(MtProto* proto, const meshtastic_Data* data) {
    if(!data->request_id) return;
    pb_istream_t s = pb_istream_from_buffer(data->payload.bytes, data->payload.size);
    uint32_t error = 0;
    // No error_reason at all is a route reply, not an ack.
    if(!mt_pb_find(&s, MT_ROUTING_ERROR_REASON, PB_WT_VARINT)) return;
    if(!pb_decode_varint32(&s, &error)) return;

    if(proto->model->trace.id && data->request_id == proto->model->trace.id) {
        // An ack only says the request is on its way; the route comes on its own.
        if(error && proto->model->trace.state == MtTraceWaiting) {
            proto->model->trace.state = MtTraceFailed;
        }
        return;
    }

    MtModel* model = proto->model;
    for(uint16_t i = 0; i < model->message_count; i++) {
        MtMessage* message = mt_model_message_at(model, i);
        if(message->id == data->request_id && message->status == MtMessageSending) {
            message->status = error ? MtMessageFailed : MtMessageDelivered;
            FURI_LOG_I(TAG, "id %08lx: %s", message->id, error ? "failed" : "delivered");
            break;
        }
    }
}

// The radio's own canned messages, from its answer to mt_proto_request_canned.
// A string field of an admin answer, into proto->text. False when it is not that answer.
static bool mt_admin_string(MtProto* proto, const meshtastic_Data* data, uint32_t field) {
    pb_istream_t s = pb_istream_from_buffer(data->payload.bytes, data->payload.size);
    pb_istream_t sub;
    if(!mt_pb_find(&s, field, PB_WT_STRING)) return false;
    if(!pb_make_string_substream(&s, &sub)) return false;
    size_t len = sub.bytes_left;
    if(len > sizeof(proto->text) - 1) len = sizeof(proto->text) - 1;
    bool ok = pb_read(&sub, (pb_byte_t*)proto->text, len);
    proto->text[ok ? len : 0] = '\0';
    pb_close_string_substream(&s, &sub);
    return ok;
}

static void mt_handle_admin(MtProto* proto, const meshtastic_Data* data) {
    if(mt_admin_string(proto, data, MT_ADMIN_GET_RINGTONE_RESPONSE)) {
        mt_text_ascii(proto->model->ringtone, sizeof(proto->model->ringtone), proto->text);
        FURI_LOG_I(TAG, "ringtone: %u characters", strlen(proto->model->ringtone));
        return;
    }
    pb_istream_t s = pb_istream_from_buffer(data->payload.bytes, data->payload.size);
    pb_istream_t sub;
    if(!mt_pb_find(&s, MT_ADMIN_GET_CANNED_RESPONSE, PB_WT_STRING)) return;
    if(!pb_make_string_substream(&s, &sub)) return;
    size_t len = sub.bytes_left;
    if(len > sizeof(proto->text) - 1) len = sizeof(proto->text) - 1;
    bool ok = pb_read(&sub, (pb_byte_t*)proto->text, len);
    proto->text[ok ? len : 0] = '\0';
    pb_close_string_substream(&s, &sub);

    // A radio with an empty list keeps the default one here. (Sanitised in place: the
    // output never runs ahead of the input.)
    if(mt_text_emoji(proto->text, sizeof(proto->text), proto->text, mt_emoji_lookup, NULL) &&
       mt_text_list_count(proto->text, '|')) {
        mt_copy_str(proto->model->canned, sizeof(proto->model->canned), proto->text);
        FURI_LOG_I(TAG, "canned: %u messages", mt_text_list_count(proto->text, '|'));
    }
}

static void mt_apply_reaction(MtModel* model, uint32_t reply_id, const char* emoji_utf8) {
    for(uint16_t i = 0; i < model->message_count; i++) {
        MtMessage* message = mt_model_message_at(model, i);
        if(message->id != reply_id) continue;
        if(message->reaction_count < UINT16_MAX) message->reaction_count++;
        FURI_LOG_I(TAG, "reaction to %08lx: %u now", reply_id, message->reaction_count);
        // Which emoji: one the app has no picture for is counted and not shown.
        char pair[4];
        uint16_t index;
        mt_text_emoji(pair, sizeof(pair), emoji_utf8, mt_emoji_lookup, NULL);
        if(!mt_text_emoji_at(pair, &index)) return;
        for(uint8_t r = 0; r < MT_MESSAGE_REACTIONS; r++) {
            if(message->reactions[r] == index + 1) return;
            if(!message->reactions[r]) {
                message->reactions[r] = index + 1;
                return;
            }
        }
        return;
    }
}

static void mt_handle_packet(MtProto* proto, const meshtastic_MeshPacket* packet) {
    if(packet->which_payload_variant != meshtastic_MeshPacket_decoded_tag) return;
    const meshtastic_Data* data = &packet->decoded;
    MtModel* model = proto->model;

    MtNode* node = mt_model_node_upsert(model, packet->from);
    if(packet->rx_time) node->last_heard = packet->rx_time;
    // The quarter hour of the Flipper's day it was heard in, for the crowd gauge.
    uint32_t local = furi_hal_rtc_get_timestamp();
    uint16_t day = (uint16_t)(local / 86400);
    uint32_t bin = (local % 86400) / 900;
    if(node->day != day) {
        memset(node->bins, 0, sizeof(node->bins));
        node->day = day;
    }
    node->bins[bin / 8] |= (uint8_t)(1 << (bin % 8));
    node->dirty = true;
    if(packet->from != model->my_node_num) {
        if(model->link == MtLinkReady) mt_proto_clock_sample(proto, packet->rx_time);
        node->snr = packet->rx_snr;
        if(packet->hop_start >= packet->hop_limit && packet->hop_start) {
            node->hops_away = (int8_t)(packet->hop_start - packet->hop_limit);
            // Heard straight: a friend away until now has come near.
            uint32_t now = packet->rx_time ? packet->rx_time : mt_model_now(model);
            if(node->hops_away == 0) {
                if((mt_model_is_friend(model, node->num) || node->favorite) &&
                   (!node->last_direct || now - node->last_direct > MT_FRIEND_AWAY_SECONDS)) {
                    model->friend_near = node->num;
                    model->friend_near_tick = furi_get_tick();
                }
                node->last_direct = now;
            }
        }
        model->last_packet_tick = furi_get_tick();
    }

    switch(data->portnum) {
    case meshtastic_PortNum_TELEMETRY_APP: {
        pb_istream_t s = pb_istream_from_buffer(data->payload.bytes, data->payload.size);
        memset(&proto->telemetry, 0, sizeof(proto->telemetry));
        if(!pb_decode_ex(&s, meshtastic_Telemetry_fields, &proto->telemetry, PB_DECODE_NOINIT)) {
            model->decode_errors++;
            break;
        }
        const meshtastic_Telemetry* t = &proto->telemetry;
        if(t->which_variant == meshtastic_Telemetry_device_metrics_tag) {
            mt_apply_device_metrics(node, &t->variant.device_metrics);
        } else if(t->which_variant == meshtastic_Telemetry_environment_metrics_tag) {
            mt_apply_env_metrics(node, &t->variant.environment_metrics);
        } else if(
            t->which_variant == meshtastic_Telemetry_local_stats_tag &&
            packet->from == model->my_node_num) {
            const meshtastic_LocalStats* l = &t->variant.local_stats;
            model->local.valid = true;
            model->local.uptime_seconds = l->uptime_seconds;
            model->local.channel_utilization = l->channel_utilization;
            model->local.air_util_tx = l->air_util_tx;
            model->local.num_packets_tx = l->num_packets_tx;
            model->local.num_packets_rx = l->num_packets_rx;
            model->local.num_packets_rx_bad = l->num_packets_rx_bad;
            model->local.num_online_nodes = l->num_online_nodes;
            model->local.num_total_nodes = l->num_total_nodes;
        }
        break;
    }
    case meshtastic_PortNum_POSITION_APP: {
        pb_istream_t s = pb_istream_from_buffer(data->payload.bytes, data->payload.size);
        memset(&proto->position, 0, sizeof(proto->position));
        if(pb_decode_ex(&s, meshtastic_Position_fields, &proto->position, PB_DECODE_NOINIT)) {
            mt_apply_position(node, &proto->position);
        } else {
            model->decode_errors++;
        }
        break;
    }
    case meshtastic_PortNum_NODEINFO_APP: {
        pb_istream_t s = pb_istream_from_buffer(data->payload.bytes, data->payload.size);
        memset(&proto->user, 0, sizeof(proto->user));
        if(pb_decode_ex(&s, meshtastic_User_fields, &proto->user, PB_DECODE_NOINIT)) {
            mt_apply_user(model, node, &proto->user);
        } else {
            model->decode_errors++;
        }
        break;
    }
    case meshtastic_PortNum_TRACEROUTE_APP: {
        MtTrace* trace = &model->trace;
        if(trace->state != MtTraceWaiting || data->request_id != trace->id) break;
        pb_istream_t s = pb_istream_from_buffer(data->payload.bytes, data->payload.size);
        memset(&proto->route, 0, sizeof(proto->route));
        if(!pb_decode_ex(&s, meshtastic_RouteDiscovery_fields, &proto->route, PB_DECODE_NOINIT)) {
            model->decode_errors++;
            break;
        }
        const meshtastic_RouteDiscovery* r = &proto->route;
        trace->route_count = (uint8_t)r->route_count;
        trace->snr_towards_count = (uint8_t)r->snr_towards_count;
        trace->route_back_count = (uint8_t)r->route_back_count;
        trace->snr_back_count = (uint8_t)r->snr_back_count;
        memcpy(trace->route, r->route, sizeof(trace->route));
        memcpy(trace->snr_towards, r->snr_towards, sizeof(trace->snr_towards));
        memcpy(trace->route_back, r->route_back, sizeof(trace->route_back));
        memcpy(trace->snr_back, r->snr_back, sizeof(trace->snr_back));
        trace->state = MtTraceDone;
        break;
    }
    case meshtastic_PortNum_DETECTION_SENSOR_APP:
    case meshtastic_PortNum_TEXT_MESSAGE_APP: {
        // (A Detection Sensor's alert is a text of its own port: a message like any
        // other here, marked as what it is.)
        memcpy(proto->text, data->payload.bytes, data->payload.size);
        proto->text[data->payload.size] = '\0';
        // A tapback (an emoji put on another message) is not a message of its own: it
        // goes on the one it answers, when that one is still kept.
        if(data->emoji) {
            if(data->reply_id) mt_apply_reaction(model, data->reply_id, proto->text);
            break;
        }
        // (Made drawable in place: the result is never longer, and no more than a message.)
        if(!mt_text_emoji(proto->text, MT_MESSAGE_LEN, proto->text, mt_emoji_lookup, NULL)) {
            // Nothing the fonts can draw: emoji, or a script they do not have.
            mt_copy_str(proto->text, sizeof(proto->text), "(emoji)");
        }
        MtMessage* message = mt_model_message_add(model, proto->text);
        message->id = packet->id;
        message->from = packet->from;
        message->to = packet->to;
        message->channel = packet->channel;
        message->rx_time = packet->rx_time ? packet->rx_time : mt_model_now(model);
        message->bell = memchr(data->payload.bytes, 0x07, data->payload.size) != NULL;
        // (its "state: 1" reports come on a timer: a message, but no alarm)
        message->sensor = data->portnum == meshtastic_PortNum_DETECTION_SENSOR_APP &&
                          !mt_text_is_sensor_state(data->payload.bytes, data->payload.size);
        if(packet->to == model->my_node_num) model->last_direct_message_tick = furi_get_tick();
        break;
    }
    case meshtastic_PortNum_ROUTING_APP:
        mt_handle_routing(proto, data);
        break;
    case meshtastic_PortNum_ADMIN_APP:
        if(packet->from == model->my_node_num) mt_handle_admin(proto, data);
        break;
    default:
        break;
    }
}

static void mt_proto_handle_frame(MtProto* proto, const uint8_t* buf, size_t len) {
    meshtastic_FromRadio* fr = &proto->from_radio;
    memset(fr, 0, sizeof(*fr));
    pb_istream_t stream = pb_istream_from_buffer(buf, len);
    // Zeroed just now, which is every default proto3 has: no need for nanopb to do it again.
    uint32_t t_pb = mt_prof_start();
    bool ok = pb_decode_ex(&stream, meshtastic_FromRadio_fields, fr, PB_DECODE_NOINIT);
    mt_prof_end(MtProfPbDecode, t_pb);
    bool synced = false;
    uint32_t t_handle = mt_prof_start();

    MtModel* model = proto->model;
    mt_model_lock(model);
    model->frames++;
    model->last_frame_tick = furi_get_tick();
    if(!ok) {
        model->decode_errors++;
        mt_model_unlock(model);
        FURI_LOG_W(TAG, "decode: %s", PB_GET_ERROR(&stream));
        return;
    }
    if(model->link == MtLinkNoRadio) model->link = MtLinkSyncing;

    switch(fr->which_payload_variant) {
    case meshtastic_FromRadio_my_info_tag:
        model->my_node_num = fr->my_info.my_node_num;
        break;
    case meshtastic_FromRadio_moduleConfig_tag:
        if(fr->moduleConfig.which_payload_variant ==
           meshtastic_ModuleConfig_external_notification_tag) {
            proto->extnotif = fr->moduleConfig.payload_variant.external_notification;
            model->extnotif_known = true;
            model->extnotif_alerts = proto->extnotif.enabled && proto->extnotif.alert_message &&
                                     proto->extnotif.alert_bell;
        }
        break;
    case meshtastic_FromRadio_metadata_tag:
        mt_copy_str(
            model->firmware_version,
            sizeof(model->firmware_version),
            fr->metadata.firmware_version);
        break;
    case meshtastic_FromRadio_node_info_tag:
        mt_handle_node_info(proto, &fr->node_info);
        break;
    case meshtastic_FromRadio_channel_tag: {
        const meshtastic_Channel* channel = &fr->channel;
        if(channel->index >= 0 && channel->index < MT_MAX_CHANNELS) {
            char* name = model->channels[channel->index];
            name[0] = '\0';
            if(channel->has_settings && channel->role != meshtastic_Channel_Role_DISABLED) {
                mt_text_ascii(name, MT_CHANNEL_NAME_LEN, channel->settings.name);
            }
            // And whole, for channel links.
            MtChannelSettings* kept = &model->channel_settings[channel->index];
            pb_ostream_t out = pb_ostream_from_buffer(kept->bytes, sizeof(kept->bytes));
            kept->len = 0;
            model->channel_roles[channel->index] = MT_CHANNEL_DISABLED;
            if(channel->has_settings && channel->role != meshtastic_Channel_Role_DISABLED &&
               pb_encode(&out, meshtastic_ChannelSettings_fields, &channel->settings)) {
                kept->len = (uint8_t)out.bytes_written;
                model->channel_roles[channel->index] = (uint8_t)channel->role;
            }
        }
        break;
    }
    case meshtastic_FromRadio_config_tag:
        if(fr->config.which_payload_variant == meshtastic_Config_lora_tag) {
            pb_ostream_t out = pb_ostream_from_buffer(model->lora, sizeof(model->lora));
            model->lora_len =
                pb_encode(
                    &out, meshtastic_Config_LoRaConfig_fields, &fr->config.payload_variant.lora) ?
                    (uint8_t)out.bytes_written :
                    0;
        }
        if(fr->config.which_payload_variant == meshtastic_Config_lora_tag &&
           fr->config.payload_variant.lora.hop_limit >= 1 &&
           fr->config.payload_variant.lora.hop_limit <= 7) {
            model->hop_limit = (uint8_t)fr->config.payload_variant.lora.hop_limit;
        }
        break;
    case meshtastic_FromRadio_config_complete_id_tag:
        if(fr->config_complete_id == proto->config_nonce) {
            synced = true;
            model->link = MtLinkReady;
            model->synced_once = true;
            proto->last_sync_done = furi_get_tick();
            FURI_LOG_I(TAG, "synced, %u nodes", model->node_count);
        }
        break;
    case meshtastic_FromRadio_packet_tag:
        mt_handle_packet(proto, &fr->packet);
        break;
    case meshtastic_FromRadio_rebooted_tag:
        // The radio restarted: its API state is gone, so sync again. So is its clock.
        model->link = MtLinkSyncing;
        proto->clock_sent = false;
        break;
    default:
        break;
    }
    MtLinkState link = model->link;
    uint32_t my_node_num = model->my_node_num;
    mt_model_unlock(model);
    mt_prof_end(MtProfHandle, t_handle);
    {
        MtProfId kind = MtProfHOther;
        if(fr->which_payload_variant == meshtastic_FromRadio_node_info_tag) {
            kind = MtProfHNodeInfo;
        } else if(fr->which_payload_variant == meshtastic_FromRadio_packet_tag) {
            switch(fr->packet.decoded.portnum) {
            case meshtastic_PortNum_TELEMETRY_APP:
                kind = MtProfHTelemetry;
                break;
            case meshtastic_PortNum_POSITION_APP:
                kind = MtProfHPosition;
                break;
            case meshtastic_PortNum_NODEINFO_APP:
                kind = MtProfHNodeInfoPkt;
                break;
            case meshtastic_PortNum_TEXT_MESSAGE_APP:
            case meshtastic_PortNum_DETECTION_SENSOR_APP:
                kind = MtProfHText;
                break;
            default:
                kind = MtProfHOtherPkt;
                break;
            }
        }
        mt_prof_end(kind, t_handle);
    }

    if(fr->which_payload_variant == meshtastic_FromRadio_rebooted_tag && link == MtLinkSyncing) {
        mt_proto_send_want_config(proto);
    }
    // The config stream does not carry the canned messages: ask once it is through.
    if(synced && my_node_num) mt_proto_request_canned(proto, my_node_num);
    if(synced && my_node_num) mt_proto_request_ringtone(proto, my_node_num);
    if(synced && my_node_num && proto->speaker_wanted && !proto->extnotif_set) {
        mt_model_lock(model);
        bool needed = model->extnotif_known && !model->extnotif_alerts;
        mt_model_unlock(model);
        if(needed) mt_proto_send_extnotif(proto, my_node_num);
    }
    if(synced && my_node_num && !proto->clock_sent) mt_proto_send_time(proto, my_node_num);
    if(proto->changed_cb) proto->changed_cb(proto->changed_ctx);
}

// ---- the node store

#define MT_STORE_FLUSH_MS (60 * 1000)

// Whether a node's names are its own (its User has come), not the ones made from its number.
// (An emoji short name leaves the made one in short_name: the emoji or long name tell.)
static bool mt_proto_named(const MtNode* n) {
    char made[MT_LONG_NAME_LEN];
    snprintf(made, sizeof(made), "%04lx", n->num & 0xFFFF);
    if(strcmp(made, n->short_name) != 0 || n->emoji) return true;
    snprintf(made, sizeof(made), "!%08lx", n->num);
    return strcmp(made, n->long_name) != 0;
}

// Call with the model's lock held (for the emoji names).
static void mt_proto_record(const MtModel* model, const MtNode* n, MtStoreRecord* r) {
    memset(r, 0, sizeof(*r));
    r->num = n->num;
    r->last_heard = n->last_heard;
    r->day = n->day;
    memcpy(r->bins, n->bins, sizeof(r->bins));
    r->hops_away = n->hops_away;
    r->snr = (int8_t)n->snr;
    // a name made from the number is no name: not kept over a real one
    if(mt_proto_named(n)) {
        r->flags |= MT_STORE_NAMED;
        memcpy(r->short_name, n->short_name, sizeof(r->short_name));
        memcpy(r->long_name, n->long_name, sizeof(r->long_name));
        const MtEmojiNames* e = n->emoji ? mt_model_emoji(model, n->num) : NULL;
        if(e) {
            memcpy(r->short_emoji, e->short_emoji, sizeof(r->short_emoji));
            memcpy(r->long_emoji, e->long_emoji, sizeof(r->long_emoji));
        }
    }
    if(n->has_position) {
        r->flags |= MT_STORE_HAS_POSITION;
        r->latitude_i = n->latitude_i;
        r->longitude_i = n->longitude_i;
    }
    if(n->favorite) r->flags |= MT_STORE_FAVORITE;
    if(n->has_key) {
        r->flags |= MT_STORE_HAS_KEY;
        memcpy(r->key_fp, n->key_fp, sizeof(r->key_fp));
    }
    r->last_direct = n->last_direct;
    r->metrics = n->metrics;
    r->battery_level = n->battery_level;
    r->voltage = n->voltage;
    r->channel_utilization = n->channel_utilization;
    r->air_util_tx = n->air_util_tx;
    r->temperature = n->temperature;
    r->relative_humidity = n->relative_humidity;
    r->barometric_pressure = n->barometric_pressure;
}

// Call with the model's lock held. What the store knew of a node back in the table, for
// what it has not said again since it came back (what it said since is newer).
static void mt_proto_restore(MtModel* model, MtNode* n, const MtStoreRecord* r) {
    if((r->flags & MT_STORE_NAMED) && !mt_proto_named(n)) {
        memcpy(n->short_name, r->short_name, sizeof(n->short_name));
        n->short_name[sizeof(n->short_name) - 1] = '\0';
        memcpy(n->long_name, r->long_name, sizeof(n->long_name));
        n->long_name[sizeof(n->long_name) - 1] = '\0';
        char short_emoji[MT_SHORT_NAME_LEN], long_emoji[MT_LONG_NAME_LEN];
        memcpy(short_emoji, r->short_emoji, sizeof(short_emoji));
        short_emoji[sizeof(short_emoji) - 1] = '\0';
        memcpy(long_emoji, r->long_emoji, sizeof(long_emoji));
        long_emoji[sizeof(long_emoji) - 1] = '\0';
        mt_model_set_emoji(model, n, short_emoji, long_emoji);
    }
    if((r->flags & MT_STORE_HAS_POSITION) && !n->has_position) {
        n->has_position = true;
        n->latitude_i = r->latitude_i;
        n->longitude_i = r->longitude_i;
    }
    if((r->flags & MT_STORE_HAS_KEY) && !n->has_key) {
        n->has_key = true;
        memcpy(n->key_fp, r->key_fp, sizeof(n->key_fp));
    }
    if(r->flags & MT_STORE_FAVORITE) n->favorite = true;
    if(!n->last_heard) {
        n->last_heard = r->last_heard;
        n->hops_away = r->hops_away;
        n->snr = r->snr;
    }
    if(r->last_direct > n->last_direct) n->last_direct = r->last_direct;
    uint8_t missing = r->metrics & ~n->metrics;
    if(missing & MT_METRIC_BATTERY) n->battery_level = r->battery_level;
    if(missing & MT_METRIC_VOLTAGE) n->voltage = r->voltage;
    if(missing & MT_METRIC_CH_UTIL) n->channel_utilization = r->channel_utilization;
    if(missing & MT_METRIC_AIR_UTIL) n->air_util_tx = r->air_util_tx;
    if(missing & MT_METRIC_TEMPERATURE) n->temperature = r->temperature;
    if(missing & MT_METRIC_HUMIDITY) n->relative_humidity = r->relative_humidity;
    if(missing & MT_METRIC_PRESSURE) n->barometric_pressure = r->barometric_pressure;
    n->metrics |= missing;
    if(r->day >= n->day) {
        if(r->day > n->day) memset(n->bins, 0, sizeof(n->bins));
        for(size_t k = 0; k < sizeof(n->bins); k++)
            n->bins[k] |= r->bins[k];
        n->day = r->day;
    }
}

// Worker thread. What the node table pushed out, what came back, and (now and then) what
// changed, to and from the card. The model's lock is never held across the card's work.
// Card work done in one pass of the worker, at most: each record is a few storage calls
// (a few milliseconds), and the line keeps coming meanwhile. 64 at once held the worker
// for 300 ms, past what the receive buffer holds.
#define MT_STORE_BATCH 4

static void mt_proto_store(MtProto* proto, bool flush) {
    if(!proto->store) return;
    MtModel* model = proto->model;
    uint32_t now = furi_get_tick();
    bool due = now - proto->store_flushed >= furi_ms_to_ticks(MT_STORE_FLUSH_MS);
    // Nothing to do, the usual case: a look without the lock (a stale answer only means
    // the next pass does it).
    if(!flush && !proto->store_flush_wanted && !proto->store_flushing && !due &&
       !model->evicted_count && !model->restore_pending) {
        return;
    }
    MtStoreRecord r;
    MtNode evicted;
    for(;;) {
        mt_model_lock(model);
        bool any = model->evicted_count > 0;
        if(any) {
            evicted = model->evicted[0];
            memmove(&model->evicted[0], &model->evicted[1], sizeof(MtNode) * (MT_MAX_EVICTED - 1));
            model->evicted_count--;
            mt_proto_record(model, &evicted, &r); // (its emoji names are still kept by number)
            mt_model_emoji_release(model, evicted.num);
        }
        mt_model_unlock(model);
        if(!any) break;
        mt_store_file_put(proto->store, &r);
    }
    // A node new to the table: the store may have its names and its place. A few a pass;
    // what is left stays marked for the next.
    mt_model_lock(model);
    bool restore = model->restore_pending;
    model->restore_pending = false;
    mt_model_unlock(model);
    uint8_t got = 0;
    for(uint16_t i = 0; restore; i++) {
        uint32_t num = 0;
        mt_model_lock(model);
        bool more = i < model->node_count;
        if(more && !flush && got >= MT_STORE_BATCH) {
            // (any left: come back for them)
            for(uint16_t k = i; k < model->node_count; k++) {
                if(mt_model_node(model, k)->restore) {
                    model->restore_pending = true;
                    break;
                }
            }
            more = false;
        } else if(more && mt_model_node(model, i)->restore) {
            mt_model_node(model, i)->restore = false;
            num = mt_model_node(model, i)->num;
        }
        mt_model_unlock(model);
        if(!more) break;
        if(!num) continue;
        got++;
        if(!mt_store_file_get(proto->store, num, &r)) continue;
        mt_model_lock(model);
        MtNode* n = mt_model_node_find(model, num);
        if(n) mt_proto_restore(model, n, &r);
        mt_model_unlock(model);
    }
    if(proto->store_flush_wanted) {
        proto->store_flush_wanted = false;
        flush = true;
    }
    if(flush) {
        // All of it now: the app is going, or a scan of the store waits for it.
        proto->store_flushing = false;
    } else if(!proto->store_flushing) {
        if(!due) return;
        proto->store_flushing = true; // a pass over the table, a few records at a time
        proto->store_cursor = 0;
    }
    if(flush) proto->store_cursor = 0;
    proto->store_flushed = now;
    uint8_t put = 0;
    for(;; proto->store_cursor++) {
        if(!flush && put >= MT_STORE_BATCH) return; // the rest on the next passes
        bool dirty = false, more;
        uint16_t i = proto->store_cursor;
        mt_model_lock(model);
        more = i < model->node_count;
        if(more && mt_model_node(model, i)->dirty) {
            mt_model_node(model, i)->dirty = false;
            mt_proto_record(model, mt_model_node(model, i), &r);
            dirty = true;
        }
        mt_model_unlock(model);
        if(!more) break;
        if(dirty) {
            mt_store_file_put(proto->store, &r);
            put++;
        }
    }
    proto->store_flushing = false;
    if(flush) furi_semaphore_release(proto->store_flushed_sem);
}

static void mt_proto_drain_rx(MtProto* proto) {
    uint8_t chunk[64];
    size_t n;
    uint32_t got = 0;
    uint32_t t_drain = mt_prof_start();
    while((n = furi_stream_buffer_receive(proto->rx_stream, chunk, sizeof(chunk), 0)) > 0) {
        got += n;
        for(size_t i = 0; i < n; i++) {
            if(mt_framer_push(&proto->framer, chunk[i])) {
                if(proto->frame_cb) {
                    uint32_t t_cap = mt_prof_start();
                    proto->frame_cb(proto->frame_ctx, proto->framer.buf, proto->framer.len);
                    mt_prof_end(MtProfCapture, t_cap);
                }
                uint32_t t_frame = mt_prof_start();
                mt_proto_handle_frame(proto, proto->framer.buf, proto->framer.len);
                mt_prof_end(MtProfFrame, t_frame);
            }
        }
    }
    if(got) {
        mt_model_lock(proto->model);
        proto->model->rx_bytes += got;
        proto->model->noise_bytes = proto->framer.noise;
        MtLinkState link = proto->model->link;
        mt_model_unlock(proto->model);
        // Keep the No radio screen's byte counters moving.
        if(link == MtLinkNoRadio && proto->changed_cb) proto->changed_cb(proto->changed_ctx);
    }
    if(got) mt_prof_end(MtProfDrain, t_drain);
}

/* ---------- worker ---------- */

static int32_t mt_proto_worker(void* ctx) {
    MtProto* proto = ctx;
    mt_framer_reset(&proto->framer);
    proto->clock_sent = false;
    proto->clock_samples = 0;
    // The node store, before the serial line: while the line is the radio's, the log has
    // no way out.
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FURI_LOG_I(TAG, "node store: opening");
    proto->store = mt_store_file_open(storage);
    FURI_LOG_I(TAG, "node store: %s", proto->store ? "open" : "none");
    proto->store_flushed = furi_get_tick();
    proto->serial = mt_serial_alloc(proto->rx_stream, furi_thread_get_current_id(), MtFlagRx);

    if(!mt_serial_open(proto->serial, proto->baud)) {
        mt_serial_free(proto->serial);
        proto->serial = NULL;
        return -1;
    }

    proto->baud_pending = false;
    mt_model_lock(proto->model);
    proto->model->baud = proto->baud;
    mt_model_unlock(proto->model);

    // The radio may still be booting on fresh 5 V; give it a moment before asking.
    furi_delay_ms(200);
    mt_proto_send_want_config(proto);
    proto->last_heartbeat = furi_get_tick();

    while(true) {
        uint32_t flags = furi_thread_flags_wait(MT_FLAGS_ALL, FuriFlagWaitAny, 1000);
        if(!(flags & FuriFlagError) && (flags & MtFlagStop)) break;
        MT_PROF_COUNT(wakes, 1);

        if(proto->baud_pending) {
            proto->baud_pending = false;
            mt_serial_set_baud(proto->serial, proto->baud);
            mt_framer_reset(&proto->framer);
            mt_model_lock(proto->model);
            proto->model->baud = proto->baud;
            proto->model->link = MtLinkNoRadio; // until a frame comes at the new speed
            mt_model_unlock(proto->model);
            mt_proto_send_want_config(proto);
        }

        mt_proto_drain_rx(proto);
        uint32_t t_store = mt_prof_start();
        mt_proto_store(proto, false);
        mt_prof_end(MtProfStore, t_store);

        if(proto->position_pending) {
            proto->position_pending = false;
            // Position: latitude_i = 1 and longitude_i = 2 (sfixed32), altitude = 3.
            uint8_t position[20];
            size_t n = 0;
            int32_t lat = proto->position_lat_i, lon = proto->position_lon_i;
            position[n++] = (1 << 3) | 5;
            memcpy(position + n, &lat, 4); // little-endian, as protobuf
            n += 4;
            position[n++] = (2 << 3) | 5;
            memcpy(position + n, &lon, 4);
            n += 4;
            if(proto->position_has_alt) {
                position[n++] = 3 << 3;
                // an int32 varint: a negative one takes ten bytes
                uint64_t alt = (uint64_t)(int64_t)proto->position_alt_m;
                do {
                    position[n++] = (uint8_t)((alt & 0x7F) | (alt > 0x7F ? 0x80 : 0));
                    alt >>= 7;
                } while(alt && n < sizeof(position));
            }
            uint8_t admin[24];
            size_t k = mt_pb_put_key(admin, MT_ADMIN_SET_FIXED_POSITION, 2, (uint32_t)n);
            memcpy(admin + k, position, n);
            mt_model_lock(proto->model);
            uint32_t my_node_num = proto->model->my_node_num;
            mt_model_unlock(proto->model);
            bool sent = mt_proto_send_admin(proto, my_node_num, admin, k + n);
            FURI_LOG_I(TAG, "fixed position %ld,%ld: %s", lat, lon, sent ? "sent" : "not sent");
        }

        char* canned = proto->canned_pending;
        if(canned) {
            proto->canned_pending = NULL;
            size_t len = strlen(canned);
            uint8_t* admin = malloc(len + 4);
            size_t k = mt_pb_put_key(admin, MT_ADMIN_SET_CANNED, 2, (uint32_t)len);
            memcpy(admin + k, canned, len);
            mt_model_lock(proto->model);
            uint32_t my_node_num = proto->model->my_node_num;
            mt_model_unlock(proto->model);
            bool sent = mt_proto_send_admin(proto, my_node_num, admin, k + len);
            FURI_LOG_I(TAG, "canned messages: %s", sent ? "sent" : "not sent");
            free(admin);
            free(canned);
        }

        if(proto->env_pending) {
            proto->env_pending = false;
            mt_proto_send_env(proto);
        }

        MtChannelPlan* plan = proto->channel_plan;
        if(plan) {
            mt_model_lock(proto->model);
            uint32_t my_node_num = proto->model->my_node_num;
            mt_model_unlock(proto->model);
            mt_proto_send_channels(proto, plan, my_node_num);
            proto->channel_plan = NULL;
            free(plan);
        }

        uint32_t trace_to = proto->trace_to;
        if(trace_to) {
            proto->trace_to = 0;
            mt_proto_send_trace(proto, trace_to);
        }

        while(furi_message_queue_get(proto->outbox, &proto->outgoing, 0) == FuriStatusOk) {
            mt_proto_send_outgoing(proto, &proto->outgoing);
        }

        uint32_t now = furi_get_tick();
        mt_model_lock(proto->model);
        MtLinkState link = proto->model->link;
        mt_model_unlock(proto->model);

        bool want_sync = !(flags & FuriFlagError) && (flags & MtFlagSync);
        if(link != MtLinkReady) {
            // No answer, or a sync that stalled: ask again.
            if(now - proto->sync_started > MT_SYNC_RETRY_MS) want_sync = true;
        } else if(now - proto->last_sync_done > MT_NODE_REFRESH_MS) {
            want_sync = true;
        }
        // Never start a new report while one is still streaming.
        if(want_sync && (link == MtLinkReady || now - proto->sync_started > MT_SYNC_RETRY_MS)) {
            mt_proto_send_want_config(proto);
        }

        if(now - proto->last_heartbeat > MT_HEARTBEAT_MS) {
            mt_proto_send_heartbeat(proto);
        }
    }

    // Tell the radio we're going, so it stops writing frames nobody will read.
    memset(&proto->to_radio, 0, sizeof(proto->to_radio));
    proto->to_radio.which_payload_variant = meshtastic_ToRadio_disconnect_tag;
    proto->to_radio.disconnect = true;
    mt_proto_send(proto);

    mt_proto_store(proto, true); // all that is known, before the app goes
    mt_store_file_close(proto->store);
    proto->store = NULL;
    furi_record_close(RECORD_STORAGE);
    mt_serial_free(proto->serial);
    proto->serial = NULL;
    FURI_LOG_I(
        TAG,
        "worker stack: %lu of %u bytes never used",
        furi_thread_get_stack_space(furi_thread_get_current_id()),
        MT_WORKER_STACK);
    return 0;
}

MtProto* mt_proto_alloc(MtModel* model, uint32_t baud) {
    MtProto* proto = malloc(sizeof(MtProto));
    memset(proto, 0, sizeof(MtProto));
    proto->model = model;
    proto->baud = baud;
    proto->rx_stream = furi_stream_buffer_alloc(MT_RX_STREAM_SIZE, 1);
    proto->outbox = furi_message_queue_alloc(MT_OUTBOX_SIZE, sizeof(MtOutgoing));
    proto->store_flushed_sem = furi_semaphore_alloc(1, 0);
    proto->thread = furi_thread_alloc_ex("MtProtoWorker", MT_WORKER_STACK, mt_proto_worker, proto);
    return proto;
}

void mt_proto_free(MtProto* proto) {
    furi_check(proto);
    mt_proto_stop(proto);
    furi_thread_free(proto->thread);
    furi_stream_buffer_free(proto->rx_stream);
    furi_message_queue_free(proto->outbox);
    furi_semaphore_free(proto->store_flushed_sem);
    free(proto);
}

void mt_proto_set_changed_callback(MtProto* proto, MtProtoChangedCallback callback, void* context) {
    proto->changed_cb = callback;
    proto->changed_ctx = context;
}

void mt_proto_set_baud(MtProto* proto, uint32_t baud) {
    furi_check(proto);
    if(baud == proto->baud) return;
    proto->baud = baud;
    proto->baud_pending = true;
    FuriThreadId id = furi_thread_get_id(proto->thread);
    if(id) furi_thread_flags_set(id, MtFlagSync);
}

uint32_t mt_proto_worker_stack(void) {
    return MT_WORKER_STACK;
}

uint32_t mt_proto_worker_stack_free(MtProto* proto) {
    FuriThreadId id = furi_thread_get_id(proto->thread);
    return id ? furi_thread_get_stack_space(id) : 0;
}

void mt_proto_start(MtProto* proto) {
    furi_thread_start(proto->thread);
}

void mt_proto_stop(MtProto* proto) {
    if(furi_thread_get_state(proto->thread) == FuriThreadStateStopped) return;
    furi_thread_flags_set(furi_thread_get_id(proto->thread), MtFlagStop);
    furi_thread_join(proto->thread);
}

bool mt_proto_send_text(MtProto* proto, uint32_t to, uint8_t channel, const char* text) {
    if(furi_thread_get_state(proto->thread) == FuriThreadStateStopped) return false;
    MtOutgoing* out = malloc(sizeof(MtOutgoing)); // too big for a GUI thread's stack
    out->to = to;
    out->channel = channel;
    out->contact_len = 0;
    mt_copy_str(out->text, sizeof(out->text), text);
    bool queued = furi_message_queue_put(proto->outbox, out, 0) == FuriStatusOk;
    free(out);
    if(queued) furi_thread_flags_set(furi_thread_get_id(proto->thread), MtFlagTx);
    return queued;
}

bool mt_proto_add_contact(MtProto* proto, const MtContact* contact) {
    if(furi_thread_get_state(proto->thread) == FuriThreadStateStopped) return false;
    if(!contact->raw_len || contact->raw_len > MT_CONTACT_RAW_LEN) return false;
    MtOutgoing* out = malloc(sizeof(MtOutgoing));
    out->to = contact->num;
    out->channel = 0;
    out->contact_len = contact->raw_len;
    memcpy(out->text, contact->raw, contact->raw_len);
    bool queued = furi_message_queue_put(proto->outbox, out, 0) == FuriStatusOk;
    free(out);
    if(!queued) return false;

    // In the list at once, under the names the contact came with.
    MtModel* model = proto->model;
    mt_model_lock(model);
    MtNode* node = mt_model_node_upsert(model, contact->num);
    if(contact->long_name[0]) {
        mt_copy_str(node->long_name, sizeof(node->long_name), contact->long_name);
    }
    if(contact->short_name[0]) {
        mt_copy_str(node->short_name, sizeof(node->short_name), contact->short_name);
    }
    mt_apply_short_emoji(model, node, contact->short_utf8);
    mt_model_unlock(model);
    furi_thread_flags_set(furi_thread_get_id(proto->thread), MtFlagTx);
    return true;
}

bool mt_proto_apply_channels(MtProto* proto, const MtChannelPlan* plan) {
    if(furi_thread_get_state(proto->thread) == FuriThreadStateStopped) return false;
    if(proto->channel_plan) return false;
    MtChannelPlan* copy = malloc(sizeof(MtChannelPlan));
    *copy = *plan;
    proto->channel_plan = copy;
    furi_thread_flags_set(furi_thread_get_id(proto->thread), MtFlagTx);
    return true;
}

void mt_proto_set_canned(MtProto* proto, const char* list) {
    if(furi_thread_get_state(proto->thread) == FuriThreadStateStopped) return;
    char* copy = malloc(MT_MESSAGE_LEN);
    strlcpy(copy, list, MT_MESSAGE_LEN);
    // What the compose list shows: drawable, emoji kept.
    mt_model_lock(proto->model);
    if(!mt_text_emoji(
           proto->model->canned, sizeof(proto->model->canned), copy, mt_emoji_lookup, NULL)) {
        strlcpy(proto->model->canned, "Hi", sizeof(proto->model->canned));
    }
    mt_model_unlock(proto->model);
    char* old = proto->canned_pending;
    proto->canned_pending = copy;
    free(old); // one not yet sent is replaced
    furi_thread_flags_set(furi_thread_get_id(proto->thread), MtFlagTx);
}

void mt_proto_set_position(MtProto* proto, int32_t lat_i, int32_t lon_i, const int32_t* alt_m) {
    if(furi_thread_get_state(proto->thread) == FuriThreadStateStopped) return;
    proto->position_lat_i = lat_i;
    proto->position_lon_i = lon_i;
    proto->position_has_alt = alt_m != NULL;
    proto->position_alt_m = alt_m ? *alt_m : 0;
    proto->position_pending = true;
    mt_model_lock(proto->model);
    MtNode* me = mt_model_my_node(proto->model);
    if(me) {
        me->has_position = true;
        me->latitude_i = lat_i;
        me->longitude_i = lon_i;
    }
    mt_model_unlock(proto->model);
    furi_thread_flags_set(furi_thread_get_id(proto->thread), MtFlagTx);
}

void mt_proto_send_environment(MtProto* proto, int16_t temperature_c10, uint8_t humidity) {
    if(furi_thread_get_state(proto->thread) == FuriThreadStateStopped) return;
    proto->env_temperature_c10 = temperature_c10;
    proto->env_humidity = humidity;
    proto->env_pending = true;
    furi_thread_flags_set(furi_thread_get_id(proto->thread), MtFlagTx);
}

void mt_proto_store_scan(
    MtProto* proto,
    void (*callback)(void* context, const MtStoreRecord* record),
    void* context) {
    if(furi_thread_get_state(proto->thread) == FuriThreadStateStopped || !proto->store) return;
    // What the table has heard since the last write goes to the card first.
    furi_semaphore_acquire(proto->store_flushed_sem, 0); // an old one given and not taken
    proto->store_flush_wanted = true;
    furi_thread_flags_set(furi_thread_get_id(proto->thread), MtFlagTx);
    furi_semaphore_acquire(proto->store_flushed_sem, furi_ms_to_ticks(3000));
    mt_store_file_scan(proto->store, callback, context);
}

void mt_proto_set_frame_callback(MtProto* proto, MtProtoFrameCallback callback, void* context) {
    proto->frame_cb = callback;
    proto->frame_ctx = context;
}

void mt_proto_set_speaker(MtProto* proto, bool wanted) {
    proto->speaker_wanted = wanted;
    // Switched on while connected: a sync shows what the radio has, and sets it.
    if(wanted) mt_proto_request_sync(proto);
}

void mt_proto_set_clock(MtProto* proto, bool enabled, bool offset_known, int32_t offset_s) {
    proto->clock_offset_s = offset_s;
    proto->clock_offset_known = offset_known;
    proto->clock_enabled = enabled;
}

void mt_proto_traceroute(MtProto* proto, uint32_t to) {
    if(furi_thread_get_state(proto->thread) == FuriThreadStateStopped) return;
    // Waiting from this moment, so the screen that asked never shows the one before.
    mt_model_lock(proto->model);
    memset(&proto->model->trace, 0, sizeof(proto->model->trace));
    proto->model->trace.state = MtTraceWaiting;
    proto->model->trace.to = to;
    proto->model->trace.started_tick = furi_get_tick();
    mt_model_unlock(proto->model);
    proto->trace_to = to;
    furi_thread_flags_set(furi_thread_get_id(proto->thread), MtFlagTrace);
}

void mt_proto_request_sync(MtProto* proto) {
    if(furi_thread_get_state(proto->thread) == FuriThreadStateStopped) return;
    furi_thread_flags_set(furi_thread_get_id(proto->thread), MtFlagSync);
}
