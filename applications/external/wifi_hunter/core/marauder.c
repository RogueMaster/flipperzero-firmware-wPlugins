#include "marauder.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

void mr_linebuf_reset(MrLineBuf* lb) {
    lb->len = 0;
    lb->overflow = false;
    lb->buf[0] = '\0';
}

void mr_linebuf_feed(MrLineBuf* lb, const uint8_t* data, size_t len, MrLineCallback cb, void* ctx) {
    for(size_t i = 0; i < len; i++) {
        uint8_t c = data[i];
        if(c == '\n') {
            lb->buf[lb->len] = '\0';
            /* Marauder's prompt "> " can sit in front of the next output line */
            const char* l = lb->buf;
            if(l[0] == '>' && l[1] == ' ') l += 2;
            if(*l && cb) cb(l, ctx);
            lb->len = 0;
            lb->overflow = false;
        } else if(c == '\r' || c == '\0') {
            continue;
        } else if(lb->len < MR_LINE_MAX - 1) {
            lb->buf[lb->len++] = (char)c;
        } else {
            lb->overflow = true; /* keep what fits, drop the rest of this line */
        }
    }
}

/* Reads an optional sign and decimal digits. Returns chars used, 0 on failure. */
static int read_int(const char* s, int* out) {
    const char* p = s;
    bool neg = false;
    if(*p == '-') {
        neg = true;
        p++;
    }
    if(!isdigit((unsigned char)*p)) return 0;
    long v = 0;
    while(isdigit((unsigned char)*p)) {
        v = v * 10 + (*p - '0');
        if(v > 100000) return 0;
        p++;
    }
    *out = (int)(neg ? -v : v);
    return (int)(p - s);
}

static bool valid_rssi(int r) {
    return r <= 0 && r >= -127;
}

static void copy_name(char* dst, const char* src, size_t n) {
    if(n > MR_ESSID_MAX - 1) n = MR_ESSID_MAX - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static int hexval(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool mr_parse_mac(const char* s, uint8_t mac[6]) {
    for(int i = 0; i < 6; i++) {
        int hi = hexval(s[i * 3]), lo = hexval(s[i * 3 + 1]);
        if(hi < 0 || lo < 0) return false;
        if(i < 5 && s[i * 3 + 2] != ':') return false;
        mac[i] = (uint8_t)(hi << 4 | lo);
    }
    return true;
}

bool mr_mac_is_broadcast(const uint8_t mac[6]) {
    for(int i = 0; i < 6; i++)
        if(mac[i] != 0xFF) return false;
    return true;
}

bool mr_mac_is_random(const uint8_t mac[6]) {
    return (mac[0] & 0x02) != 0;
}

bool mr_parse_foxhunt(const char* line, MrFoxhunt* out) {
    static const char marker[] = " RSSI: ";
    const char* last = NULL;
    for(const char* p = strstr(line, marker); p; p = strstr(p + 1, marker))
        last = p;
    if(!last) return false;
    const char* s = line;
    while(*s == ' ')
        s++;
    if(s >= last) return false; /* no name */
    int rssi, used = read_int(last + sizeof(marker) - 1, &rssi);
    if(!used || last[sizeof(marker) - 1 + used] != '\0' || !valid_rssi(rssi)) return false;
    copy_name(out->name, line, (size_t)(last - line));
    out->rssi = rssi;
    return true;
}

bool mr_parse_deauth(const char* line, MrDeauth* out) {
    const char* p = line;
    int rssi, ch, used;
    if(!(used = read_int(p, &rssi)) || !valid_rssi(rssi)) return false;
    p += used;
    if(strncmp(p, " Ch: ", 5) != 0) return false;
    p += 5;
    if(!(used = read_int(p, &ch)) || ch < 1 || ch > 14) return false;
    p += used;
    if(*p++ != ' ') return false;
    if(strlen(p) < 17 || !mr_parse_mac(p, out->src)) return false;
    p += 17;
    if(strncmp(p, " -> ", 4) != 0) return false;
    p += 4;
    if(strlen(p) < 17 || !mr_parse_mac(p, out->dst)) return false;
    p += 17;
    while(*p == ' ')
        p++;
    if(*p != '\0') return false;
    out->rssi = rssi;
    out->ch = ch;
    return true;
}

/* "[<n>]" at p; returns chars used or 0. */
static int read_index(const char* p, int* out) {
    if(*p != '[') return 0;
    int used = read_int(p + 1, out);
    if(!used || *out < 0 || p[1 + used] != ']') return 0;
    return used + 2;
}

bool mr_parse_ap(const char* line, MrAp* out) {
    const char* p = line;
    int idx, ch, used;
    if(!(used = read_index(p, &idx))) return false;
    p += used;
    if(strncmp(p, "[CH:", 4) != 0) return false;
    p += 4;
    if(!(used = read_int(p, &ch)) || ch < 1 || ch > 196) return false;
    p += used;
    if(strncmp(p, "] ", 2) != 0) return false;
    p += 2;

    size_t n = strlen(p);
    bool selected = false;
    static const char sel[] = " (selected)";
    if(n >= sizeof(sel) - 1 && strcmp(p + n - (sizeof(sel) - 1), sel) == 0) {
        selected = true;
        n -= sizeof(sel) - 1;
    }
    /* The RSSI is the last space-separated token; everything before it is the name. */
    size_t sp = n;
    while(sp > 0 && p[sp - 1] != ' ')
        sp--;
    if(sp == 0) return false;
    char num[8];
    size_t numlen = n - sp;
    if(numlen == 0 || numlen >= sizeof(num)) return false;
    memcpy(num, p + sp, numlen);
    num[numlen] = '\0';
    int rssi;
    if(read_int(num, &rssi) != (int)numlen || !valid_rssi(rssi)) return false;

    out->index = idx;
    out->ch = ch;
    out->rssi = rssi;
    out->selected = selected;
    copy_name(out->essid, p, sp - 1);
    return true;
}

bool mr_parse_sta_header(const char* line, int* ap_index) {
    int idx, used = read_index(line, &idx);
    size_t n = strlen(line);
    if(!used || n < 2 || line[n - 1] != ':') return false;
    *ap_index = idx;
    return true;
}

bool mr_parse_sta(const char* line, int* sta_index, uint8_t mac[6], bool* selected) {
    if(strncmp(line, "  ", 2) != 0) return false;
    const char* p = line + 2;
    int idx, used = read_index(p, &idx);
    if(!used || p[used] != ' ') return false;
    p += used + 1;
    if(strlen(p) < 17 || !mr_parse_mac(p, mac)) return false;
    p += 17;
    if(*p == '\0')
        *selected = false;
    else if(strcmp(p, " (selected)") == 0)
        *selected = true;
    else
        return false;
    *sta_index = idx;
    return true;
}

/* "<rssi> Ch: <ch> <mac> ESSID: " prefix shared by sniffbeacon and scanall.
 * Returns a pointer to the name, or NULL. */
static const char* beacon_head(const char* line, MrBeacon* out) {
    const char* p = line;
    int rssi, ch, used;
    if(!(used = read_int(p, &rssi)) || !valid_rssi(rssi)) return NULL;
    p += used;
    if(strncmp(p, " Ch: ", 5) != 0) return NULL;
    p += 5;
    if(!(used = read_int(p, &ch)) || ch < 1 || ch > 14) return NULL;
    p += used;
    if(*p++ != ' ') return NULL;
    if(strlen(p) < 17 || !mr_parse_mac(p, out->bssid)) return NULL;
    p += 17;
    if(strncmp(p, " ESSID: ", 8) != 0) return NULL;
    out->rssi = rssi;
    out->ch = ch;
    return p + 8;
}

static size_t trim_right(const char* s, size_t n) {
    while(n > 0 && s[n - 1] == ' ')
        n--;
    return n;
}

bool mr_parse_beacon(const char* line, MrBeacon* out) {
    const char* name = beacon_head(line, out);
    if(!name) return false;
    copy_name(out->essid, name, trim_right(name, strlen(name)));
    return true;
}

static bool is_hex2(const char* s) {
    return hexval(s[0]) >= 0 && hexval(s[1]) >= 0;
}

bool mr_parse_scan_ap(const char* line, MrBeacon* out) {
    const char* name = beacon_head(line, out);
    if(!name) return false;
    size_t n = trim_right(name, strlen(name));
    /* drop the two trailing beacon bytes " HH HH" */
    if(n < 6 || name[n - 6] != ' ' || name[n - 3] != ' ' || !is_hex2(name + n - 5) ||
       !is_hex2(name + n - 2))
        return false;
    n -= 6;
    /* hidden network: the name is the BSSID itself (after one extra space) */
    const char* s = name;
    while(n > 0 && *s == ' ')
        s++, n--;
    uint8_t mac[6];
    if(n == 17 && mr_parse_mac(s, mac) && memcmp(mac, out->bssid, 6) == 0) n = 0;
    copy_name(out->essid, s, n);
    return true;
}

bool mr_parse_scan_sta(const char* line, uint8_t sta[6], uint8_t ap[6]) {
    int count, used = read_int(line, &count);
    if(!used || count < 0 || strncmp(line + used, ": ", 2) != 0) return false;
    const char* p = line + used + 2;
    bool sta_first;
    if(strncmp(p, "sta: ", 5) == 0)
        sta_first = true;
    else if(strncmp(p, "ap: ", 4) == 0)
        sta_first = false;
    else
        return false;
    p += sta_first ? 5 : 4;
    uint8_t a[6], b[6];
    if(strlen(p) < 17 || !mr_parse_mac(p, a)) return false;
    p += 17;
    const char* mid = sta_first ? " -> ap: " : " -> sta: ";
    size_t ml = strlen(mid);
    if(strncmp(p, mid, ml) != 0) return false;
    p += ml;
    if(strlen(p) < 17 || !mr_parse_mac(p, b)) return false;
    p += 17;
    while(*p == ' ')
        p++;
    if(*p) return false;
    memcpy(sta, sta_first ? a : b, 6);
    memcpy(ap, sta_first ? b : a, 6);
    return true;
}

/* "<spaces>Key: value" -> value, or NULL */
static const char* field(const char* line, const char* key) {
    while(*line == ' ')
        line++;
    size_t k = strlen(key);
    if(strncmp(line, key, k) != 0 || strncmp(line + k, ": ", 2) != 0) {
        /* "Key:" with nothing after it */
        if(strncmp(line, key, k) == 0 && line[k] == ':' && line[k + 1] == '\0')
            return line + k + 1;
        return NULL;
    }
    return line + k + 2;
}

static void copy_str(char* dst, size_t cap, const char* src) {
    size_t n = trim_right(src, strlen(src));
    if(n > cap - 1) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static bool full_int(const char* s, int* out) {
    int used = read_int(s, out);
    return used && s[used] == '\0';
}

bool mr_parse_info_line(const char* line, MrApInfo* out) {
    const char* v;
    out->first_field = false;
    if((v = field(line, "ESSID"))) {
        copy_name(out->essid, v, trim_right(v, strlen(v)));
        out->first_field = true;
        return true;
    }
    if((v = field(line, "BSSID"))) {
        if(strlen(v) < 17 || !mr_parse_mac(v, out->bssid)) return false;
        out->has_bssid = true;
        return true;
    }
    if((v = field(line, "Channel"))) return full_int(v, &out->ch);
    if((v = field(line, "RSSI"))) return full_int(v, &out->rssi);
    if((v = field(line, "Frames"))) return full_int(v, &out->frames);
    if((v = field(line, "Stations"))) return full_int(v, &out->stations);
    if((v = field(line, "Brand"))) {
        copy_str(out->brand, sizeof(out->brand), v);
        return true;
    }
    if((v = field(line, "Security"))) {
        copy_str(out->security, sizeof(out->security), v);
        return true;
    }
    return false;
}

bool mr_parse_suspect(const char* line, MrSuspect* out) {
    const char* p = line;
    int used;
    if(strncmp(p, "MAC: ", 5) != 0) return false;
    p += 5;
    if(strlen(p) < 17 || !mr_parse_mac(p, out->mac)) return false;
    p += 17;
    if(strncmp(p, " CH: ", 5) != 0) return false;
    p += 5;
    if(!(used = read_int(p, &out->ch)) || out->ch < 1 || out->ch > 196) return false;
    p += used;
    if(strncmp(p, " RSSI: ", 7) != 0) return false;
    p += 7;
    if(!(used = read_int(p, &out->rssi)) || !valid_rssi(out->rssi)) return false;
    p += used;
    out->det[0] = '\0';
    out->ssids = 0;
    if(strncmp(p, " DET: ", 6) == 0) {
        p += 6;
        const char* e = strstr(p, " SSID: ");
        if(!e) return false;
        size_t n = (size_t)(e - p);
        if(n > sizeof(out->det) - 1) n = sizeof(out->det) - 1;
        memcpy(out->det, p, n);
        out->det[n] = '\0';
        p = e;
    } else if(strncmp(p, " SSIDs: ", 8) == 0) {
        p += 8;
        if(!(used = read_int(p, &out->ssids)) || out->ssids < 0) return false;
        p += used;
    }
    if(strncmp(p, " SSID: ", 7) == 0)
        p += 7;
    else if(strcmp(p, " SSID:") == 0)
        p += 6;
    else
        return false;
    copy_name(out->ssid, p, trim_right(p, strlen(p)));
    return true;
}

bool mr_parse_sae(const char* line, uint8_t src[6], uint8_t dst[6]) {
    if(strlen(line) < 38 || !mr_parse_mac(line, src)) return false;
    if(strncmp(line + 17, " -> ", 4) != 0 || !mr_parse_mac(line + 21, dst)) return false;
    char c = line[38];
    return c == '\0' || c == ' ';
}

bool mr_parse_pwn_name(const char* line, char name[MR_ESSID_MAX]) {
    if(strncmp(line, "Name: ", 6) != 0) return false;
    copy_name(name, line + 6, trim_right(line + 6, strlen(line + 6)));
    return true;
}

bool mr_parse_pwn_count(const char* line, int* count) {
    if(strncmp(line, "Pwnd #: ", 8) != 0) return false;
    return full_int(line + 8, count);
}

bool mr_parse_setting_value(const char* line, bool* value) {
    if(strcmp(line, "Value: true") == 0)
        *value = true;
    else if(strcmp(line, "Value: false") == 0)
        *value = false;
    else
        return false;
    return true;
}
