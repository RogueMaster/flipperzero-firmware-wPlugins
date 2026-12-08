#pragma once

#include <stdbool.h>
#include <stdint.h>

#define TPMS_RAW_MAX           16
#define TPMS_CAPTURE_MAX_BITS  256
#define TPMS_CAPTURE_MAX_BYTES ((TPMS_CAPTURE_MAX_BITS + 7) / 8)

typedef enum {
    TpmsModulationFsk = 0,
    TpmsModulationOok = 1,
} TpmsModulation;

typedef enum {
    TpmsSlicerNrz = 0,
    TpmsSlicerManchester = 1,
} TpmsSlicer;

#define TPMS_HAS_PRESSURE (1U << 0)
#define TPMS_HAS_TEMP     (1U << 1)
#define TPMS_HAS_BATTERY  (1U << 2)
#define TPMS_BATTERY_LOW  (1U << 3)
#define TPMS_HAS_FLAGS    (1U << 4)
#define TPMS_MOVING       (1U << 5)

typedef struct {
    uint8_t protocol;
    const char* model_override;
    uint32_t id;
    uint8_t bit_count;
    int32_t pressure_kpa_x100;
    int16_t temperature_c;
    uint16_t flags;
    uint8_t have;
    uint8_t raw[TPMS_RAW_MAX];
    uint8_t raw_len;
} TpmsFrame;

typedef bool (*TpmsProtocolDecodeFn)(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);

typedef struct {
    const char* label;
    uint16_t chip_us;
    TpmsModulation modulation;
    TpmsSlicer slicer;
    uint8_t band_flags; /* bit 0 = 433 MHz, bit 1 = 315 MHz */
    uint64_t sync;
    uint8_t sync_bits; /* 0 = burst-tail decoder invoked at end of burst */
    uint16_t capture_bits; /* max bits to capture (or max burst len when sync_bits == 0) */
    uint16_t min_capture_bits; /* min bits accepted on EOM flush (0 => same as capture_bits) */
    TpmsProtocolDecodeFn decode;
} TpmsProtocol;

#define TPMS_BAND_433 (1U << 0)
#define TPMS_BAND_315 (1U << 1)
#define TPMS_BAND_ALL (TPMS_BAND_433 | TPMS_BAND_315)

extern const TpmsProtocol tpms_protocols[];
extern const uint8_t tpms_protocol_count;

/* FSK Europe / multi-brand decoders */
bool tpms_decode_renault(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_renault_0435r(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_citroen_jeep(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_ford(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_abarth_q85(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_porsche(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_bmw_g3(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_bmw_audi(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_mercedes_benz(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_airpuxem(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_ave(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_truck(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);

/* FSK Asia / universal decoders */
bool tpms_decode_toyota(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_pmv107j(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_nissan(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_hyundai_vdo(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_elantra2012(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_honda(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_kia(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_jansite_solar(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_jansite_ty588(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_sefis_m3(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_steelmate(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_trw(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);

/* OOK decoders */
bool tpms_decode_schrader_gg4(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_schrader_eg53ma4(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_schrader_smd3ma4(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_schrader_mrxbc5a4(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_schrader_motorcycle(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_gm(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_gear_hive(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_tyreguard400(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_smartire(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_eezrv(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_jansite_ty468(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
bool tpms_decode_imars_t240(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame);
