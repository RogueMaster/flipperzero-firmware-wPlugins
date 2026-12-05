/*
 * Merge recorded AP: lines by BSSID.
 * Host-callable. Does not scan and does not transmit.
 *
 * Copyright (c) 2026 PINGEQUA. Clean-room original.
 */
#ifndef G5_AP_MERGE_H
#define G5_AP_MERGE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Three LISTAP rounds, one row per BSSID per round. */
#define G5_AP_MERGE_SAMPLE_MAX 3

/* 3 rounds times the firmware table of 64. Callers pass their own cap. */
#define G5_AP_MERGE_MAX 192

enum {
    G5_AP_MERGE_OK = 0,
    G5_AP_MERGE_ERR_ARGS = 1,
    G5_AP_MERGE_ERR_FULL = 2,
    G5_AP_MERGE_ERR_SAMPLES = 3
};

typedef struct {
    int idx; /* idx from the first AP: line for this BSSID */
    char ssid[33]; /* first line, at most 32 octets plus NUL */
    char bssid[18];
    int channel; /* first line */
    int security; /* first line */
    int rssi; /* list value: strongest sample. One sample equals that AP: field */
    int pmf; /* first line; -1 when the 7th field is absent or empty */
    int seen;
    int rssi_min;
    int rssi_median;
    int rssi_max;
    int sample[G5_AP_MERGE_SAMPLE_MAX];
} G5ApMergeRow;

/*
 * Merge `text` into `out`. Non-AP lines are ignored. An AP: line with fewer
 * than six fields is dropped, same as the FAP parser. The same BSSID keeps
 * the first line's idx, ssid, channel, security, and pmf, and adds one RSSI
 * sample. `rssi` is the max sample, so one observation matches that line.
 * Even counts take the mean of the two central samples with C division
 * toward zero. Odd counts take the middle sample.
 * Order matches the scan list: stronger RSSI first, rssi >= 0 last, ties
 * keep first-seen order (wifi_rssi_key / wifi_sort_list).
 * On success writes *out_n. On failure *out_n is 0 when out_n is non-NULL,
 * and `out` is undefined. A fourth sample for one BSSID is ERR_SAMPLES.
 * More unique BSSIDs than `cap` is ERR_FULL.
 */
int g5_ap_merge(const char* text, G5ApMergeRow* out, int cap, int* out_n);

#ifdef __cplusplus
}
#endif

#endif
