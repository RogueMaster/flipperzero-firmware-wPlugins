/*
 * Recorded AP: lines only. The line buffer is 160 bytes, matching the FAP
 * parser, so the call itself stays small on a 2KB stack.
 */
#include "ap_merge.h"

#include <stdlib.h>
#include <string.h>

static int list_rssi_key(int rssi) {
    return (rssi < 0) ? rssi : -9999;
}

static int median_of(const int* sample, int n) {
    int a[G5_AP_MERGE_SAMPLE_MAX];
    int i;

    if(n <= 0) return 0;
    if(n > G5_AP_MERGE_SAMPLE_MAX) n = G5_AP_MERGE_SAMPLE_MAX;
    for(i = 0; i < n; i++)
        a[i] = sample[i];
    for(i = 1; i < n; i++) {
        const int key = a[i];
        int j = i - 1;
        while(j >= 0 && a[j] > key) {
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = key;
    }
    if(n % 2) return a[n / 2];
    return (a[n / 2 - 1] + a[n / 2]) / 2;
}

static void sort_list(G5ApMergeRow* a, int n) {
    int i;
    for(i = 1; i < n; i++) {
        const G5ApMergeRow key = a[i];
        const int kk = list_rssi_key(key.rssi);
        int j = i - 1;
        while(j >= 0 && list_rssi_key(a[j].rssi) < kk) {
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = key;
    }
}

/* 1 = row filled, 0 = drop this line. */
static int parse_ap_body(const char* body, size_t len, G5ApMergeRow* row) {
    char buf[160];
    char* f[7];
    int nf = 0;
    size_t i;
    size_t sl;

    if(len >= sizeof(buf)) return 0;
    memcpy(buf, body, len);
    buf[len] = '\0';
    f[nf++] = buf;
    for(i = 0; buf[i] != '\0' && nf < 7; i++) {
        if(buf[i] == '|') {
            buf[i] = '\0';
            f[nf++] = &buf[i + 1];
        }
    }
    if(nf < 6) return 0;

    memset(row, 0, sizeof(*row));
    row->idx = atoi(f[0]);
    sl = strlen(f[1]);
    if(sl > 32) sl = 32;
    memcpy(row->ssid, f[1], sl);
    row->ssid[sl] = '\0';
    {
        size_t bl = strlen(f[2]);
        if(bl > 17) bl = 17;
        memcpy(row->bssid, f[2], bl);
        row->bssid[bl] = '\0';
    }
    row->channel = atoi(f[3]);
    row->security = atoi(f[4]);
    row->rssi = atoi(f[5]);
    row->pmf = (nf >= 7 && f[6][0] != '\0') ? atoi(f[6]) : -1;
    row->seen = 1;
    row->sample[0] = row->rssi;
    return 1;
}

static int find_bssid(const G5ApMergeRow* rows, int n, const char* bssid) {
    int i;
    for(i = 0; i < n; i++) {
        if(strcmp(rows[i].bssid, bssid) == 0) return i;
    }
    return -1;
}

static int take_line(const char* body, size_t len, G5ApMergeRow* out, int cap, int* n) {
    G5ApMergeRow row;
    int existing;

    if(!parse_ap_body(body, len, &row)) return G5_AP_MERGE_OK;
    existing = find_bssid(out, *n, row.bssid);
    if(existing >= 0) {
        G5ApMergeRow* dst = &out[existing];
        if(dst->seen >= G5_AP_MERGE_SAMPLE_MAX) return G5_AP_MERGE_ERR_SAMPLES;
        dst->sample[dst->seen] = row.rssi;
        dst->seen++;
        return G5_AP_MERGE_OK;
    }
    if(*n >= cap) return G5_AP_MERGE_ERR_FULL;
    out[*n] = row;
    (*n)++;
    return G5_AP_MERGE_OK;
}

static void finish(G5ApMergeRow* out, int n) {
    int i;
    for(i = 0; i < n; i++) {
        int k;
        int mn;
        int mx;
        G5ApMergeRow* row = &out[i];
        mn = row->sample[0];
        mx = row->sample[0];
        for(k = 1; k < row->seen; k++) {
            if(row->sample[k] < mn) mn = row->sample[k];
            if(row->sample[k] > mx) mx = row->sample[k];
        }
        row->rssi_min = mn;
        row->rssi_max = mx;
        row->rssi_median = median_of(row->sample, row->seen);
        row->rssi = mx;
    }
    sort_list(out, n);
}

int g5_ap_merge(const char* text, G5ApMergeRow* out, int cap, int* out_n) {
    const char* p;
    int n = 0;

    if(!out_n) return G5_AP_MERGE_ERR_ARGS;
    *out_n = 0;
    if(!text || cap < 0 || (cap > 0 && !out)) return G5_AP_MERGE_ERR_ARGS;

    p = text;
    while(*p != '\0') {
        const char* eol = strchr(p, '\n');
        size_t len;
        int rc;
        if(!eol) eol = p + strlen(p);
        len = (size_t)(eol - p);
        if(len > 0 && p[len - 1] == '\r') len--;
        if(len >= 3 && p[0] == 'A' && p[1] == 'P' && p[2] == ':') {
            rc = take_line(p + 3, len - 3, out, cap, &n);
            if(rc != G5_AP_MERGE_OK) return rc;
        }
        if(*eol == '\0') break;
        p = eol + 1;
    }

    finish(out, n);
    *out_n = n;
    return G5_AP_MERGE_OK;
}
