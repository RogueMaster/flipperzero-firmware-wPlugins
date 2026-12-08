#include "found.h"
#include <string.h>

void found_init(Found* f) {
    memset(f, 0, sizeof(*f));
}

void found_begin(Found* f) {
    for(int i = 0; i < f->net_count; i++)
        f->nets[i].index = -1;
    for(int i = 0; i < f->dev_count; i++)
        f->devs[i].ap = f->devs[i].index = -1;
}

bool found_fresh_net(const Net* n) {
    return n->index >= 0;
}

bool found_fresh_dev(const Dev* d) {
    return d->index >= 0;
}

static bool same_net(const Net* a, const Net* b) {
    if(a->has_bssid && b->has_bssid) return memcmp(a->bssid, b->bssid, 6) == 0;
    return a->essid[0] && strcmp(a->essid, b->essid) == 0;
}

/* Slot of the entry quiet the longest among those not heard this scan, or -1. */
static int oldest_stale_net(const Found* f) {
    int k = -1;
    for(int i = 0; i < f->net_count; i++)
        if(!found_fresh_net(&f->nets[i]) &&
           (k < 0 || (int32_t)(f->nets[i].seen - f->nets[k].seen) < 0))
            k = i;
    return k;
}

static int oldest_stale_dev(const Found* f) {
    int k = -1;
    for(int i = 0; i < f->dev_count; i++)
        if(!found_fresh_dev(&f->devs[i]) &&
           (k < 0 || (int32_t)(f->devs[i].seen - f->devs[k].seen) < 0))
            k = i;
    return k;
}

Net* found_net(Found* f, const Net* n, uint32_t now) {
    Net* slot = NULL;
    for(int i = 0; i < f->net_count && !slot; i++)
        if(same_net(&f->nets[i], n)) slot = &f->nets[i];
    if(slot) {
        slot->index = n->index;
        slot->ch = n->ch;
        slot->rssi = n->rssi;
        if(n->essid[0]) strcpy(slot->essid, n->essid);
        if(n->has_bssid && !slot->has_bssid) {
            memcpy(slot->bssid, n->bssid, 6);
            slot->has_bssid = true;
        }
        slot->seen = now;
        return slot;
    }
    if(f->net_count < FOUND_NETS) {
        slot = &f->nets[f->net_count++];
    } else {
        int k = oldest_stale_net(f);
        if(k < 0) return NULL;
        slot = &f->nets[k];
    }
    *slot = *n;
    slot->devices = 0;
    slot->seen = now;
    return slot;
}

static const Net* fresh_net_by_index(const Found* f, int index) {
    if(index < 0) return NULL;
    for(int i = 0; i < f->net_count; i++)
        if(f->nets[i].index == index) return &f->nets[i];
    return NULL;
}

Dev* found_dev(Found* f, const uint8_t mac[6], int ap, int index, uint32_t now) {
    Dev* slot = NULL;
    for(int i = 0; i < f->dev_count && !slot; i++)
        if(memcmp(f->devs[i].mac, mac, 6) == 0) slot = &f->devs[i];
    if(!slot) {
        if(f->dev_count < FOUND_DEVS) {
            slot = &f->devs[f->dev_count++];
        } else {
            int k = oldest_stale_dev(f);
            if(k < 0) return NULL;
            slot = &f->devs[k];
        }
        memset(slot, 0, sizeof(*slot));
        memcpy(slot->mac, mac, 6);
    }
    slot->ap = ap;
    slot->index = index;
    slot->seen = now;
    const Net* n = fresh_net_by_index(f, ap);
    if(n && n->has_bssid) {
        memcpy(slot->ap_bssid, n->bssid, 6);
        slot->has_ap = true;
    } else {
        slot->has_ap = false; /* on a network we can't name */
    }
    return slot;
}

const Net* found_net_of(const Found* f, const Dev* d) {
    if(found_fresh_dev(d)) {
        const Net* n = fresh_net_by_index(f, d->ap);
        if(n) return n;
    }
    if(!d->has_ap) return NULL;
    for(int i = 0; i < f->net_count; i++)
        if(f->nets[i].has_bssid && memcmp(f->nets[i].bssid, d->ap_bssid, 6) == 0)
            return &f->nets[i];
    return NULL;
}

static bool net_before(const Net* a, const Net* b) {
    bool fa = found_fresh_net(a), fb = found_fresh_net(b);
    if(fa != fb) return fa;
    if(fa) return a->rssi > b->rssi;
    return (int32_t)(a->seen - b->seen) > 0;
}

static bool dev_before(const Dev* a, const Dev* b) {
    bool fa = found_fresh_dev(a), fb = found_fresh_dev(b);
    if(fa != fb) return fa;
    return (int32_t)(a->seen - b->seen) > 0;
}

void found_end(Found* f, uint32_t now) {
    int k = 0;
    for(int i = 0; i < f->net_count; i++)
        if(found_fresh_net(&f->nets[i]) || now - f->nets[i].seen <= FOUND_KEEP_MS)
            f->nets[k++] = f->nets[i];
    f->net_count = (uint8_t)k;
    k = 0;
    for(int i = 0; i < f->dev_count; i++)
        if(found_fresh_dev(&f->devs[i]) || now - f->devs[i].seen <= FOUND_KEEP_MS)
            f->devs[k++] = f->devs[i];
    f->dev_count = (uint8_t)k;

    /* stable insertion sorts: small lists */
    for(int i = 1; i < f->net_count; i++) {
        Net t = f->nets[i];
        int j = i;
        while(j > 0 && net_before(&t, &f->nets[j - 1])) {
            f->nets[j] = f->nets[j - 1];
            j--;
        }
        f->nets[j] = t;
    }
    for(int i = 1; i < f->dev_count; i++) {
        Dev t = f->devs[i];
        int j = i;
        while(j > 0 && dev_before(&t, &f->devs[j - 1])) {
            f->devs[j] = f->devs[j - 1];
            j--;
        }
        f->devs[j] = t;
    }

    for(int i = 0; i < f->net_count; i++)
        f->nets[i].devices = 0;
    for(int i = 0; i < f->dev_count; i++) {
        Net* n = (Net*)found_net_of(f, &f->devs[i]);
        if(n && n->devices < 255) n->devices++;
    }
}
