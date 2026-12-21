#include "signalmon_scanner.h"
#include "signalmon_game.h"

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_subghz.h>
#include <nfc/nfc.h>
#include <nfc/nfc_device.h>
#include <nfc/nfc_poller.h>
#include <nfc/nfc_scanner.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller.h>
#include <nfc/protocols/iso14443_3b/iso14443_3b_poller.h>
#include <nfc/protocols/iso15693_3/iso15693_3_poller.h>
#include <nfc/protocols/felica/felica_poller.h>
#include <lib/lfrfid/lfrfid_worker.h>
#include <lib/lfrfid/protocols/lfrfid_protocols.h>
#include <toolbox/protocols/protocol_dict.h>
#include <lib/infrared/worker/infrared_worker.h>
#include <lib/subghz/devices/cc1101_configs.h>
#include <lib/subghz/environment.h>
#include <lib/subghz/receiver.h>
#include <lib/subghz/subghz_protocol_registry.h>

#include <string.h>

struct SignalmonScanner {
    SignalmonCategory category;
    bool active;
    volatile uint8_t event_flag; /* SignalmonScannerEvent */
    volatile uint32_t last_hash; /* Ephemeral one-way game hash (zero raw data stored) */

    /* NFC */
    Nfc* nfc;
    NfcScanner* nfc_scanner;
    NfcPoller* nfc_poller;
    NfcDevice* nfc_device;
    volatile uint8_t nfc_need_poll;
    volatile NfcProtocol nfc_pending_proto;

    /* LF-RFID */
    ProtocolDict* rfid_dict;
    LFRFIDWorker* rfid_worker;

    /* Infrared */
    InfraredWorker* ir_worker;

    /* Sub-GHz receive-only protocol decoder (no TX, no replay, no raw recordings) */
    bool subghz_active;
    SubGhzEnvironment* subghz_env;
    SubGhzReceiver* subghz_receiver;
    volatile uint32_t subghz_edges;
    volatile uint32_t subghz_raw_hash;
    uint32_t subghz_burst_start_ms;
    volatile uint32_t nfc_proto_fallback_hash;
};

static uint32_t hash_tag_prefix(uint8_t tag_byte) {
    return signalmon_hash_bytes(2166136261UL, &tag_byte, 1);
}

/* --------------------- NFC callbacks (ephemeral UID hash) --------------------- */
static bool nfc_proto_is_uid_poller(NfcProtocol proto) {
    return (
        proto == NfcProtocolIso14443_3a || proto == NfcProtocolIso14443_3b ||
        proto == NfcProtocolIso15693_3 || proto == NfcProtocolFelica);
}

static void nfc_scan_cb(NfcScannerEvent event, void* context) {
    SignalmonScanner* s = (SignalmonScanner*)context;
    if(!s || !s->active) return;
    if(event.type == NfcScannerEventTypeDetected) {
        if(event.data.protocol_num > 0) {
            /* Compute a fallback protocol-list hash so even unusual tags still work. */
            uint32_t fh = hash_tag_prefix('n');
            NfcProtocol chosen = event.data.protocols[0];
            bool found_poller = false;
            for(size_t i = 0; i < event.data.protocol_num; i++) {
                uint8_t pb = (uint8_t)event.data.protocols[i];
                fh = signalmon_hash_bytes(fh, &pb, 1);
                if(!found_poller && nfc_proto_is_uid_poller(event.data.protocols[i])) {
                    chosen = event.data.protocols[i];
                    found_poller = true;
                }
            }
            s->nfc_proto_fallback_hash = fh ? fh : 1U;
            if(found_poller) {
                s->nfc_pending_proto = chosen;
                s->nfc_need_poll = 1;
            } else {
                s->last_hash = s->nfc_proto_fallback_hash;
                s->event_flag = SignalmonScannerEventDetected;
            }
        } else {
            s->event_flag = SignalmonScannerEventUnidentified;
        }
    }
}

static NfcCommand nfc_finish_with_fallback(SignalmonScanner* s) {
    if(s->nfc_proto_fallback_hash != 0) {
        s->last_hash = s->nfc_proto_fallback_hash;
        s->event_flag = SignalmonScannerEventDetected;
    } else {
        s->event_flag = SignalmonScannerEventUnidentified;
    }
    return NfcCommandStop;
}

static NfcCommand nfc_poll_finish_with_uid(SignalmonScanner* s, NfcProtocol proto) {
    if(!s->nfc_poller || !s->nfc_device) {
        return nfc_finish_with_fallback(s);
    }
    const NfcDeviceData* data = nfc_poller_get_data(s->nfc_poller);
    if(!data) {
        return nfc_finish_with_fallback(s);
    }
    nfc_device_set_data(s->nfc_device, proto, data);
    size_t uid_len = 0;
    const uint8_t* uid = nfc_device_get_uid(s->nfc_device, &uid_len);
    if(!uid || uid_len == 0) {
        return nfc_finish_with_fallback(s);
    }
    /* Compute one-way ephemeral hash in RAM and never keep or log the UID. */
    uint8_t proto_b = (uint8_t)proto;
    uint32_t h = hash_tag_prefix('N');
    h = signalmon_hash_bytes(h, &proto_b, 1);
    h = signalmon_hash_bytes(h, uid, uid_len);
    s->last_hash = h ? h : 1U;
    s->event_flag = SignalmonScannerEventDetected;
    return NfcCommandStop;
}

static NfcCommand nfc_poller_cb(NfcGenericEvent event, void* context) {
    SignalmonScanner* s = (SignalmonScanner*)context;
    if(!s || !s->active) return NfcCommandStop;

    if(event.protocol == NfcProtocolIso14443_3a) {
        const Iso14443_3aPollerEvent* ev = (const Iso14443_3aPollerEvent*)event.event_data;
        if(ev->type == Iso14443_3aPollerEventTypeReady) {
            return nfc_poll_finish_with_uid(s, event.protocol);
        } else if(ev->type == Iso14443_3aPollerEventTypeError) {
            return nfc_finish_with_fallback(s);
        }
    } else if(event.protocol == NfcProtocolIso14443_3b) {
        const Iso14443_3bPollerEvent* ev = (const Iso14443_3bPollerEvent*)event.event_data;
        if(ev->type == Iso14443_3bPollerEventTypeReady) {
            return nfc_poll_finish_with_uid(s, event.protocol);
        } else if(ev->type == Iso14443_3bPollerEventTypeError) {
            return nfc_finish_with_fallback(s);
        }
    } else if(event.protocol == NfcProtocolIso15693_3) {
        const Iso15693_3PollerEvent* ev = (const Iso15693_3PollerEvent*)event.event_data;
        if(ev->type == Iso15693_3PollerEventTypeReady) {
            return nfc_poll_finish_with_uid(s, event.protocol);
        } else if(ev->type == Iso15693_3PollerEventTypeError) {
            return nfc_finish_with_fallback(s);
        }
    } else if(event.protocol == NfcProtocolFelica) {
        const FelicaPollerEvent* ev = (const FelicaPollerEvent*)event.event_data;
        if(ev->type == FelicaPollerEventTypeReady) {
            return nfc_poll_finish_with_uid(s, event.protocol);
        } else if(ev->type == FelicaPollerEventTypeError) {
            return nfc_finish_with_fallback(s);
        }
    } else {
        /* Fallback: accept any detected NFC protocol using its one-way protocol hash. */
        return nfc_finish_with_fallback(s);
    }
    return NfcCommandContinue;
}

/* --------------------- LF-RFID callback (ephemeral data hash) --------------------- */
static void rfid_read_cb(LFRFIDWorkerReadResult result, ProtocolId protocol, void* context) {
    SignalmonScanner* s = (SignalmonScanner*)context;
    if(!s || !s->active) return;
    if(result == LFRFIDWorkerReadDone && s->rfid_dict) {
        size_t sz = protocol_dict_get_data_size(s->rfid_dict, protocol);
        uint8_t proto_b = (uint8_t)protocol;
        uint32_t h = hash_tag_prefix('R');
        h = signalmon_hash_bytes(h, &proto_b, 1);
        if(sz > 0) {
            size_t copy_sz = (sz > 128) ? 128 : sz;
            uint8_t tmp[128];
            memset(tmp, 0, sizeof(tmp));
            protocol_dict_get_data(s->rfid_dict, protocol, tmp, copy_sz);
            h = signalmon_hash_bytes(h, tmp, copy_sz);
            /* Immediately wipe temporary tag bytes from RAM. */
            memset(tmp, 0, sizeof(tmp));
        }

        s->last_hash = h ? h : 1U;
        s->event_flag = SignalmonScannerEventDetected;
    } else if(result == LFRFIDWorkerReadSenseStart) {
        /* Still sensing — wait for completion. */
    }
}

/* --------------------- Infrared callback (decoded + raw quantized hash) --------------------- */
static void ir_rx_cb(void* context, InfraredWorkerSignal* received_signal) {
    SignalmonScanner* s = (SignalmonScanner*)context;
    if(!s || !s->active) return;

    if(infrared_worker_signal_is_decoded(received_signal)) {
        const InfraredMessage* msg = infrared_worker_get_decoded_signal(received_signal);
        if(msg && !msg->repeat) {
            uint8_t proto_b = (uint8_t)msg->protocol;
            uint32_t h = hash_tag_prefix('I');
            h = signalmon_hash_bytes(h, &proto_b, 1);
            h = signalmon_hash_bytes(h, (const uint8_t*)&msg->address, sizeof(msg->address));
            h = signalmon_hash_bytes(h, (const uint8_t*)&msg->command, sizeof(msg->command));
            s->last_hash = h ? h : 1U;
            s->event_flag = SignalmonScannerEventDetected;
        }
    } else {
        /* Unknown/raw IR remote: quantize timings to 100us buckets, hash once, discard. */
        const uint32_t* timings = NULL;
        size_t timings_cnt = 0;
        infrared_worker_get_raw_signal(received_signal, &timings, &timings_cnt);
        if(timings && timings_cnt >= 4) {
            uint32_t h = hash_tag_prefix('i');
            size_t lim = (timings_cnt > 128) ? 128 : timings_cnt;
            for(size_t i = 0; i < lim; i++) {
                uint16_t bucket = (uint16_t)((timings[i] + 50U) / 100U);
                if(bucket > 250U) bucket = 250U;
                uint8_t b = (uint8_t)bucket;
                h = signalmon_hash_bytes(h, &b, 1);
            }
            s->last_hash = h ? h : 1U;
            s->event_flag = SignalmonScannerEventDetected;
        }
    }
}

/* --------------------- Sub-GHz RX callbacks (decoded protocol hash only) --------------------- */
static void subghz_protocol_rx_cb(
    SubGhzReceiver* decoder,
    SubGhzProtocolDecoderBase* decoder_base,
    void* context) {
    UNUSED(decoder);
    SignalmonScanner* s = (SignalmonScanner*)context;
    if(!s || !s->subghz_active || !decoder_base || !decoder_base->protocol) return;

    const char* name = decoder_base->protocol->name;
    uint8_t proto_hash = subghz_protocol_decoder_base_get_hash_data(decoder_base);

    /* Never use RSSI or frequency alone to assign a unique creature! */
    uint32_t h = hash_tag_prefix('S');
    if(name) {
        h = signalmon_hash_bytes(h, (const uint8_t*)name, strlen(name));
    }
    h = signalmon_hash_bytes(h, &proto_hash, 1);

    s->last_hash = h ? h : 1U;
    s->event_flag = SignalmonScannerEventDetected;
}

static void subghz_rx_cb(bool level, uint32_t duration, void* context) {
    SignalmonScanner* s = (SignalmonScanner*)context;
    if(!s || !s->subghz_active) return;

    if(s->subghz_receiver) {
        subghz_receiver_decode(s->subghz_receiver, level, duration);
    }

    if(duration >= 100 && duration <= 20000) {
        if(s->subghz_edges < 128U) {
            uint32_t bucket = (duration + 50U) / 100U;
            if(bucket > 250U) bucket = 250U;
            uint8_t b = (uint8_t)((bucket & 0xFEU) | (level ? 1U : 0U));
            uint32_t h = s->subghz_raw_hash;
            h = signalmon_hash_bytes(h, &b, 1);
            s->subghz_raw_hash = h;
        }
        s->subghz_edges++;
        if(s->subghz_burst_start_ms == 0) {
            s->subghz_burst_start_ms = furi_get_tick();
        }
    }
}

SignalmonScanner* signalmon_scanner_alloc(void) {
    SignalmonScanner* s = malloc(sizeof(SignalmonScanner));
    if(s) {
        memset(s, 0, sizeof(SignalmonScanner));
    }
    return s;
}

void signalmon_scanner_free(SignalmonScanner* scanner) {
    if(!scanner) return;
    signalmon_scanner_stop(scanner);
    free(scanner);
}

bool signalmon_scanner_start(
    SignalmonScanner* scanner,
    SignalmonCategory category,
    uint32_t freq_hz,
    const char** error_out) {
    if(!scanner) return false;
    signalmon_scanner_stop(scanner);

    scanner->category = category;
    scanner->event_flag = SignalmonScannerEventNone;
    scanner->last_hash = 0;
    scanner->nfc_need_poll = 0;
    scanner->subghz_edges = 0;
    scanner->subghz_raw_hash = hash_tag_prefix('s');
    scanner->subghz_burst_start_ms = 0;
    scanner->nfc_proto_fallback_hash = 0;

    switch(category) {
    case SignalmonCatNFC:
        scanner->nfc = nfc_alloc();
        if(!scanner->nfc) {
            if(error_out) *error_out = "NFC unavailable";
            return false;
        }
        scanner->nfc_device = nfc_device_alloc();
        scanner->nfc_scanner = nfc_scanner_alloc(scanner->nfc);
        if(!scanner->nfc_scanner || !scanner->nfc_device) {
            signalmon_scanner_stop(scanner);
            if(error_out) *error_out = "NFC scanner busy";
            return false;
        }
        scanner->active = true;
        nfc_scanner_start(scanner->nfc_scanner, nfc_scan_cb, scanner);
        return true;

    case SignalmonCatRFID:
        scanner->rfid_dict = protocol_dict_alloc(lfrfid_protocols, LFRFIDProtocolMax);
        if(!scanner->rfid_dict) {
            if(error_out) *error_out = "RFID dict error";
            return false;
        }
        scanner->rfid_worker = lfrfid_worker_alloc(scanner->rfid_dict);
        if(!scanner->rfid_worker) {
            protocol_dict_free(scanner->rfid_dict);
            scanner->rfid_dict = NULL;
            if(error_out) *error_out = "RFID unavailable";
            return false;
        }
        scanner->active = true;
        lfrfid_worker_start_thread(scanner->rfid_worker);
        lfrfid_worker_read_start(
            scanner->rfid_worker, LFRFIDWorkerReadTypeAuto, rfid_read_cb, scanner);
        return true;

    case SignalmonCatIR:
        scanner->ir_worker = infrared_worker_alloc();
        if(!scanner->ir_worker) {
            if(error_out) *error_out = "IR unavailable";
            return false;
        }
        scanner->active = true;
        /* Enable supported IR protocol decoding (no raw timings saved). */
        infrared_worker_rx_enable_signal_decoding(scanner->ir_worker, true);
        infrared_worker_rx_enable_blink_on_receiving(scanner->ir_worker, true);
        infrared_worker_rx_set_received_signal_callback(scanner->ir_worker, ir_rx_cb, scanner);
        infrared_worker_rx_start(scanner->ir_worker);
        return true;

    case SignalmonCatSubGHz:
        if(!furi_hal_subghz_is_frequency_valid(freq_hz)) {
            if(error_out) *error_out = "Freq not supported";
            return false;
        }
        scanner->subghz_env = subghz_environment_alloc();
        if(!scanner->subghz_env) {
            if(error_out) *error_out = "SubGHz env error";
            return false;
        }
        subghz_environment_set_protocol_registry(scanner->subghz_env, &subghz_protocol_registry);
        scanner->subghz_receiver = subghz_receiver_alloc_init(scanner->subghz_env);
        if(!scanner->subghz_receiver) {
            subghz_environment_free(scanner->subghz_env);
            scanner->subghz_env = NULL;
            if(error_out) *error_out = "SubGHz RX error";
            return false;
        }
        subghz_receiver_set_filter(scanner->subghz_receiver, SubGhzProtocolFlag_Decodable);
        subghz_receiver_set_rx_callback(scanner->subghz_receiver, subghz_protocol_rx_cb, scanner);

        furi_hal_subghz_reset();
        furi_hal_subghz_load_custom_preset(subghz_device_cc1101_preset_ook_650khz_async_regs);
        furi_hal_subghz_set_frequency_and_path(freq_hz);
        furi_hal_subghz_rx();
        scanner->subghz_edges = 0;
        scanner->subghz_burst_start_ms = 0;
        scanner->subghz_active = true;
        scanner->active = true;
        furi_hal_subghz_start_async_rx(subghz_rx_cb, scanner);
        return true;

    default:
        if(error_out) *error_out = "Bad category";
        return false;
    }
}

SignalmonScannerEvent signalmon_scanner_poll(SignalmonScanner* scanner) {
    if(!scanner || !scanner->active) return SignalmonScannerEventNone;

    /* Transition NFC scanner -> poller on the main loop to read ephemeral UID safely. */
    if(scanner->category == SignalmonCatNFC && scanner->nfc_need_poll) {
        scanner->nfc_need_poll = 0;
        NfcProtocol proto = scanner->nfc_pending_proto;
        if(scanner->nfc_scanner) {
            nfc_scanner_stop(scanner->nfc_scanner);
            nfc_scanner_free(scanner->nfc_scanner);
            scanner->nfc_scanner = NULL;
        }
        scanner->nfc_poller = nfc_poller_alloc(scanner->nfc, proto);
        if(!scanner->nfc_poller) {
            nfc_finish_with_fallback(scanner);
        } else {
            nfc_poller_start(scanner->nfc_poller, nfc_poller_cb, scanner);
        }
    }

    /* Sub-GHz: decoded protocols always take priority; if a real undecoded RF burst arrives
     * and still no protocol decoded after 800ms, hash its quantized pulse timing on the fly
     * (zero raw recordings, zero replay) so any real remote/sensor produces a Signalmon. */
    if(scanner->category == SignalmonCatSubGHz && scanner->subghz_active &&
       scanner->event_flag == SignalmonScannerEventNone && scanner->subghz_edges >= 40U &&
       scanner->subghz_burst_start_ms > 0) {
        if((furi_get_tick() - scanner->subghz_burst_start_ms) >= furi_ms_to_ticks(800)) {
            uint32_t h = scanner->subghz_raw_hash;
            scanner->last_hash = h ? h : 1U;
            scanner->event_flag = SignalmonScannerEventDetected;
        }
    }

    SignalmonScannerEvent ev = (SignalmonScannerEvent)scanner->event_flag;
    if(ev != SignalmonScannerEventNone) {
        scanner->event_flag = SignalmonScannerEventNone;
    }
    return ev;
}

uint32_t signalmon_scanner_take_hash(SignalmonScanner* scanner) {
    if(!scanner) return 0;
    uint32_t h = scanner->last_hash;
    scanner->last_hash = 0;
    return h;
}

void signalmon_scanner_stop(SignalmonScanner* scanner) {
    if(!scanner) return;
    scanner->active = false;
    scanner->nfc_need_poll = 0;

    if(scanner->nfc_poller) {
        nfc_poller_stop(scanner->nfc_poller);
        nfc_poller_free(scanner->nfc_poller);
        scanner->nfc_poller = NULL;
    }
    if(scanner->nfc_scanner) {
        nfc_scanner_stop(scanner->nfc_scanner);
        nfc_scanner_free(scanner->nfc_scanner);
        scanner->nfc_scanner = NULL;
    }
    if(scanner->nfc_device) {
        nfc_device_free(scanner->nfc_device);
        scanner->nfc_device = NULL;
    }
    if(scanner->nfc) {
        nfc_free(scanner->nfc);
        scanner->nfc = NULL;
    }
    if(scanner->rfid_worker) {
        lfrfid_worker_stop(scanner->rfid_worker);
        lfrfid_worker_stop_thread(scanner->rfid_worker);
        lfrfid_worker_free(scanner->rfid_worker);
        scanner->rfid_worker = NULL;
    }
    if(scanner->rfid_dict) {
        protocol_dict_free(scanner->rfid_dict);
        scanner->rfid_dict = NULL;
    }
    if(scanner->ir_worker) {
        infrared_worker_rx_stop(scanner->ir_worker);
        infrared_worker_free(scanner->ir_worker);
        scanner->ir_worker = NULL;
    }
    if(scanner->subghz_active) {
        scanner->subghz_active = false;
        furi_hal_subghz_stop_async_rx();
        furi_hal_subghz_idle();
        furi_hal_subghz_sleep();
    }
    if(scanner->subghz_receiver) {
        subghz_receiver_free(scanner->subghz_receiver);
        scanner->subghz_receiver = NULL;
    }
    if(scanner->subghz_env) {
        subghz_environment_free(scanner->subghz_env);
        scanner->subghz_env = NULL;
    }
}

bool signalmon_scanner_is_active(const SignalmonScanner* scanner) {
    return scanner ? scanner->active : false;
}
