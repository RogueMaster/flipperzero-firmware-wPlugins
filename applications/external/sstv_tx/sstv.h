/* SSTV encoder producing square-wave half periods. No Flipper dependency. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SSTV_MAX_W      640
#define SSTV_MODE_COUNT 7

typedef enum {
    SstvRobot36, /* Y, then R-Y or B-Y on alternate lines */
    SstvMartin, /* sync, G, B, R */
    SstvScottie, /* G, B, sync, R */
    SstvPd, /* sync, Y, R-Y, B-Y, Y of the next line */
} SstvFamily;

typedef struct {
    const char* name;
    SstvFamily family;
    uint8_t vis; /* 7-bit code, parity is added by the encoder */
    uint16_t width;
    uint16_t height;
    uint16_t seconds; /* total duration, header included */
    uint32_t pixel_ns; /* not used by Robot36 */
} SstvMode;

extern const SstvMode sstv_modes[SSTV_MODE_COUNT];

/* Fill rgb[width * 3] with row y of the mode (0 = top, up to height - 1). Return false to abort. */
typedef bool (*SstvRowCb)(void* ctx, int y, uint8_t* rgb);

typedef struct {
    const SstvMode* mode;
    SstvRowCb row_cb;
    void* ctx;
    uint8_t rgb[2][SSTV_MAX_W * 3];
    int vis; /* next VIS segment */
    int line;
    int step; /* segment inside the line */
    int px;
    bool error;
    /* tone synthesis: time in ns, phase in 1e-9 cycles */
    uint32_t freq;
    uint32_t left_ns;
    uint64_t phase;
    uint64_t pending_ns;
    uint32_t carry_ns;
} Sstv;

void sstv_init(Sstv* s, const SstvMode* mode, SstvRowCb cb, void* ctx);
/* Next half period in microseconds, 0 when the picture is finished. */
uint32_t sstv_next(Sstv* s);
