/* Signal maths for tracking: smoothing, best reading, closeness words, trend. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SIG_HIST    32
#define SIG_LOST_MS 3000

typedef enum {
    SigSmoothLow,
    SigSmoothMedium,
    SigSmoothHigh
} SigSmoothing;
typedef enum {
    SigBandFar,
    SigBandNear,
    SigBandClose,
    SigBandHere
} SigBand;
typedef enum {
    SigTrendColder = -1,
    SigTrendSteady = 0,
    SigTrendWarmer = 1
} SigTrend;

typedef struct {
    bool has; /* at least one reading */
    float value; /* smoothed dBm */
    float peak; /* best smoothed reading since reset */
    uint32_t last_ms; /* time of the last reading */
    float hist[SIG_HIST];
    uint8_t hist_len;
    uint8_t hist_pos;
} Sig;

void sig_reset(Sig* s);
void sig_push(Sig* s, int rssi, uint32_t now_ms, SigSmoothing sm);
bool sig_lost(const Sig* s, uint32_t now_ms);
void sig_reset_peak(Sig* s);
SigBand sig_band(float rssi);
const char* sig_band_name(SigBand b);
SigTrend sig_trend(const Sig* s);
/* Time between clicks/LED blinks: faster when stronger. */
uint32_t sig_click_ms(float rssi);
