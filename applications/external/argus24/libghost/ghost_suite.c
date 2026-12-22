#include "ghost_suite.h"
#include "ghost_crypto.h"
#include <string.h>

/* ==================== 1. IMA-ADPCM 4-bit Voice Codec ==================== */

static const int8_t k_ima_index_table[16] =
    {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

static const uint16_t k_ima_step_table[89] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,   21,    23,
    25,    28,    31,    34,    37,    41,    45,    50,    55,    60,    66,   73,    80,
    88,    97,    107,   118,   130,   143,   157,   173,   190,   209,   230,  253,   279,
    307,   337,   371,   408,   449,   494,   544,   598,   658,   724,   796,  876,   963,
    1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749, 3024,  3327,
    3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,  9493, 10442, 11487,
    12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

void ghost_adpcm_init(ghost_adpcm_state_t* st) {
    st->predictor = 0;
    st->step_index = 0;
}

static uint8_t ima_encode_sample(ghost_adpcm_state_t* st, int16_t sample) {
    int32_t step = k_ima_step_table[st->step_index];
    int32_t diff = (int32_t)sample - (int32_t)st->predictor;
    uint8_t nibble = 0u;
    if(diff < 0) {
        nibble = 8u;
        diff = -diff;
    }

    int32_t vpdiff = step >> 3;
    if(diff >= step) {
        nibble |= 4u;
        diff -= step;
        vpdiff += step;
    }
    if(diff >= (step >> 1)) {
        nibble |= 2u;
        diff -= (step >> 1);
        vpdiff += (step >> 1);
    }
    if(diff >= (step >> 2)) {
        nibble |= 1u;
        vpdiff += (step >> 2);
    }

    int32_t pred = (int32_t)st->predictor + ((nibble & 8u) ? -vpdiff : vpdiff);
    if(pred > 32767) pred = 32767;
    if(pred < -32768) pred = -32768;
    st->predictor = (int16_t)pred;

    int idx = (int)st->step_index + k_ima_index_table[nibble];
    if(idx < 0) idx = 0;
    if(idx > 88) idx = 88;
    st->step_index = (int8_t)idx;
    return nibble;
}

static int16_t ima_decode_sample(ghost_adpcm_state_t* st, uint8_t nibble) {
    int32_t step = k_ima_step_table[st->step_index];
    int32_t vpdiff = step >> 3;
    if(nibble & 4u) vpdiff += step;
    if(nibble & 2u) vpdiff += (step >> 1);
    if(nibble & 1u) vpdiff += (step >> 2);

    int32_t pred = (int32_t)st->predictor + ((nibble & 8u) ? -vpdiff : vpdiff);
    if(pred > 32767) pred = 32767;
    if(pred < -32768) pred = -32768;
    st->predictor = (int16_t)pred;

    int idx = (int)st->step_index + k_ima_index_table[nibble & 0x0Fu];
    if(idx < 0) idx = 0;
    if(idx > 88) idx = 88;
    st->step_index = (int8_t)idx;
    return st->predictor;
}

uint8_t ghost_adpcm_encode_frame(
    ghost_adpcm_state_t* st,
    const int16_t pcm[GHOST_ADPCM_SAMPLES_PER_FRAME],
    uint8_t out_payload[GHOST_FRAG_DATA_MAX]) {
    /* Store frame header so each packet is self-synchronizing */
    uint16_t p = (uint16_t)st->predictor;
    out_payload[0] = (uint8_t)(p & 0xFFu);
    out_payload[1] = (uint8_t)((p >> 8) & 0xFFu);
    out_payload[2] = (uint8_t)st->step_index;

    for(size_t i = 0; i < GHOST_ADPCM_SAMPLES_PER_FRAME; i += 2u) {
        uint8_t lo = ima_encode_sample(st, pcm[i]);
        uint8_t hi = ima_encode_sample(st, pcm[i + 1u]);
        out_payload[3u + (i >> 1)] = (uint8_t)((lo & 0x0Fu) | ((hi & 0x0Fu) << 4));
    }
    return GHOST_FRAG_DATA_MAX; /* 19 bytes */
}

bool ghost_adpcm_decode_frame(
    const uint8_t* payload,
    uint8_t len,
    int16_t out_pcm[GHOST_ADPCM_SAMPLES_PER_FRAME]) {
    if(!payload || !out_pcm || len < GHOST_FRAG_DATA_MAX) return false;

    ghost_adpcm_state_t st;
    st.predictor = (int16_t)((uint16_t)payload[0] | ((uint16_t)payload[1] << 8));
    st.step_index = (int8_t)payload[2];
    if(st.step_index < 0) st.step_index = 0;
    if(st.step_index > 88) st.step_index = 88;

    for(size_t i = 0; i < GHOST_ADPCM_SAMPLES_PER_FRAME; i += 2u) {
        uint8_t byte = payload[3u + (i >> 1)];
        out_pcm[i] = ima_decode_sample(&st, (uint8_t)(byte & 0x0Fu));
        out_pcm[i + 1u] = ima_decode_sample(&st, (uint8_t)((byte >> 4) & 0x0Fu));
    }
    return true;
}

/* ==================== 2. Pocket Fax & StreetPass ==================== */

uint8_t ghost_fax_encode_chunk(const ghost_fax_chunk_t* c, uint8_t out[GHOST_FRAG_DATA_MAX]) {
    out[0] = c->fax_id;
    out[1] = c->chunk_idx;
    out[2] = c->flags;
    memcpy(out + 3, c->data, GHOST_FAX_CHUNK_DATA);
    return GHOST_FRAG_DATA_MAX;
}

bool ghost_fax_decode_chunk(const uint8_t* in, uint8_t len, ghost_fax_chunk_t* out) {
    if(!in || !out || len < GHOST_FRAG_DATA_MAX) return false;
    if(in[1] >= GHOST_FAX_TOTAL_CHUNKS) return false;
    out->fax_id = in[0];
    out->chunk_idx = in[1];
    out->flags = in[2];
    memcpy(out->data, in + 3, GHOST_FAX_CHUNK_DATA);
    return true;
}

void ghost_fax_clear(uint8_t fb[GHOST_FAX_BYTES]) {
    memset(fb, 0, GHOST_FAX_BYTES);
}

void ghost_fax_set_pixel(uint8_t fb[GHOST_FAX_BYTES], uint8_t x, uint8_t y, bool on) {
    if(x >= GHOST_FAX_WIDTH || y >= GHOST_FAX_HEIGHT) return;
    size_t idx = (size_t)y * (GHOST_FAX_WIDTH / 8u) + (x >> 3);
    uint8_t mask = (uint8_t)(0x80u >> (x & 7u));
    if(on)
        fb[idx] |= mask;
    else
        fb[idx] &= (uint8_t)(~mask);
}

bool ghost_fax_get_pixel(const uint8_t fb[GHOST_FAX_BYTES], uint8_t x, uint8_t y) {
    if(x >= GHOST_FAX_WIDTH || y >= GHOST_FAX_HEIGHT) return false;
    size_t idx = (size_t)y * (GHOST_FAX_WIDTH / 8u) + (x >> 3);
    return (fb[idx] & (uint8_t)(0x80u >> (x & 7u))) != 0u;
}

static uint8_t clamp_u8(int v) {
    if(v < 0) return 0u;
    if(v > 255) return 255u;
    return (uint8_t)v;
}

void ghost_fax_dither_gray(uint8_t* gray_128x64, uint8_t out_fb[GHOST_FAX_BYTES]) {
    ghost_fax_clear(out_fb);
    for(int y = 0; y < (int)GHOST_FAX_HEIGHT; y++) {
        for(int x = 0; x < (int)GHOST_FAX_WIDTH; x++) {
            int pos = y * (int)GHOST_FAX_WIDTH + x;
            int old_v = (int)gray_128x64[pos];
            int new_v = (old_v >= 128) ? 255 : 0;
            /* Ink pixel = dark pixel (< 128) */
            ghost_fax_set_pixel(out_fb, (uint8_t)x, (uint8_t)y, new_v == 0);
            int err = old_v - new_v;
            if(x + 1 < (int)GHOST_FAX_WIDTH)
                gray_128x64[pos + 1] = clamp_u8((int)gray_128x64[pos + 1] + (err * 7) / 16);
            if(y + 1 < (int)GHOST_FAX_HEIGHT) {
                if(x > 0)
                    gray_128x64[pos + (int)GHOST_FAX_WIDTH - 1] = clamp_u8(
                        (int)gray_128x64[pos + (int)GHOST_FAX_WIDTH - 1] + (err * 3) / 16);
                gray_128x64[pos + (int)GHOST_FAX_WIDTH] =
                    clamp_u8((int)gray_128x64[pos + (int)GHOST_FAX_WIDTH] + (err * 5) / 16);
                if(x + 1 < (int)GHOST_FAX_WIDTH)
                    gray_128x64[pos + (int)GHOST_FAX_WIDTH + 1] =
                        clamp_u8((int)gray_128x64[pos + (int)GHOST_FAX_WIDTH + 1] + err / 16);
            }
        }
    }
}

void ghost_fax_draw_ghost_stamp(uint8_t fb[GHOST_FAX_BYTES]) {
    static const char* k_art[12] = {
        "....######....",
        "..##########..",
        ".############.",
        ".###..##..###.",
        ".###..##..###.",
        ".############.",
        ".############.",
        ".############.",
        ".############.",
        ".###..##..###.",
        ".##...##...##.",
        ".#..........#."};
    ghost_fax_clear(fb);
    /* Border frame */
    for(uint8_t x = 2; x < 126; x++) {
        ghost_fax_set_pixel(fb, x, 2, true);
        ghost_fax_set_pixel(fb, x, 61, true);
    }
    for(uint8_t y = 2; y < 62; y++) {
        ghost_fax_set_pixel(fb, 2, y, true);
        ghost_fax_set_pixel(fb, 125, y, true);
    }
    /* Scaled 3x Ghost mascot centered */
    for(int r = 0; r < 12; r++) {
        for(int c = 0; c < 14; c++) {
            if(k_art[r][c] == '#') {
                for(int dy = 0; dy < 3; dy++) {
                    for(int dx = 0; dx < 3; dx++) {
                        ghost_fax_set_pixel(
                            fb, (uint8_t)(43 + c * 3 + dx), (uint8_t)(14 + r * 3 + dy), true);
                    }
                }
            }
        }
    }
}

static size_t suite_strnlen(const char* s, size_t max_len) {
    size_t n = 0u;
    while(n < max_len && s[n] != '\0')
        n++;
    return n;
}

uint8_t ghost_streetpass_encode(const ghost_streetpass_t* sp, uint8_t out[GHOST_FRAG_DATA_MAX]) {
    memset(out, 0, GHOST_FRAG_DATA_MAX);
    out[0] = (uint8_t)(sp->badge_id & 0xFFu);
    out[1] = (uint8_t)((sp->badge_id >> 8) & 0xFFu);
    out[2] = sp->icon_id;
    size_t clen = suite_strnlen(sp->callsign, 11u);
    memcpy(out + 3, sp->callsign, clen);
    size_t tlen = suite_strnlen(sp->tag, 4u);
    memcpy(out + 15, sp->tag, tlen);
    return GHOST_FRAG_DATA_MAX;
}

bool ghost_streetpass_decode(const uint8_t* in, uint8_t len, ghost_streetpass_t* out) {
    if(!in || !out || len < 15u) return false;
    memset(out, 0, sizeof(*out));
    out->badge_id = (uint16_t)in[0] | ((uint16_t)in[1] << 8);
    out->icon_id = in[2];
    memcpy(out->callsign, in + 3, 11u);
    out->callsign[11] = '\0';
    size_t tlen = (len > 15u) ? (size_t)(len - 15u) : 0u;
    if(tlen > 4u) tlen = 4u;
    memcpy(out->tag, in + 15, tlen);
    out->tag[tlen] = '\0';
    return true;
}

/* ==================== 3. RF Geiger Counter & 4-Power Foxhunt ==================== */

void ghost_geiger_sweep(ghost_nrf24_t* radio, ghost_geiger_reading_t* out) {
    memset(out, 0, sizeof(*out));
    uint8_t saved_ch = radio->channel;
    uint8_t peak_ch = GHOST_ISM_MIN_CH;
    uint8_t peak_bin_val = 0u;
    uint8_t total_hits = 0u;

    /* 16 bins x 5 channels = 80 channels covering 2402..2481 MHz */
    for(uint8_t bin = 0; bin < 16u; bin++) {
        uint8_t bin_hits = 0u;
        uint8_t base_ch = (uint8_t)(GHOST_ISM_MIN_CH + bin * 5u);
        for(uint8_t off = 0; off < 5u; off++) {
            uint8_t ch = (uint8_t)(base_ch + off);
            if(ch > GHOST_ISM_MAX_CH) break;
            if(ghost_nrf24_sample_rpd(radio, ch)) {
                bin_hits++;
                total_hits++;
                if(bin_hits >= peak_bin_val) {
                    peak_bin_val = bin_hits;
                    peak_ch = ch;
                }
            }
        }
        out->band_bins[bin] = bin_hits;
    }

    ghost_nrf24_set_channel(radio, saved_ch);
    ghost_nrf24_start_rx(radio);

    out->busy_count = total_hits;
    out->peak_channel = peak_ch;
    /* Scale 0..30 hits nicely into 0..100% energy */
    uint32_t pct = ((uint32_t)total_hits * 100u) / 30u;
    if(pct > 100u) pct = 100u;
    out->energy_pct = (uint8_t)pct;
    /* Map peak frequency + energy to Geiger pitch (320 Hz .. 2400 Hz) */
    out->tone_hz = (uint16_t)(320u + (uint16_t)peak_ch * 18u + (uint16_t)out->energy_pct * 6u);
}

void ghost_foxhunt_init(ghost_foxhunt_tracker_t* tr, uint8_t target_id) {
    memset(tr, 0, sizeof(*tr));
    tr->target_id = target_id;
}

void ghost_foxhunt_record(
    ghost_foxhunt_tracker_t* tr,
    uint8_t src_id,
    uint8_t tx_power,
    uint32_t now_ms) {
    if(tr->target_id != 0u && tr->target_id != GHOST_ADDR_BROADCAST && tr->target_id != src_id)
        return;
    if(tx_power > 3u) tx_power = 3u;
    tr->last_seen_ms[tx_power] = (now_ms == 0u) ? 1u : now_ms;
    if(tr->hit_counts[tx_power] < 255u) tr->hit_counts[tx_power]++;
    tr->proximity_pct = ghost_foxhunt_score(tr, now_ms);
}

uint8_t ghost_foxhunt_score(ghost_foxhunt_tracker_t* tr, uint32_t now_ms) {
    /*
     * 4-level stepped power radar:
     *   Hearing -18 dBm (pwr 0) -> super close (+40)
     *   Hearing -12 dBm (pwr 1) -> close       (+28)
     *   Hearing  -6 dBm (pwr 2) -> medium      (+18)
     *   Hearing   0 dBm (pwr 3) -> far         (+14)
     * Entries decay after 6 seconds without a hit.
     */
    static const uint8_t weights[4] = {40u, 28u, 18u, 14u};
    uint16_t score = 0u;
    for(int p = 0; p < 4; p++) {
        if(tr->last_seen_ms[p] == 0u) continue;
        uint32_t age = now_ms - tr->last_seen_ms[p];
        if(age < 6000u) {
            uint32_t decayed = ((uint32_t)weights[p] * (6000u - age)) / 6000u;
            score = (uint16_t)(score + decayed);
        }
    }
    if(score > 100u) score = 100u;
    tr->proximity_pct = (uint8_t)score;
    return tr->proximity_pct;
}

/* ==================== 4. AirSynth Wireless Jam Protocol ==================== */

uint8_t ghost_synth_encode(const ghost_synth_event_t* ev, uint8_t out[GHOST_FRAG_DATA_MAX]) {
    out[0] = ev->op;
    out[1] = ev->channel;
    out[2] = ev->note;
    out[3] = ev->velocity;
    out[4] = (uint8_t)(ev->dur_ms & 0xFFu);
    out[5] = (uint8_t)((ev->dur_ms >> 8) & 0xFFu);
    return 6u;
}

bool ghost_synth_decode(const uint8_t* in, uint8_t len, ghost_synth_event_t* out) {
    if(!in || !out || len < 6u) return false;
    out->op = in[0];
    out->channel = in[1];
    out->note = in[2];
    out->velocity = in[3];
    out->dur_ms = (uint16_t)in[4] | ((uint16_t)in[5] << 8);
    return true;
}

/* Exact equal-temperament frequencies for MIDI notes 36 (C2) .. 96 (C7) */
static const uint16_t k_midi_hz[61] = {
    65,   69,   73,   78,   82,   87,   92,   98,   104,  110,  117,  123,  131, 139, 147, 156,
    165,  175,  185,  196,  208,  220,  233,  247,  262,  277,  294,  311,  330, 349, 370, 392,
    415,  440,  466,  494,  523,  554,  587,  622,  659,  698,  740,  784,  831, 880, 932, 988,
    1047, 1109, 1175, 1245, 1319, 1397, 1480, 1568, 1661, 1760, 1865, 1976, 2093};

uint16_t ghost_midi_to_hz(uint8_t midi_note) {
    if(midi_note < 36u) midi_note = 36u;
    if(midi_note > 96u) midi_note = 96u;
    return k_midi_hz[midi_note - 36u];
}

/* ==================== 5. Dead-Drop Sync Framing ==================== */

uint8_t ghost_deaddrop_encode(const ghost_deaddrop_pkt_t* p, uint8_t out[GHOST_FRAG_DATA_MAX]) {
    out[0] = p->op;
    ghost_store32_le(out + 1, p->last_seen_id);
    out[5] = (uint8_t)(p->pending_count & 0xFFu);
    out[6] = (uint8_t)((p->pending_count >> 8) & 0xFFu);
    return 7u;
}

bool ghost_deaddrop_decode(const uint8_t* in, uint8_t len, ghost_deaddrop_pkt_t* out) {
    if(!in || !out || len < 7u) return false;
    out->op = in[0];
    out->last_seen_id = ghost_load32_le(in + 1);
    out->pending_count = (uint16_t)in[5] | ((uint16_t)in[6] << 8);
    return true;
}
