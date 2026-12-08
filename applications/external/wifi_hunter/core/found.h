/* What the scans have found so far. Each scan is merged in: a network or
 * device heard again gets its new signal and channel, one not heard this time
 * is kept (with when it was last seen) until it has been quiet for
 * FOUND_KEEP_MS. Marauder numbers its lists afresh on every scan, so the list
 * indexes it needs for foxhunt / info are only valid for entries heard in the
 * latest scan; they are -1 for the others. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "marauder.h"
#include "classify.h"

#define FOUND_NETS    40
#define FOUND_DEVS    48
#define FOUND_KEEP_MS (10u * 60u * 1000u)

typedef struct {
    int index; /* Marauder's list -a index in the latest scan, -1 when not heard in it */
    int ch;
    int rssi;
    char essid[MR_ESSID_MAX];
    uint8_t bssid[6];
    bool has_bssid;
    uint8_t devices; /* devices last seen on it (counted by found_end) */
    uint32_t seen; /* tick of the last scan that heard it */
} Net;

typedef struct {
    int ap; /* list -a index of its network in the latest scan, -1 when not heard in it */
    int index; /* list -c station index in the latest scan, -1 when not heard in it */
    uint8_t mac[6];
    uint8_t ap_bssid[6]; /* the network it was last seen on */
    bool has_ap;
    uint32_t seen;
    DevInfo info;
} Dev;

typedef struct {
    Net nets[FOUND_NETS];
    uint8_t net_count;
    Dev devs[FOUND_DEVS];
    uint8_t dev_count;
} Found;

void found_init(Found* f);
/* A new scan starts: every list index becomes stale. */
void found_begin(Found* f);
/* Merge one network from list -a (index set, bssid if known). Returns its slot,
 * or NULL when the list is full of networks heard in this scan. */
Net* found_net(Found* f, const Net* n, uint32_t now);
/* Merge one device from list -c: its address, the list -a index of its network
 * (merged with found_net first) and its station index. */
Dev* found_dev(Found* f, const uint8_t mac[6], int ap, int index, uint32_t now);
/* The scan is over: forget what has been quiet too long, count devices per
 * network, and sort: heard this scan first (strongest first), then the rest
 * (most recently seen first). */
void found_end(Found* f, uint32_t now);

bool found_fresh_net(const Net* n);
bool found_fresh_dev(const Dev* d);
/* The network a device was last seen on, or NULL when it isn't in the list. */
const Net* found_net_of(const Found* f, const Dev* d);
