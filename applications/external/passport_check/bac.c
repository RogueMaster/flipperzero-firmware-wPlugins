#include "bac.h"
#include <mbedtls/des.h>
#include <mbedtls/sha1.h>
#include <string.h>

// ICAO Doc 9303-11, BAC and secure messaging. Only SELECT, GET CHALLENGE,
// EXTERNAL AUTHENTICATE, and protected SELECT EF.SOD / READ BINARY are used.
typedef struct {
    uint8_t enc[16], mac[16], ssc[8];
    uint8_t tx[48], rx[256], plain[128], scratch[272];
    uint8_t mrz[24], seed[20], expected[8];
    ReadInfo info;
    Exchange exchange;
    void* ctx;
} Session;

void wipe(void* data, size_t n) {
    volatile uint8_t* p = data;
    while(n--)
        *p++ = 0;
}

// Required by the vendored Mbed TLS primitives. Not exported to FAPs by firmware.
void mbedtls_platform_zeroize(void* buf, size_t len) {
    wipe(buf, len);
}

char check_digit(const char* field, size_t n) {
    static const unsigned weights[] = {7, 3, 1};
    unsigned sum = 0;
    for(size_t i = 0; i < n; i++) {
        char c = field[i];
        unsigned v;
        if(c >= 'A' && c <= 'Z')
            v = c - 'A' + 10;
        else if(c >= '0' && c <= '9')
            v = c - '0';
        else if(c == '<')
            v = 0;
        else
            return 0;
        sum += v * weights[i % 3];
    }
    return (char)('0' + sum % 10);
}

bool valid_date(const char* v) {
    for(size_t i = 0; i < 6; i++)
        if(v[i] < '0' || v[i] > '9') return false;
    unsigned y = (v[0] - '0') * 10 + v[1] - '0';
    unsigned m = (v[2] - '0') * 10 + v[3] - '0';
    unsigned d = (v[4] - '0') * 10 + v[5] - '0';
    static const uint8_t days[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m && m <= 12 && d && d <= (unsigned)days[m] + (m == 2 && !(y % 4));
}

static bool same8(const uint8_t* a, const uint8_t* b) {
    uint8_t diff = 0;
    for(size_t i = 0; i < 8; i++)
        diff |= a[i] ^ b[i];
    return diff == 0;
}

static bool derive(Session* s) {
    uint8_t in[20] = {0}, hash[20];
    memcpy(in, s->seed, 16);
    bool ok = true;
    for(int i = 1; i <= 2; i++) {
        in[19] = i;
        if(mbedtls_sha1(in, sizeof(in), hash)) {
            ok = false;
            break;
        }
        mbedtls_des_key_set_parity(hash);
        mbedtls_des_key_set_parity(hash + 8);
        memcpy(i == 1 ? s->enc : s->mac, hash, 16);
    }
    wipe(in, sizeof(in));
    wipe(hash, sizeof(hash));
    return ok;
}

static bool cipher(Session* s, bool encrypt, const uint8_t* in, size_t n, uint8_t* out) {
    mbedtls_des3_context des;
    mbedtls_des3_init(&des);
    uint8_t iv[8] = {0};
    int ret = encrypt ? mbedtls_des3_set2key_enc(&des, s->enc) :
                        mbedtls_des3_set2key_dec(&des, s->enc);
    if(!ret)
        ret = mbedtls_des3_crypt_cbc(
            &des, encrypt ? MBEDTLS_DES_ENCRYPT : MBEDTLS_DES_DECRYPT, n, iv, in, out);
    mbedtls_des3_free(&des);
    wipe(iv, sizeof(iv));
    return !ret;
}

// ISO 9797-1, MAC algorithm 3, padding method 2. The prefix in scratch is
// either the ciphertext (mutual auth) or SSC followed by the protected data.
static bool mac(Session* s, size_t n, uint8_t out[8]) {
    if(n > sizeof(s->scratch) - 8) return false;
    s->scratch[n++] = 0x80;
    while(n % 8)
        s->scratch[n++] = 0;
    uint8_t block[8] = {0};
    mbedtls_des_context des;
    mbedtls_des_init(&des);
    int ret = mbedtls_des_setkey_enc(&des, s->mac);
    for(size_t i = 0; !ret && i < n; i += 8) {
        for(size_t j = 0; j < 8; j++)
            block[j] ^= s->scratch[i + j];
        ret = mbedtls_des_crypt_ecb(&des, block, block);
    }
    if(!ret) ret = mbedtls_des_setkey_dec(&des, s->mac + 8);
    if(!ret) ret = mbedtls_des_crypt_ecb(&des, block, block);
    if(!ret) ret = mbedtls_des_setkey_enc(&des, s->mac);
    if(!ret) ret = mbedtls_des_crypt_ecb(&des, block, out);
    mbedtls_des_free(&des);
    wipe(block, sizeof(block));
    return !ret;
}

static void advance(Session* s) {
    for(int i = 7; i >= 0; i--)
        if(++s->ssc[i]) break;
    memcpy(s->scratch, s->ssc, 8);
}

static ReadStatus transfer(
    Session* s,
    const uint8_t* cmd,
    size_t len,
    size_t* n,
    ReadStatus error,
    const char* stage) {
    s->info = (ReadInfo){.stage = stage};
    size_t got = s->exchange(s->ctx, cmd, len, s->rx, sizeof(s->rx));
    if(got < 2 || got > sizeof(s->rx)) return ReadLink;
    *n = got - 2;
    s->info.received = true;
    s->info.length = *n;
    s->info.sw = ((uint16_t)s->rx[*n] << 8) | s->rx[*n + 1];
    return s->info.sw == 0x9000 ? ReadOk : error;
}

static ReadStatus authenticate(Session* s, const char* fields, const uint8_t* rnd) {
    static const uint8_t select_aid[] = {0, 0xa4, 4, 0x0c, 7, 0xa0, 0, 0, 2, 0x47, 0x10, 1};
    static const uint8_t challenge[] = {0, 0x84, 0, 0, 8};
    static const uint8_t auth[] = {0, 0x82, 0, 0, 40};
    if(!check_digit(fields, 9) || !valid_date(fields + 9) || !valid_date(fields + 15))
        return ReadFormat;
    memcpy(s->mrz, fields, 9);
    s->mrz[9] = check_digit(fields, 9);
    memcpy(s->mrz + 10, fields + 9, 6);
    s->mrz[16] = check_digit(fields + 9, 6);
    memcpy(s->mrz + 17, fields + 15, 6);
    s->mrz[23] = check_digit(fields + 15, 6);
    if(mbedtls_sha1(s->mrz, sizeof(s->mrz), s->seed) || !derive(s)) return ReadIntegrity;

    size_t n;
    ReadStatus r = transfer(s, select_aid, sizeof(select_aid), &n, ReadSelect, "Select");
    if(r != ReadOk) return r;
    r = transfer(s, challenge, sizeof(challenge), &n, ReadAuth, "Challenge");
    if(r != ReadOk) return r;
    if(n != 8) return ReadAuth;
    memcpy(s->plain, rnd, 8);
    memcpy(s->plain + 8, s->rx, 8);
    memcpy(s->plain + 16, rnd + 8, 16);
    memcpy(s->tx, auth, sizeof(auth));
    if(!cipher(s, true, s->plain, 32, s->tx + 5)) return ReadIntegrity;
    memcpy(s->scratch, s->tx + 5, 32);
    if(!mac(s, 32, s->tx + 37)) return ReadIntegrity;
    s->tx[45] = 40;
    r = transfer(s, s->tx, 46, &n, ReadAuth, "BAC auth");
    if(r != ReadOk) return r;
    if(n != 40) return ReadAuth;
    memcpy(s->scratch, s->rx, 32);
    if(!mac(s, 32, s->expected) || !same8(s->expected, s->rx + 32) ||
       !cipher(s, false, s->rx, 32, s->scratch) || !same8(s->scratch, s->plain + 8) ||
       !same8(s->scratch + 8, rnd))
        return ReadIntegrity;
    for(size_t i = 0; i < 16; i++)
        s->seed[i] = rnd[8 + i] ^ s->scratch[16 + i];
    memcpy(s->ssc, s->scratch + 4, 4);
    memcpy(s->ssc + 4, rnd + 4, 4);
    return derive(s) ? ReadOk : ReadIntegrity;
}

// A zero count is the sole SELECT. Keep reads small enough for single-byte
// DO87 lengths and a single frame at the Flipper's negotiated FSD.
static ReadStatus protected_apdu(Session* s, size_t offset, uint8_t count, uint8_t* out) {
    uint8_t* tx = s->tx;
    size_t data_len;
    if(count) {
        uint8_t read[] = {0x0c, 0xb0, offset >> 8, offset, 13, 0x97, 1, count};
        memcpy(tx, read, sizeof(read));
        data_len = 3;
    } else {
        static const uint8_t select[] = {0x0c, 0xa4, 2, 0x0c, 21, 0x87, 9, 1};
        static const uint8_t file_id[8] = {1, 0x1d, 0x80};
        memcpy(tx, select, sizeof(select));
        if(!cipher(s, true, file_id, 8, tx + 8)) return ReadIntegrity;
        data_len = 11;
    }
    advance(s);
    memcpy(s->scratch + 8, tx, 4);
    memset(s->scratch + 12, 0, 4);
    s->scratch[12] = 0x80;
    memcpy(s->scratch + 16, tx + 5, data_len);
    tx[5 + data_len] = 0x8e;
    tx[6 + data_len] = 8;
    if(!mac(s, 16 + data_len, tx + 7 + data_len)) return ReadIntegrity;
    tx[15 + data_len] = 0;

    size_t n;
    ReadStatus r = transfer(
        s,
        tx,
        16 + data_len,
        &n,
        ReadFile,
        !count ? "SOD select" :
        offset ? "SOD read" :
                 "SOD header");
    if(r != ReadOk) return r;
    uint8_t* rx = s->rx;
    if(n < 14 || rx[n - 10] != 0x8e || rx[n - 9] != 8) return ReadIntegrity;
    advance(s);
    memcpy(s->scratch + 8, rx, n - 10);
    if(!mac(s, n - 2, s->expected) || !same8(s->expected, rx + n - 8)) return ReadIntegrity;
    size_t pos = n - 14;
    if(rx[pos] != 0x99 || rx[pos + 1] != 2) return ReadIntegrity;
    s->info.sw = ((uint16_t)rx[pos + 2] << 8) | rx[pos + 3];
    if(s->info.sw != 0x9000) return ReadFile;
    if(!count) return pos ? ReadFormat : ReadOk;
    size_t padded = (count / 8 + 1) * 8;
    if(padded > sizeof(s->plain) || pos != padded + 3 || rx[0] != 0x87 || rx[1] != padded + 1 ||
       rx[2] != 1)
        return ReadFormat;
    if(!cipher(s, false, rx + 3, padded, s->plain) || s->plain[count] != 0x80)
        return ReadIntegrity;
    for(size_t i = count + 1; i < padded; i++)
        if(s->plain[i]) return ReadIntegrity;
    memcpy(out, s->plain, count);
    return ReadOk;
}

ReadStatus read_sod(
    const char fields[21],
    const uint8_t entropy[24],
    Exchange exchange,
    Progress progress,
    void* ctx,
    uint8_t* out,
    size_t* out_len,
    ReadInfo* info) {
    Session s = {.exchange = exchange, .ctx = ctx};
    *out_len = 0;
    ReadStatus r = authenticate(&s, fields, entropy);
    if(r == ReadOk) r = protected_apdu(&s, 0, 0, NULL);
    if(r == ReadOk) r = protected_apdu(&s, 0, 4, out);
    if(r == ReadOk) {
        size_t size = sod_length(out, 4);
        if(size < 5)
            r = ReadFormat;
        else if(size > MAX_FILE)
            r = ReadSize;
        else {
            size_t pos = 4;
            while(pos < size) {
                size_t count = size - pos;
                if(count > 112) count = 112;
                r = protected_apdu(&s, pos, count, out + pos);
                if(r != ReadOk) break;
                pos += count;
                if(progress) progress(ctx, 100 * pos / size);
            }
            if(r == ReadOk) *out_len = size;
        }
    }
    if(r != ReadOk) wipe(out, MAX_FILE);
    if(info) *info = s.info;
    wipe(&s, sizeof(s));
    return r;
}
