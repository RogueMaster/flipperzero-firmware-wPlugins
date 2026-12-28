#pragma once
#include "../core/fp_types.h"
#include <stdbool.h>
typedef struct {
    uint8_t* p;
    size_t cap, pos;
    bool ok;
} FpWriter;
typedef struct {
    const uint8_t* p;
    size_t len, pos;
    bool ok;
} FpReader;
void fp_w_init(FpWriter* w, uint8_t* p, size_t cap);
void fp_w_u8(FpWriter* w, uint8_t v);
void fp_w_u16(FpWriter* w, uint16_t v);
void fp_w_u32(FpWriter* w, uint32_t v);
void fp_w_u64(FpWriter* w, uint64_t v);
void fp_w_bytes(FpWriter* w, const void* p, size_t n);
void fp_r_init(FpReader* r, const uint8_t* p, size_t n);
uint8_t fp_r_u8(FpReader* r);
uint16_t fp_r_u16(FpReader* r);
uint32_t fp_r_u32(FpReader* r);
uint64_t fp_r_u64(FpReader* r);
void fp_r_bytes(FpReader* r, void* p, size_t n);
FpStatus fp_header_encode(const FpVaultHeader* h, uint8_t out[512]);
FpStatus fp_header_decode(const uint8_t in[512], FpVaultHeader* h);
