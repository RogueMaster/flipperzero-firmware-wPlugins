#include "tpms_engine.h"
#include "tpms_bits.h"

#include <stdlib.h>
#include <string.h>

#define TPMS_MAX_GROUPS          6
#define TPMS_MAX_GROUP_PROTOCOLS 20

#define TPMS_SLOT_NRZ   0
#define TPMS_SLOT_MC0   1
#define TPMS_SLOT_MC1   2
#define TPMS_SLOT_COUNT 3

#define TPMS_MAX_STREAMS (TPMS_MAX_GROUPS * TPMS_SLOT_COUNT)

#define TPMS_RING_BITS  384
#define TPMS_RING_BYTES (TPMS_RING_BITS / 8)

#define TPMS_MAX_PENDING   48
#define TPMS_MAX_PROTOCOLS 48

#define TPMS_PREFILTER_BITS  12
#define TPMS_PREFILTER_MASK  ((1UL << TPMS_PREFILTER_BITS) - 1)
#define TPMS_PREFILTER_BYTES (1UL << (TPMS_PREFILTER_BITS - 3))

#define TPMS_MAX_RUN_CHIPS    12
#define TPMS_GAP_US           4000
#define TPMS_DUPLICATE_WINDOW 300

#define TPMS_MIN_KPA_X100 (-2000)
#define TPMS_MAX_KPA_X100 120000
#define TPMS_MIN_TEMP_C   (-60)
#define TPMS_MAX_TEMP_C   130

typedef struct {
    uint16_t chip_us;

    uint64_t nrz_reg;
    uint8_t nrz_valid;

    uint64_t mc_reg[2];
    uint8_t mc_valid[2];
    uint8_t mc_prev[2];
    bool mc_have[2];

    uint8_t nrz_protocols[TPMS_MAX_GROUP_PROTOCOLS];
    uint8_t nrz_count;
    uint8_t nrz_burst_protocols[TPMS_MAX_GROUP_PROTOCOLS];
    uint8_t nrz_burst_count;

    uint8_t mc_protocols[TPMS_MAX_GROUP_PROTOCOLS];
    uint8_t mc_count;
    uint8_t mc_burst_protocols[TPMS_MAX_GROUP_PROTOCOLS];
    uint8_t mc_burst_count;
} TpmsGroup;

typedef struct {
    uint8_t bits[TPMS_RING_BYTES];
    uint32_t count;
    uint16_t burst_len;
} TpmsStream;

typedef struct {
    bool active;
    bool inverted;
    uint8_t stream;
    uint8_t protocol;
    uint32_t start;
} TpmsPending;

struct TpmsEngine {
    TpmsEngineCallback callback;
    void* context;
    TpmsModulation modulation;

    TpmsGroup group[TPMS_MAX_GROUPS];
    uint8_t group_count;

    TpmsStream stream[TPMS_MAX_STREAMS];
    TpmsPending pending[TPMS_MAX_PENDING];
    uint8_t pending_count;
    uint8_t stream_pending[TPMS_MAX_STREAMS];

    uint8_t prefilter[TPMS_PREFILTER_BYTES];
    uint32_t last_arm[TPMS_MAX_PROTOCOLS][TPMS_SLOT_COUNT];

    uint32_t reset_generation;
    uint32_t intervals;
    uint32_t last_interval;
    uint8_t last_protocol;
    uint8_t last_raw[TPMS_RAW_MAX];
    uint8_t last_len;
};

static uint64_t tpms_sync_mask(uint8_t bits) {
    return bits >= 64 ? ~0ULL : ((1ULL << bits) - 1);
}

static void tpms_prefilter_add(TpmsEngine* engine, uint64_t value, uint8_t bits) {
    const uint8_t known = bits < TPMS_PREFILTER_BITS ? bits : TPMS_PREFILTER_BITS;
    const uint32_t spare = 1UL << (TPMS_PREFILTER_BITS - known);
    const uint32_t base = (uint32_t)(value & ((1ULL << known) - 1));

    for(uint32_t i = 0; i < spare; i++) {
        const uint32_t index = (base | (i << known)) & TPMS_PREFILTER_MASK;
        engine->prefilter[index >> 3] |= (uint8_t)(1U << (index & 7));
    }
}

static bool tpms_prefilter_hit(const TpmsEngine* engine, uint64_t reg) {
    const uint32_t index = (uint32_t)(reg & TPMS_PREFILTER_MASK);
    return (engine->prefilter[index >> 3] & (1U << (index & 7))) != 0;
}

static void tpms_engine_build(TpmsEngine* engine) {
    engine->group_count = 0;
    memset(engine->prefilter, 0, sizeof(engine->prefilter));

    for(uint8_t i = 0; i < tpms_protocol_count; i++) {
        const TpmsProtocol* protocol = &tpms_protocols[i];
        if(protocol->modulation != engine->modulation) continue;
        if(protocol->capture_bits > TPMS_CAPTURE_MAX_BITS) continue;

        TpmsGroup* group = NULL;
        for(uint8_t g = 0; g < engine->group_count; g++) {
            if(engine->group[g].chip_us == protocol->chip_us) {
                group = &engine->group[g];
                break;
            }
        }

        if(!group) {
            if(engine->group_count >= TPMS_MAX_GROUPS) continue;
            group = &engine->group[engine->group_count++];
            memset(group, 0, sizeof(TpmsGroup));
            group->chip_us = protocol->chip_us;
        }

        if(protocol->sync_bits == 0) {
            if(protocol->slicer == TpmsSlicerManchester) {
                if(group->mc_burst_count < TPMS_MAX_GROUP_PROTOCOLS) {
                    group->mc_burst_protocols[group->mc_burst_count++] = i;
                }
            } else if(group->nrz_burst_count < TPMS_MAX_GROUP_PROTOCOLS) {
                group->nrz_burst_protocols[group->nrz_burst_count++] = i;
            }
            continue;
        }

        if(protocol->slicer == TpmsSlicerManchester) {
            if(group->mc_count >= TPMS_MAX_GROUP_PROTOCOLS) continue;
            group->mc_protocols[group->mc_count++] = i;
        } else {
            if(group->nrz_count >= TPMS_MAX_GROUP_PROTOCOLS) continue;
            group->nrz_protocols[group->nrz_count++] = i;
        }

        const uint64_t mask = tpms_sync_mask(protocol->sync_bits);
        tpms_prefilter_add(engine, protocol->sync, protocol->sync_bits);
        tpms_prefilter_add(engine, (~protocol->sync) & mask, protocol->sync_bits);
    }
}

static void tpms_pending_release(TpmsEngine* engine, TpmsPending* entry) {
    entry->active = false;
    if(engine->pending_count > 0) engine->pending_count--;
    if(engine->stream_pending[entry->stream] > 0) engine->stream_pending[entry->stream]--;
}

static void tpms_pending_drop_stream(TpmsEngine* engine, uint8_t stream) {
    if(engine->stream_pending[stream] == 0) return;
    for(uint8_t i = 0; i < TPMS_MAX_PENDING; i++) {
        if(engine->pending[i].active && engine->pending[i].stream == stream) {
            tpms_pending_release(engine, &engine->pending[i]);
        }
    }
}

static void tpms_pending_add(
    TpmsEngine* engine,
    uint8_t stream,
    uint8_t protocol,
    bool inverted,
    uint32_t start) {
    const uint8_t slot_index = (uint8_t)(stream % TPMS_SLOT_COUNT);
    if(protocol < TPMS_MAX_PROTOCOLS) {
        const bool continues = engine->last_arm[protocol][slot_index] + 1 == start;
        engine->last_arm[protocol][slot_index] = start;
        if(continues) return;
    }

    TpmsPending* slot = NULL;
    for(uint8_t i = 0; i < TPMS_MAX_PENDING; i++) {
        if(!engine->pending[i].active) {
            slot = &engine->pending[i];
            break;
        }
    }
    if(!slot) return;

    slot->active = true;
    slot->stream = stream;
    slot->protocol = protocol;
    slot->inverted = inverted;
    slot->start = start;
    engine->pending_count++;
    engine->stream_pending[stream]++;
}

static bool tpms_frame_plausible(const TpmsFrame* frame) {
    if(frame->have & TPMS_HAS_PRESSURE) {
        if(frame->pressure_kpa_x100 < TPMS_MIN_KPA_X100) return false;
        if(frame->pressure_kpa_x100 > TPMS_MAX_KPA_X100) return false;
    }
    if(frame->have & TPMS_HAS_TEMP) {
        if(frame->temperature_c < TPMS_MIN_TEMP_C) return false;
        if(frame->temperature_c > TPMS_MAX_TEMP_C) return false;
    }
    return true;
}

static void tpms_engine_emit(TpmsEngine* engine, const TpmsFrame* frame) {
    const bool same = engine->last_len == frame->raw_len &&
                      engine->last_protocol == frame->protocol &&
                      memcmp(engine->last_raw, frame->raw, frame->raw_len) == 0;
    const bool recent = (engine->intervals - engine->last_interval) < TPMS_DUPLICATE_WINDOW;
    if(same && recent) return;

    engine->last_protocol = frame->protocol;
    engine->last_len = frame->raw_len;
    memcpy(engine->last_raw, frame->raw, frame->raw_len);
    engine->last_interval = engine->intervals;

    if(engine->callback) engine->callback(frame, engine->context);
}

static void tpms_decode_buffer(
    TpmsEngine* engine,
    uint8_t protocol_idx,
    uint8_t* payload,
    uint16_t nbits,
    bool inverted) {
    const TpmsProtocol* protocol = &tpms_protocols[protocol_idx];
    const uint16_t nbytes = (uint16_t)((nbits + 7) / 8);

    if(inverted) tpms_bits_invert(payload, nbytes);

    for(uint8_t attempt = 0; attempt < 2; attempt++) {
        if(attempt == 1) tpms_bits_invert(payload, nbytes);

        TpmsFrame frame;
        memset(&frame, 0, sizeof(frame));
        frame.protocol = protocol_idx;

        if(protocol->decode(payload, nbits, &frame) && tpms_frame_plausible(&frame)) {
            tpms_engine_emit(engine, &frame);
            return;
        }
    }
}

static void tpms_pending_decode(TpmsEngine* engine, const TpmsPending* entry, uint16_t nbits) {
    const TpmsStream* stream = &engine->stream[entry->stream];
    if(nbits > TPMS_CAPTURE_MAX_BITS) nbits = TPMS_CAPTURE_MAX_BITS;

    uint8_t payload[TPMS_CAPTURE_MAX_BYTES];
    memset(payload, 0, sizeof(payload));

    uint16_t written = 0;
    for(uint16_t i = 0; i < nbits; i++) {
        const uint32_t position = (entry->start + i) % TPMS_RING_BITS;
        tpms_bit_append(payload, &written, tpms_bit_at(stream->bits, (uint16_t)position));
    }

    tpms_decode_buffer(engine, entry->protocol, payload, nbits, entry->inverted);
}

static void tpms_stream_flush(
    TpmsEngine* engine,
    uint8_t stream_idx,
    const uint8_t* burst_protocols,
    uint8_t burst_count) {
    const uint32_t gen = engine->reset_generation;
    TpmsStream* stream = &engine->stream[stream_idx];

    /* Flush sync-matched pending captures that already have at least min_capture_bits. */
    if(engine->stream_pending[stream_idx] > 0) {
        uint8_t left = engine->stream_pending[stream_idx];
        for(uint8_t i = 0; i < TPMS_MAX_PENDING && left > 0; i++) {
            TpmsPending* entry = &engine->pending[i];
            if(!entry->active || entry->stream != stream_idx) continue;
            left--;
            const TpmsProtocol* protocol = &tpms_protocols[entry->protocol];
            const uint16_t min_bits = protocol->min_capture_bits ? protocol->min_capture_bits :
                                                                   protocol->capture_bits;
            const uint32_t have = stream->count - entry->start;
            const TpmsPending copy = *entry;
            tpms_pending_release(engine, entry);
            if(have >= min_bits && have <= TPMS_CAPTURE_MAX_BITS) {
                tpms_pending_decode(engine, &copy, (uint16_t)have);
                if(engine->reset_generation != gen) return;
            }
        }
    }

    /* Run burst-tail decoders (sync_bits == 0) over the accumulated burst. */
    const uint16_t burst_len = stream->burst_len;
    stream->burst_len = 0;
    if(burst_count == 0 || burst_len == 0) return;

    const uint16_t extract_len = burst_len > TPMS_CAPTURE_MAX_BITS ? TPMS_CAPTURE_MAX_BITS :
                                                                     burst_len;
    uint8_t payload[TPMS_CAPTURE_MAX_BYTES];
    uint8_t work[TPMS_CAPTURE_MAX_BYTES];
    memset(payload, 0, sizeof(payload));

    const uint32_t start = stream->count - extract_len;
    uint16_t written = 0;
    for(uint16_t i = 0; i < extract_len; i++) {
        const uint32_t position = (start + i) % TPMS_RING_BITS;
        tpms_bit_append(payload, &written, tpms_bit_at(stream->bits, (uint16_t)position));
    }

    for(uint8_t i = 0; i < burst_count; i++) {
        const uint8_t proto_idx = burst_protocols[i];
        const TpmsProtocol* protocol = &tpms_protocols[proto_idx];
        const uint16_t min_bits = protocol->min_capture_bits ? protocol->min_capture_bits :
                                                               protocol->capture_bits;
        if(extract_len < min_bits || burst_len > protocol->capture_bits) continue;

        memcpy(work, payload, sizeof(work));
        tpms_decode_buffer(engine, proto_idx, work, extract_len, false);
        if(engine->reset_generation != gen) return;
    }
}

static void tpms_stream_bit(
    TpmsEngine* engine,
    uint8_t index,
    uint64_t reg,
    uint8_t valid_bits,
    uint8_t bit,
    const uint8_t* protocols,
    uint8_t count) {
    const uint32_t gen = engine->reset_generation;
    TpmsStream* stream = &engine->stream[index];

    const uint32_t position = stream->count % TPMS_RING_BITS;
    if(bit) {
        stream->bits[position >> 3] |= (uint8_t)(0x80 >> (position & 7));
    } else {
        stream->bits[position >> 3] &= (uint8_t) ~(0x80 >> (position & 7));
    }
    stream->count++;
    if(stream->burst_len < TPMS_RING_BITS) stream->burst_len++;

    if(engine->stream_pending[index] > 0) {
        uint8_t left = engine->stream_pending[index];
        for(uint8_t i = 0; i < TPMS_MAX_PENDING && left > 0; i++) {
            TpmsPending* entry = &engine->pending[i];
            if(!entry->active || entry->stream != index) continue;
            left--;
            const uint16_t target = tpms_protocols[entry->protocol].capture_bits;
            if(stream->count - entry->start < target) continue;

            const TpmsPending copy = *entry;
            tpms_pending_release(engine, entry);
            tpms_pending_decode(engine, &copy, target);
            if(engine->reset_generation != gen) return;
        }
    }

    if(count == 0 || !tpms_prefilter_hit(engine, reg)) return;

    for(uint8_t i = 0; i < count; i++) {
        const TpmsProtocol* protocol = &tpms_protocols[protocols[i]];
        if(valid_bits < protocol->sync_bits) continue;

        const uint64_t mask = tpms_sync_mask(protocol->sync_bits);
        const uint64_t value = reg & mask;

        if(value == protocol->sync) {
            tpms_pending_add(engine, index, protocols[i], false, stream->count);
        } else if(value == ((~protocol->sync) & mask)) {
            tpms_pending_add(engine, index, protocols[i], true, stream->count);
        }
    }
}

static void tpms_group_feed_chip(TpmsEngine* engine, uint8_t index, uint8_t chip) {
    const uint32_t gen = engine->reset_generation;
    TpmsGroup* group = &engine->group[index];
    const uint8_t base = (uint8_t)(index * TPMS_SLOT_COUNT);

    if(group->nrz_count > 0 || group->nrz_burst_count > 0) {
        group->nrz_reg = (group->nrz_reg << 1) | chip;
        if(group->nrz_valid < 64) group->nrz_valid++;
        tpms_stream_bit(
            engine,
            (uint8_t)(base + TPMS_SLOT_NRZ),
            group->nrz_reg,
            group->nrz_valid,
            chip,
            group->nrz_protocols,
            group->nrz_count);
        if(engine->reset_generation != gen) return;
    }

    if(group->mc_count == 0 && group->mc_burst_count == 0) return;

    for(uint8_t phase = 0; phase < 2; phase++) {
        if(!group->mc_have[phase]) {
            group->mc_prev[phase] = chip;
            group->mc_have[phase] = true;
            continue;
        }
        group->mc_have[phase] = false;

        const uint8_t stream_idx = (uint8_t)(base + TPMS_SLOT_MC0 + phase);
        if(group->mc_prev[phase] == chip) {
            /* Manchester violation ends the current burst on this phase; flush before clearing. */
            tpms_stream_flush(
                engine, stream_idx, group->mc_burst_protocols, group->mc_burst_count);
            if(engine->reset_generation != gen) return;
            group->mc_reg[phase] = 0;
            group->mc_valid[phase] = 0;
            continue;
        }

        const uint8_t value = group->mc_prev[phase];
        group->mc_reg[phase] = (group->mc_reg[phase] << 1) | value;
        if(group->mc_valid[phase] < 64) group->mc_valid[phase]++;
        tpms_stream_bit(
            engine,
            stream_idx,
            group->mc_reg[phase],
            group->mc_valid[phase],
            value,
            group->mc_protocols,
            group->mc_count);
        if(engine->reset_generation != gen) return;
    }
}

static void tpms_group_reset(TpmsEngine* engine, uint8_t index, bool flush) {
    const uint32_t gen = engine->reset_generation;
    TpmsGroup* group = &engine->group[index];
    const uint8_t base = (uint8_t)(index * TPMS_SLOT_COUNT);

    if(flush) {
        if(group->nrz_count > 0 || group->nrz_burst_count > 0) {
            tpms_stream_flush(
                engine,
                (uint8_t)(base + TPMS_SLOT_NRZ),
                group->nrz_burst_protocols,
                group->nrz_burst_count);
            if(engine->reset_generation != gen) return;
        }
        if(group->mc_count > 0 || group->mc_burst_count > 0) {
            for(uint8_t phase = 0; phase < 2; phase++) {
                tpms_stream_flush(
                    engine,
                    (uint8_t)(base + TPMS_SLOT_MC0 + phase),
                    group->mc_burst_protocols,
                    group->mc_burst_count);
                if(engine->reset_generation != gen) return;
            }
        }
    } else {
        for(uint8_t slot = 0; slot < TPMS_SLOT_COUNT; slot++) {
            const uint8_t stream_idx = (uint8_t)(base + slot);
            tpms_pending_drop_stream(engine, stream_idx);
            engine->stream[stream_idx].burst_len = 0;
        }
    }

    group->nrz_reg = 0;
    group->nrz_valid = 0;
    group->mc_reg[0] = 0;
    group->mc_reg[1] = 0;
    group->mc_valid[0] = 0;
    group->mc_valid[1] = 0;
    group->mc_have[0] = false;
    group->mc_have[1] = true;
    group->mc_prev[0] = 0;
    group->mc_prev[1] = 0;
}

TpmsEngine* tpms_engine_alloc(TpmsEngineCallback callback, void* context) {
    TpmsEngine* engine = malloc(sizeof(TpmsEngine));
    if(!engine) return NULL;

    memset(engine, 0, sizeof(TpmsEngine));
    engine->callback = callback;
    engine->context = context;
    engine->modulation = TpmsModulationFsk;
    tpms_engine_build(engine);
    tpms_engine_reset(engine);
    return engine;
}

void tpms_engine_free(TpmsEngine* engine) {
    free(engine);
}

void tpms_engine_reset(TpmsEngine* engine) {
    engine->reset_generation++;
    for(uint8_t i = 0; i < TPMS_MAX_PENDING; i++)
        engine->pending[i].active = false;
    engine->pending_count = 0;
    memset(engine->stream_pending, 0, sizeof(engine->stream_pending));
    for(uint8_t i = 0; i < TPMS_MAX_PROTOCOLS; i++) {
        for(uint8_t slot = 0; slot < TPMS_SLOT_COUNT; slot++) {
            engine->last_arm[i][slot] = 0xFFFFFFFEUL;
        }
    }

    for(uint8_t i = 0; i < engine->group_count; i++)
        tpms_group_reset(engine, i, false);
}

void tpms_engine_set_modulation(TpmsEngine* engine, TpmsModulation modulation) {
    if(engine->modulation == modulation) return;
    engine->modulation = modulation;
    engine->last_len = 0;
    tpms_engine_build(engine);
    tpms_engine_reset(engine);
}

TpmsModulation tpms_engine_get_modulation(const TpmsEngine* engine) {
    return engine->modulation;
}

void tpms_engine_feed(TpmsEngine* engine, bool level, uint32_t duration) {
    const uint32_t gen = engine->reset_generation;
    engine->intervals++;

    if(duration > TPMS_GAP_US) {
        for(uint8_t i = 0; i < engine->group_count; i++) {
            tpms_group_reset(engine, i, true);
            if(engine->reset_generation != gen) return;
        }
        return;
    }

    const uint8_t chip = level ? 1 : 0;

    for(uint8_t i = 0; i < engine->group_count; i++) {
        const uint16_t chip_us = engine->group[i].chip_us;
        uint32_t chips = (duration + chip_us / 2) / chip_us;
        if(chips == 0) chips = 1;

        if(chips > TPMS_MAX_RUN_CHIPS) {
            tpms_group_reset(engine, i, true);
            if(engine->reset_generation != gen) return;
            continue;
        }

        for(uint32_t c = 0; c < chips; c++) {
            tpms_group_feed_chip(engine, i, chip);
            if(engine->reset_generation != gen) return;
        }
    }
}
