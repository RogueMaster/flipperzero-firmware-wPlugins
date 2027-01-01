#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Radio adapter supplies frames with CRC checked and removed. Times are in
// 13.56 MHz carrier cycles. A zero return indicates a transport failure.
typedef size_t (
    *BFrame)(void* ctx, const uint8_t* tx, size_t n, uint8_t* rx, size_t cap, uint32_t fwt);

typedef enum {
    BSilent,
    BInvalidAtqb,
    BNoIsoDep,
    BNoAttrib,
    BWrongCid,
    BReady,
} BStatus;

typedef struct {
    BFrame frame;
    void* ctx;
    uint32_t fwt;
    uint16_t max_info;
    uint8_t number;
    uint8_t attrib;
    bool ready;
} BLink;

BStatus b_activate(BLink* link, BFrame frame, void* ctx, bool wake);
size_t b_exchange(BLink* link, const uint8_t* command, size_t n, uint8_t* reply, size_t cap);
