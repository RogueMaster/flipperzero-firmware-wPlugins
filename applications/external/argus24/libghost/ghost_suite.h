#ifndef GHOST_SUITE_H
#define GHOST_SUITE_H

/*
 * GhostSuite extended module codecs & engines:
 *   - IMA-ADPCM 4-bit Voice (self-syncing 19-byte frames = 32 samples @ 8 kHz)
 *   - Pocket Fax (128x64 1-bit monochrome chunking + Floyd-Steinberg dithering)
 *   - Con StreetPass calling card badges
 *   - RF Geiger Counter (RPD spectrum sonifier) & 4-Power-Level Foxhunt Radar
 *   - AirSynth (sub-ms wireless note/drum/clock/tilt jam protocol + MIDI->Hz)
 *   - Dead-Drop mailbox sync packets
 */

#include "ghost_config.h"
#include "ghost_nrf24.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== 1. IMA-ADPCM Push-to-Talk Voice ==================== */

#define GHOST_ADPCM_SAMPLES_PER_FRAME 32u /* 16 bytes packed nibbles + 3B header = 19B */

typedef struct {
    int16_t predictor;
    int8_t step_index;
} ghost_adpcm_state_t;

void ghost_adpcm_init(ghost_adpcm_state_t* st);

/* Encodes 32 signed 16-bit PCM samples into a self-syncing 19-byte wire payload */
uint8_t ghost_adpcm_encode_frame(
    ghost_adpcm_state_t* st,
    const int16_t pcm[GHOST_ADPCM_SAMPLES_PER_FRAME],
    uint8_t out_payload[GHOST_FRAG_DATA_MAX]);

/* Decodes a 19-byte wire payload into 32 signed 16-bit PCM samples */
bool ghost_adpcm_decode_frame(
    const uint8_t* payload,
    uint8_t len,
    int16_t out_pcm[GHOST_ADPCM_SAMPLES_PER_FRAME]);

/* ==================== 2. Pocket Fax & StreetPass ==================== */

typedef struct {
    uint8_t fax_id;
    uint8_t chunk_idx; /* 0..63 */
    uint8_t flags;     /* bit 0: start, bit 1: final */
    uint8_t data[GHOST_FAX_CHUNK_DATA];
} ghost_fax_chunk_t;

uint8_t ghost_fax_encode_chunk(const ghost_fax_chunk_t* c, uint8_t out[GHOST_FRAG_DATA_MAX]);
bool ghost_fax_decode_chunk(const uint8_t* in, uint8_t len, ghost_fax_chunk_t* out);

void ghost_fax_set_pixel(uint8_t fb[GHOST_FAX_BYTES], uint8_t x, uint8_t y, bool on);
bool ghost_fax_get_pixel(const uint8_t fb[GHOST_FAX_BYTES], uint8_t x, uint8_t y);
void ghost_fax_clear(uint8_t fb[GHOST_FAX_BYTES]);

/* Floyd-Steinberg dithers a 128x64 8-bit grayscale buffer into a 1024-byte 1-bit framebuffer (in-place error diffusion on gray) */
void ghost_fax_dither_gray(uint8_t* gray_128x64, uint8_t out_fb[GHOST_FAX_BYTES]);

/* Built-in pixel-art test stamp (Ghost mascot!) so single-board users can test Fax immediately */
void ghost_fax_draw_ghost_stamp(uint8_t fb[GHOST_FAX_BYTES]);

typedef struct {
    uint16_t badge_id;
    uint8_t icon_id;
    char callsign[12];  /* up to 11 chars */
    char tag[5];        /* up to 4 chars (e.g. "DC34") */
} ghost_streetpass_t;

uint8_t ghost_streetpass_encode(const ghost_streetpass_t* sp, uint8_t out[GHOST_FRAG_DATA_MAX]);
bool ghost_streetpass_decode(const uint8_t* in, uint8_t len, ghost_streetpass_t* out);

/* ==================== 3. RF Geiger Counter & 4-Power Foxhunt ==================== */

typedef struct {
    uint8_t energy_pct;    /* 0..100 overall 2.4 GHz busyness */
    uint8_t peak_channel;  /* 2..80 hottest ISM channel */
    uint16_t tone_hz;      /* Sonified frequency (300..2600 Hz) */
    uint8_t busy_count;    /* Number of channels with RPD hit */
    uint8_t band_bins[16]; /* 16 aggregated bins across 2402..2480 MHz (0..5 each) */
} ghost_geiger_reading_t;

/* Fast 2.4 GHz ISM RPD sweep (takes ~16 ms) -> computes Geiger click pitch & 16-bin waterfall */
void ghost_geiger_sweep(ghost_nrf24_t* radio, ghost_geiger_reading_t* out);

typedef struct {
    uint8_t target_id;
    uint32_t last_seen_ms[4]; /* Last timestamp each TX power level (0=-18dBm .. 3=0dBm) was heard */
    uint8_t hit_counts[4];
    uint8_t proximity_pct;    /* 0..100 smooth hot-or-cold radar score */
} ghost_foxhunt_tracker_t;

void ghost_foxhunt_init(ghost_foxhunt_tracker_t* tr, uint8_t target_id);
void ghost_foxhunt_record(ghost_foxhunt_tracker_t* tr, uint8_t src_id, uint8_t tx_power, uint32_t now_ms);
uint8_t ghost_foxhunt_score(ghost_foxhunt_tracker_t* tr, uint32_t now_ms);

/* ==================== 4. AirSynth Wireless Jam Protocol ==================== */

typedef enum {
    GHOST_SYNTH_NOTE_ON   = 0,
    GHOST_SYNTH_NOTE_OFF  = 1,
    GHOST_SYNTH_DRUM_HIT  = 2, /* note = 0:Kick, 1:Snare, 2:Hat, 3:Clap */
    GHOST_SYNTH_CLOCK     = 3, /* 24 PPQN sync pulse, velocity = BPM/2 */
    GHOST_SYNTH_CC_TILT   = 4, /* note = CC#, velocity = 0..127 from IMU tilt */
} ghost_synth_op_t;

typedef struct {
    uint8_t op;       /* ghost_synth_op_t */
    uint8_t channel;  /* 0..7 synth voice */
    uint8_t note;     /* MIDI note 36..96 or drum id */
    uint8_t velocity; /* 0..127 */
    uint16_t dur_ms;  /* optional gate duration */
} ghost_synth_event_t;

uint8_t ghost_synth_encode(const ghost_synth_event_t* ev, uint8_t out[GHOST_FRAG_DATA_MAX]);
bool ghost_synth_decode(const uint8_t* in, uint8_t len, ghost_synth_event_t* out);
uint16_t ghost_midi_to_hz(uint8_t midi_note);

/* ==================== 5. Dead-Drop Sync Framing ==================== */

typedef enum {
    GHOST_DD_SYNC_REQ  = 0, /* Ask Dead-Drop base for messages newer than cursor */
    GHOST_DD_SYNC_ACK  = 1, /* Base reports how many pending messages exist */
} ghost_deaddrop_op_t;

typedef struct {
    uint8_t op;
    uint32_t last_seen_id;
    uint16_t pending_count;
} ghost_deaddrop_pkt_t;

uint8_t ghost_deaddrop_encode(const ghost_deaddrop_pkt_t* p, uint8_t out[GHOST_FRAG_DATA_MAX]);
bool ghost_deaddrop_decode(const uint8_t* in, uint8_t len, ghost_deaddrop_pkt_t* out);

#ifdef __cplusplus
}
#endif

#endif /* GHOST_SUITE_H */
