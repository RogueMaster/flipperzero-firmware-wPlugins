/* Receive from Phone tests: wire protocol, receive state machine and the UI flow.
 * The test-side "phone" builds every frame exactly the way the web sender page
 * (tools/phone/fmp_receive.html) does and decodes the Flipper's short replies. */
#include "test_common.h"
#include "fake_share_link.h"

#include <stdlib.h>
#include <string.h>

static uint64_t rd64(const uint8_t* p) {
    uint64_t v = 0;
    for(int i = 0; i < 8; i++)
        v |= (uint64_t)p[i] << (8 * i);
    return v;
}

static uint16_t rd16(const uint8_t* p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static void wr64(uint8_t* p, uint64_t v) {
    for(int i = 0; i < 8; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}

static void fill_pattern(uint8_t* buf, size_t len, unsigned seed) {
    uint32_t x = seed * 2654435761U + 12345U;
    for(size_t i = 0; i < len; i++) {
        x = x * 1664525U + 1013904223U;
        buf[i] = (unsigned char)(x >> 24);
    }
}

static uint64_t hash_of(const uint8_t* data, size_t len) {
    return fmp_hash_update(FMP_SHARE_HASH_BASIS, data, len);
}

static bool file_equals(const char* path, const uint8_t* data, size_t len) {
    size_t got = 0;
    char* buf = t_read_all(path, &got);
    bool ok = buf && got == len && (len == 0 || memcmp(buf, data, len) == 0);
    free(buf);
    return ok;
}

/* ---- phone side --------------------------------------------------------- */

typedef struct {
    uint8_t type;
    uint8_t p[FMP_SHARE_TX_MAX];
    uint16_t plen;
    bool valid;
} Tx;

/* Decodes the frame the transport accepted since `*seq` was last updated. */
static Tx tx_take(int* seq) {
    Tx t;
    memset(&t, 0, sizeof(t));
    int now = fake_share_link_tx_seq();
    if(now == *seq) return t;
    *seq = now;
    uint8_t buf[FMP_SHARE_TX_MAX];
    uint16_t len = fake_share_link_last_tx(buf, sizeof(buf));
    if(len < 7 || len > FMP_SHARE_TX_MAX || buf[0] != 'F' || buf[1] != 'M') return t;
    uint16_t plen = rd16(buf + 3);
    if((uint16_t)(7 + plen) != len) return t;
    if(rd16(buf + 5 + plen) != fmp_share_crc16(buf + 2, (size_t)3 + plen)) return t;
    t.type = buf[2];
    t.plen = plen;
    memcpy(t.p, buf + 5, plen);
    t.valid = true;
    return t;
}

/* Ticks until the Flipper hands one frame to the transport. */
static Tx expect_tx(FmpApp* app, int* seq, int max_ticks) {
    Tx t;
    memset(&t, 0, sizeof(t));
    for(int i = 0; i < max_ticks; i++) {
        fmp_share_tick(app);
        t = tx_take(seq);
        if(t.valid) return t;
        if(!fmp_share_active(app)) break;
    }
    return t;
}

static void phone_send_frame(FmpApp* app, uint8_t type, const uint8_t* payload, uint16_t plen) {
    uint8_t f[FMP_SHARE_PHONE_FRAME_MAX];
    uint16_t n = fake_share_build_phone_frame(type, payload, plen, f, sizeof(f));
    if(n) fmp_share_rx_enqueue(app, f, n);
}

static void
    phone_info(FmpApp* app, uint8_t index, uint8_t count, uint64_t size, const char* name) {
    size_t nl = strlen(name);
    if(nl > FMP_SHARE_NAME_MAX) nl = FMP_SHARE_NAME_MAX;
    uint8_t p[10 + FMP_SHARE_NAME_MAX];
    memset(p, 0, sizeof(p));
    p[0] = index;
    p[1] = count;
    wr64(p + 2, size);
    memcpy(p + 10, name, nl);
    phone_send_frame(app, FMP_SHARE_TYPE_INFO, p, (uint16_t)(10 + nl));
}

/* Sends an INFO whose name field is `name_len` raw bytes (up to the largest
 * frame the phone may send: 10 + 126 = 136 payload bytes). */
static void phone_info_raw(
    FmpApp* app,
    uint8_t index,
    uint8_t count,
    uint64_t size,
    const char* name,
    size_t name_len) {
    uint8_t p[FMP_SHARE_PHONE_PAYLOAD_MAX];
    memset(p, 0, sizeof(p));
    p[0] = index;
    p[1] = count;
    wr64(p + 2, size);
    memcpy(p + 10, name, name_len);
    phone_send_frame(app, FMP_SHARE_TYPE_INFO, p, (uint16_t)(10 + name_len));
}

static void phone_data(FmpApp* app, uint64_t offset, const void* data, size_t n) {
    uint8_t p[8 + FMP_SHARE_CHUNK];
    wr64(p, offset);
    if(n) memcpy(p + 8, data, n);
    phone_send_frame(app, FMP_SHARE_TYPE_DATA, p, (uint16_t)(8 + n));
}

static void phone_end(FmpApp* app, uint64_t sent, uint64_t hash, uint8_t status) {
    uint8_t p[17];
    wr64(p, sent);
    wr64(p + 8, hash);
    p[16] = status;
    phone_send_frame(app, FMP_SHARE_TYPE_END, p, 17);
}

static void phone_cancel(FmpApp* app) {
    phone_send_frame(app, FMP_SHARE_TYPE_CANCEL, NULL, 0);
}

/* OFFER: INFO -> ACCEPT. */
static Tx
    offer(FmpApp* app, int* seq, uint8_t index, uint8_t count, uint64_t size, const char* name) {
    phone_info(app, index, count, size, name);
    return expect_tx(app, seq, 20);
}

/* DATA -> ACK. Returns the reply frame (ACK, CANCEL or invalid). */
static Tx send_chunk(FmpApp* app, int* seq, uint64_t offset, const void* data, size_t n) {
    phone_data(app, offset, data, n);
    return expect_tx(app, seq, 20);
}

/* END -> DONE. */
static Tx finish_file(FmpApp* app, int* seq, uint64_t sent, uint64_t hash, uint8_t status) {
    phone_end(app, sent, hash, status);
    return expect_tx(app, seq, 20);
}

/* Drives one complete file the way the sender page does. Returns 0 when the
 * Flipper answered DONE with status 0, 1 when DONE reported a verify failure,
 * 10 + status when the offer was refused with ACCEPT, 20 when the Flipper
 * answered CANCEL instead of the expected reply, and -1 on a protocol problem.
 * `declared` is the size announced in INFO; the END frame reports `len`. */
static int phone_send_full(
    FmpApp* app,
    int* seq,
    uint8_t index,
    uint8_t count,
    const char* name,
    const uint8_t* data,
    size_t len,
    uint64_t declared,
    bool corrupt_hash,
    uint8_t end_status) {
    Tx r = offer(app, seq, index, count, declared, name);
    if(!r.valid) return -1;
    if(r.type == FMP_SHARE_TYPE_CANCEL) return 20;
    if(r.type != FMP_SHARE_TYPE_ACCEPT || r.plen != 1) return -1;
    if(r.p[0] != FMP_SHARE_ACCEPT_OK) return 10 + r.p[0];
    uint64_t hash = FMP_SHARE_HASH_BASIS;
    size_t off = 0;
    while(off < len) {
        size_t n = len - off > FMP_SHARE_CHUNK ? FMP_SHARE_CHUNK : len - off;
        hash = fmp_hash_update(hash, data + off, n);
        r = send_chunk(app, seq, off, data + off, n);
        if(!r.valid) return -1;
        if(r.type == FMP_SHARE_TYPE_CANCEL) return 20;
        if(r.type != FMP_SHARE_TYPE_ACK || r.plen != 8) return -1;
        off += n;
        if(rd64(r.p) != off) return -1;
    }
    if(corrupt_hash) hash ^= 1;
    r = finish_file(app, seq, len, hash, end_status);
    if(!r.valid) return -1;
    if(r.type == FMP_SHARE_TYPE_CANCEL) return 20;
    if(r.type != FMP_SHARE_TYPE_DONE || r.plen != 2) return -1;
    if(r.p[0] != index) return -1;
    return r.p[1] ? 1 : 0;
}

static int phone_send(
    FmpApp* app,
    int* seq,
    uint8_t index,
    uint8_t count,
    const char* name,
    const void* data,
    size_t len) {
    return phone_send_full(app, seq, index, count, name, data, len, len, false, 0);
}

/* ---- protocol ----------------------------------------------------------- */

static void test_crc16(void) {
    T_BEGIN("share.crc16");
    static const uint8_t v[] = "123456789";
    CHECK_INT(fmp_share_crc16(v, 9), 0x29B1); /* CRC-16/CCITT-FALSE check value */
    static const uint8_t z[1] = {0};
    CHECK_INT(fmp_share_crc16(z, 0), 0xFFFF);
    static const uint8_t one[1] = {0};
    CHECK_INT(fmp_share_crc16(one, 1), 0xE1F0);
    static const uint8_t ff[1] = {0xFF};
    CHECK_INT(fmp_share_crc16(ff, 1), 0xFF00);
}

static void test_receive_single(void) {
    T_BEGIN("share.receive_single");
    t_wipe_all();
    t_dir("/ext/docs");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    CHECK_INT(s->phase, FmpShareIdle);
    CHECK(!fmp_share_active(app));
    fmp_share_tick(app); /* idle tick is a no-op */
    CHECK_INT(s->phase, FmpShareIdle);

    CHECK(fmp_share_link_start(app));
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    CHECK_INT(s->phase, FmpShareWaitInfo);
    CHECK(fmp_share_active(app));
    CHECK_INT(app->share_return, FmpScreenBrowse);
    CHECK(s->tx_frame != NULL);
    CHECK(s->ring != NULL);
    CHECK(s->rx_buf != NULL);
    CHECK(s->rx != NULL);
    CHECK_STR(s->rx->dir, "/ext/docs");
    CHECK_STR(fmp_share_current_name(app), "");
    CHECK_INT(s->saved_count, 0);

    /* Nothing is transmitted while waiting for the phone. */
    for(int i = 0; i < 10; i++)
        fmp_share_tick(app);
    CHECK_INT(fake_share_link_tx_seq(), 0);
    CHECK_INT(s->phase, FmpShareWaitInfo);

    /* INFO -> ACCEPT [0]; the file is created and the Flipper waits for DATA. */
    static const char body[] = "Hello from phone!";
    size_t body_len = sizeof(body) - 1; /* 17 bytes */
    Tx r = offer(app, &seq, 0, 1, body_len, "hello.txt");
    CHECK(r.valid);
    CHECK_INT(r.type, FMP_SHARE_TYPE_ACCEPT);
    CHECK_INT(r.plen, 1);
    CHECK_INT(r.p[0], FMP_SHARE_ACCEPT_OK);
    CHECK_INT(s->phase, FmpShareData);
    CHECK(s->file != NULL);
    CHECK_INT(s->file_size, body_len);
    CHECK_INT(s->file_index, 0);
    CHECK_INT(s->file_count, 1);
    CHECK_INT(s->received, 0);
    CHECK_INT(s->hash, FMP_SHARE_HASH_BASIS);
    CHECK_STR(s->rx->path, "/ext/docs/hello.txt");
    CHECK_STR(fmp_share_current_name(app), "hello.txt");
    CHECK(t_exists("/ext/docs/hello.txt"));

    /* One DATA frame -> ACK carries the cumulative byte count. */
    r = send_chunk(app, &seq, 0, body, body_len);
    CHECK(r.valid);
    CHECK_INT(r.type, FMP_SHARE_TYPE_ACK);
    CHECK_INT(r.plen, 8);
    CHECK_INT(rd64(r.p), body_len);
    CHECK_INT(s->phase, FmpShareData);
    CHECK_INT(s->received, body_len);
    CHECK_INT(s->hash, hash_of((const uint8_t*)body, body_len));

    /* END -> DONE [index, 0]; the file is kept and closed. */
    r = finish_file(app, &seq, body_len, hash_of((const uint8_t*)body, body_len), 0);
    CHECK(r.valid);
    CHECK_INT(r.type, FMP_SHARE_TYPE_DONE);
    CHECK_INT(r.plen, 2);
    CHECK_INT(r.p[0], 0);
    CHECK_INT(r.p[1], FMP_SHARE_DONE_OK);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK(!fmp_share_active(app));
    CHECK(s->file == NULL);
    CHECK_INT(s->saved_count, 1);
    CHECK_INT(s->rx->path[0], 0);
    CHECK_STR(s->error, "");
    CHECK(file_equals("/ext/docs/hello.txt", (const uint8_t*)body, body_len));
    CHECK_INT(t_count_entries("/ext/docs"), 1);
    CHECK_INT(fake_share_link_tx_seq(), 3); /* ACCEPT, ACK, DONE */

    /* A finished transfer sends nothing more. */
    for(int i = 0; i < 5; i++)
        fmp_share_tick(app);
    CHECK_INT(fake_share_link_tx_seq(), 3);
    CHECK_INT(s->phase, FmpShareDone);
    t_app_free(app);
}

static void test_receive_multi_chunk_and_batch(void) {
    T_BEGIN("share.receive_multi");
    t_wipe_all();
    t_dir("/ext/docs");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    CHECK(fmp_share_link_start(app));
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));

    uint8_t photo[300];
    fill_pattern(photo, sizeof(photo), 5);
    uint64_t hash = FMP_SHARE_HASH_BASIS;

    /* File 1 of 2: 300 bytes -> 128 + 128 + 44. */
    Tx r = offer(app, &seq, 0, 2, sizeof(photo), "photo.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.plen == 1);
    CHECK_INT(r.p[0], FMP_SHARE_ACCEPT_OK);

    r = send_chunk(app, &seq, 0, photo, 128);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && r.plen == 8);
    CHECK_INT(rd64(r.p), 128);
    CHECK_INT(s->received, 128);
    hash = fmp_hash_update(hash, photo, 128);

    r = send_chunk(app, &seq, 128, photo + 128, 128);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && r.plen == 8);
    CHECK_INT(rd64(r.p), 256);
    CHECK_INT(s->received, 256);
    hash = fmp_hash_update(hash, photo + 128, 128);

    r = send_chunk(app, &seq, 256, photo + 256, 44);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && r.plen == 8);
    CHECK_INT(rd64(r.p), 300);
    CHECK_INT(s->received, 300);
    hash = fmp_hash_update(hash, photo + 256, 44);
    CHECK_INT(hash, s->hash);

    /* DONE for file 1: good, but not the last file, so back to WaitInfo. */
    r = finish_file(app, &seq, 300, hash, 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.plen == 2);
    CHECK_INT(r.p[0], 0);
    CHECK_INT(r.p[1], FMP_SHARE_DONE_OK);
    CHECK_INT(s->phase, FmpShareWaitInfo);
    CHECK(fmp_share_active(app));
    CHECK(s->file == NULL);
    CHECK_INT(s->saved_count, 1);
    CHECK(file_equals("/ext/docs/photo.bin", photo, sizeof(photo)));
    CHECK_INT(t_count_entries("/ext/docs"), 1);

    /* File 2 of 2: 5 bytes in a single frame -> the session ends in Done. */
    static const char note[] = "hello";
    r = offer(app, &seq, 1, 2, 5, "notes.txt");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.plen == 1);
    CHECK_INT(r.p[0], FMP_SHARE_ACCEPT_OK);
    CHECK_INT(s->file_index, 1);
    CHECK_INT(s->file_count, 2);
    CHECK_INT(s->received, 0); /* counters reset for the second file */
    CHECK_INT(s->file_size, 5);

    r = send_chunk(app, &seq, 0, note, 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && r.plen == 8);
    CHECK_INT(rd64(r.p), 5);
    r = finish_file(app, &seq, 5, hash_of((const uint8_t*)note, 5), 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.plen == 2);
    CHECK_INT(r.p[0], 1);
    CHECK_INT(r.p[1], FMP_SHARE_DONE_OK);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK(!fmp_share_active(app));
    CHECK_INT(s->saved_count, 2);
    CHECK(file_equals("/ext/docs/notes.txt", (const uint8_t*)note, 5));
    CHECK_INT(t_count_entries("/ext/docs"), 2);
    CHECK_INT(fake_share_link_tx_seq(), 8); /* 2 ACCEPT + 4 ACK + 2 DONE */

    /* A single file in a one-file batch is marked as the last one. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    r = offer(app, &seq, 0, 1, 130, "one.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, photo, 128);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 128);
    r = send_chunk(app, &seq, 128, photo + 128, 2);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 130);
    r = finish_file(app, &seq, 130, hash_of(photo, 130), 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[0] == 0 && r.p[1] == FMP_SHARE_DONE_OK);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK_INT(s->saved_count, 1);
    CHECK(file_equals("/ext/docs/one.bin", photo, 130));
    CHECK_INT(t_count_entries("/ext/docs"), 3);
    t_app_free(app);
}

static void test_receive_empty_file(void) {
    T_BEGIN("share.receive_empty");
    t_wipe_all();
    t_dir("/ext/docs");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    CHECK(fmp_share_link_start(app));
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));

    Tx r = offer(app, &seq, 0, 1, 0, "empty.txt");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    CHECK_INT(s->phase, FmpShareData);
    CHECK(s->file != NULL);

    /* No DATA frames at all: END with size 0 and the FNV basis hash. */
    r = finish_file(app, &seq, 0, FMP_SHARE_HASH_BASIS, 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.plen == 2);
    CHECK_INT(r.p[0], 0);
    CHECK_INT(r.p[1], FMP_SHARE_DONE_OK);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK_INT(s->saved_count, 1);
    CHECK(t_exists("/ext/docs/empty.txt"));
    CHECK_INT(t_size("/ext/docs/empty.txt"), 0);
    CHECK_INT(fake_share_link_tx_seq(), 2); /* ACCEPT, DONE */
    t_app_free(app);
}

static void test_unique_names(void) {
    T_BEGIN("share.unique_names");
    t_wipe_all();
    t_dir("/ext/docs");
    t_put("/ext/docs/hello.txt", "first");
    t_put("/ext/docs/hello (1).txt", "second");
    t_put("/ext/docs/notes", "plain");
    t_put("/ext/docs/notes (1)", "plain one");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    CHECK(fmp_share_link_start(app));
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));

    /* "hello.txt" and "hello (1).txt" exist -> "hello (2).txt". */
    static const uint8_t n1[] = "new hello";
    CHECK_INT(phone_send(app, &seq, 0, 3, "hello.txt", n1, 9), 0);
    CHECK_INT(s->phase, FmpShareWaitInfo);
    CHECK_STR(fmp_share_current_name(app), "hello (2).txt");
    CHECK(file_equals("/ext/docs/hello (2).txt", n1, 9));
    CHECK(file_equals("/ext/docs/hello.txt", (const uint8_t*)"first", 5));
    CHECK(file_equals("/ext/docs/hello (1).txt", (const uint8_t*)"second", 6));

    /* A name without an extension gets the number at the end. */
    static const uint8_t n2[] = "plain new";
    CHECK_INT(phone_send(app, &seq, 1, 3, "notes", n2, 9), 0);
    CHECK_STR(fmp_share_current_name(app), "notes (2)");
    CHECK(file_equals("/ext/docs/notes (2)", n2, 9));
    CHECK(file_equals("/ext/docs/notes", (const uint8_t*)"plain", 5));

    /* A dot-file without another dot keeps its name when numbering. */
    t_put("/ext/docs/.hidden", "h");
    static const uint8_t n3[] = "x";
    CHECK_INT(phone_send(app, &seq, 2, 3, ".hidden", n3, 1), 0);
    CHECK_STR(fmp_share_current_name(app), ".hidden (1)");
    CHECK(file_equals("/ext/docs/.hidden (1)", n3, 1));
    CHECK(file_equals("/ext/docs/.hidden", (const uint8_t*)"h", 1));

    CHECK_INT(s->phase, FmpShareDone);
    CHECK_INT(s->saved_count, 3);
    CHECK_INT(t_count_entries("/ext/docs"), 8);
    t_app_free(app);
}

static void test_name_cleaning(void) {
    T_BEGIN("share.name_cleaning");
    t_wipe_all();
    t_dir("/ext/docs");
    t_put("/ext/docs/keep.txt", "k");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    CHECK(fmp_share_link_start(app));

    struct {
        const char* offered;
        const char* saved;
    } ok[] = {
        {"a/b:c*d?e", "a_b_c_d_e"},
        {"../evil.txt", ".._evil.txt"},
        {"trail... ", "trail"},
        {"  lead.txt", "lead.txt"},
        {"back\\slash|name", "back_slash_name"},
        {"quote\"<x>", "quote__x_"},
    };
    static const uint8_t payload[] = "payload";
    for(size_t i = 0; i < sizeof(ok) / sizeof(ok[0]); i++) {
        CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
        int rc = phone_send(app, &seq, 0, 1, ok[i].offered, payload, 7);
        if(rc != 0) printf("    [%s] offered \"%s\" rc=%d\n", g_current_test, ok[i].offered, rc);
        CHECK_INT(rc, 0);
        CHECK_INT(s->phase, FmpShareDone);
        char path[FMP_PATH_MAX];
        snprintf(path, sizeof(path), "/ext/docs/%s", ok[i].saved);
        CHECK_STR(fmp_share_current_name(app), ok[i].saved);
        CHECK(t_exists(path));
        CHECK(file_equals(path, payload, 7));
    }
    CHECK(t_exists("/ext/docs/keep.txt"));
    CHECK(!t_exists("/ext/evil.txt"));
    CHECK(!t_exists("/ext/docs/evil.txt"));
    CHECK_INT(t_count_entries("/ext/docs"), 7); /* keep.txt + six cleaned names */

    /* A name longer than the 120-byte limit is cut, never rejected. */
    char longname[140];
    memset(longname, 'a', 126);
    longname[126] = 0;
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    phone_info_raw(app, 0, 1, 7, longname, 126); /* largest INFO the phone may send */
    Tx r = expect_tx(app, &seq, 20);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    CHECK_INT(strlen(fmp_share_current_name(app)), FMP_SHARE_NAME_MAX);
    r = send_chunk(app, &seq, 0, payload, 7);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 7);
    r = finish_file(app, &seq, 7, hash_of(payload, 7), 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[1] == FMP_SHARE_DONE_OK);
    char expected[FMP_PATH_MAX];
    snprintf(expected, sizeof(expected), "/ext/docs/%.120s", longname);
    CHECK(t_exists(expected));
    CHECK_INT(s->saved_count, 1);

    /* Names that cannot be saved are refused with ACCEPT [1]. */
    const char* bad[] = {"", "...", "   ", " . "};
    for(size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
        r = offer(app, &seq, 0, 1, 7, bad[i]);
        CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.plen == 1);
        CHECK_INT(r.p[0], FMP_SHARE_ACCEPT_BAD_NAME);
        CHECK_INT(s->phase, FmpShareError);
        CHECK_STR(s->error, "Bad file name");
        CHECK(s->file == NULL);
        CHECK(!fmp_share_active(app));
        CHECK_INT(s->rx->path[0], 0);
        CHECK_INT(t_count_entries("/ext/docs"), 8); /* keep.txt + six + the long one */
    }
    t_app_free(app);
}

static void test_accept_refusals(void) {
    T_BEGIN("share.accept_refusals");
    t_wipe_all();
    t_dir("/ext/docs");
    t_dir("/ext/.file_manager_pro");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    CHECK(fmp_share_link_start(app));

    /* More bytes announced than the card can hold -> ACCEPT [2]. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    Tx r = offer(app, &seq, 0, 1, 1ULL << 62, "huge.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.plen == 1);
    CHECK_INT(r.p[0], FMP_SHARE_ACCEPT_NO_SPACE);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "Not enough space");
    CHECK(s->file == NULL);
    CHECK(!fmp_share_active(app));
    CHECK_INT(s->rx->path[0], 0);
    CHECK(!t_exists("/ext/docs/huge.bin"));
    CHECK_INT(t_count_entries("/ext/docs"), 0);
    for(int i = 0; i < 5; i++)
        fmp_share_tick(app); /* Error is final */
    CHECK_INT(fake_share_link_tx_seq(), 1);

    /* Folder that is not there -> ACCEPT [3]. */
    CHECK(fmp_share_begin_receive(app, "/ext/missing", FmpScreenBrowse));
    r = offer(app, &seq, 0, 1, 4, "x.txt");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_NO_CREATE);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "Cannot create file");
    CHECK(s->file == NULL);
    CHECK(!t_exists("/ext/missing/x.txt"));

    /* The app's private folder is not writable -> ACCEPT [3]. */
    CHECK(fmp_share_begin_receive(app, FMP_BASE_DIR, FmpScreenBrowse));
    r = offer(app, &seq, 0, 1, 4, "x.txt");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_NO_CREATE);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "Cannot create file");
    CHECK(!t_exists(FMP_BASE_DIR "/x.txt"));
    CHECK_INT(t_count_entries(FMP_BASE_DIR), 0);

    /* "/ext" itself accepts new files even though it cannot be renamed. */
    CHECK(fmp_share_begin_receive(app, "/ext", FmpScreenBrowse));
    static const uint8_t one[] = "R";
    CHECK_INT(phone_send(app, &seq, 0, 1, "root.txt", one, 1), 0);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK(file_equals("/ext/root.txt", one, 1));

    /* "/int" is read-only for the app -> ACCEPT [3]. */
    CHECK(fmp_share_begin_receive(app, "/int", FmpScreenBrowse));
    r = offer(app, &seq, 0, 1, 4, "x.txt");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_NO_CREATE);
    CHECK_INT(s->phase, FmpShareError);
    CHECK(!t_exists("/int/x.txt"));
    t_app_free(app);
}

static void test_verify_failures(void) {
    T_BEGIN("share.verify_fail");
    t_wipe_all();
    t_dir("/ext/docs");
    t_put("/ext/docs/keep.txt", "keep");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    CHECK(fmp_share_link_start(app));
    static const uint8_t body[] = "hello";

    /* 1. Hash mismatch in END. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    Tx r = offer(app, &seq, 3, 5, 5, "bad.txt");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, body, 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 5);
    CHECK(t_exists("/ext/docs/bad.txt")); /* partial file on disk while receiving */
    r = finish_file(app, &seq, 5, hash_of(body, 5) ^ 1, 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.plen == 2);
    CHECK_INT(r.p[0], 3); /* DONE echoes the index of the offered file */
    CHECK_INT(r.p[1], FMP_SHARE_DONE_VERIFY);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "File did not verify");
    CHECK(s->file == NULL);
    CHECK(!fmp_share_active(app));
    CHECK(!t_exists("/ext/docs/bad.txt"));
    CHECK_INT(t_count_entries("/ext/docs"), 1);
    CHECK_INT(s->saved_count, 0);
    CHECK(!t_exists(FMP_BASE_DIR "/recycle/bad.txt"));

    /* 2. END says the phone could not read the whole file (status 1). */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    r = offer(app, &seq, 0, 1, 5, "st.txt");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, body, 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 5);
    r = finish_file(app, &seq, 5, hash_of(body, 5), 1);
    CHECK(
        r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[0] == 0 &&
        r.p[1] == FMP_SHARE_DONE_VERIFY);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "File did not verify");
    CHECK(!t_exists("/ext/docs/st.txt"));
    CHECK_INT(t_count_entries("/ext/docs"), 1);

    /* 3. END reports a shorter size than what was received. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    r = offer(app, &seq, 0, 1, 5, "short.txt");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, body, 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 5);
    r = finish_file(app, &seq, 4, hash_of(body, 5), 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[1] == FMP_SHARE_DONE_VERIFY);
    CHECK_INT(s->phase, FmpShareError);
    CHECK(!t_exists("/ext/docs/short.txt"));

    /* 4. END arrives before all announced bytes: reported size differs. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    r = offer(app, &seq, 0, 1, 10, "early.txt");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, body, 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 5);
    r = finish_file(app, &seq, 10, hash_of(body, 5), 0); /* claims 10, only 5 hashed */
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[1] == FMP_SHARE_DONE_VERIFY);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "File did not verify");
    CHECK(!t_exists("/ext/docs/early.txt"));
    CHECK_INT(t_count_entries("/ext/docs"), 1);

    /* The screen recovers: a new session right after an error succeeds. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    CHECK_INT(s->saved_count, 0);
    CHECK_INT(s->error[0], 0);
    CHECK_INT(phone_send(app, &seq, 0, 1, "good.txt", body, 5), 0);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK_INT(s->saved_count, 1);
    CHECK(file_equals("/ext/docs/good.txt", body, 5));
    t_app_free(app);
}

static void test_data_out_of_sync(void) {
    T_BEGIN("share.out_of_sync");
    t_wipe_all();
    t_dir("/ext/docs");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    CHECK(fmp_share_link_start(app));
    static const uint8_t body[] = "abcdefghij";

    /* 1. DATA at the wrong offset. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    Tx r = offer(app, &seq, 0, 1, 10, "sync.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 1, body, 3);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_CANCEL && r.plen == 0);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "Transfer out of sync");
    CHECK(s->file == NULL);
    CHECK(!fmp_share_active(app));
    CHECK(!t_exists("/ext/docs/sync.bin"));
    CHECK_INT(s->saved_count, 0);

    /* 2. DATA that carries no bytes at all. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    r = offer(app, &seq, 0, 1, 10, "sync.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, body, 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_CANCEL && r.plen == 0);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "Transfer out of sync");
    CHECK(!t_exists("/ext/docs/sync.bin"));

    /* 3. DATA that runs past the size announced in INFO. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    r = offer(app, &seq, 0, 1, 4, "small.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, body, 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_CANCEL && r.plen == 0);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "Transfer out of sync");
    CHECK(!t_exists("/ext/docs/small.bin"));

    /* 4. DATA after END arrived (the phone keeps sending). */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    r = offer(app, &seq, 0, 1, 4, "late.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, body, 4);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 4);
    phone_end(app, 4, hash_of(body, 4), 0);
    phone_data(app, 4, body + 4, 1); /* both arrive in the same tick */
    r = expect_tx(app, &seq, 20);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_CANCEL && r.plen == 0);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "Transfer out of sync");
    CHECK(!t_exists("/ext/docs/late.bin"));
    CHECK_INT(t_count_entries("/ext/docs"), 0);

    /* 5. Two frames in a row, each acknowledged, still verify correctly. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    r = offer(app, &seq, 0, 2, 10, "fine.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, body, 4);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 4);
    r = send_chunk(app, &seq, 4, body + 4, 6);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 10);
    r = finish_file(app, &seq, 10, hash_of(body, 10), 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[0] == 0 && r.p[1] == FMP_SHARE_DONE_OK);
    CHECK_INT(s->phase, FmpShareWaitInfo);
    CHECK(file_equals("/ext/docs/fine.bin", body, 10));
    /* A stray DATA while waiting for the next INFO does not touch the saved file. */
    phone_data(app, 0, body, 3);
    for(int i = 0; i < 3; i++)
        fmp_share_tick(app);
    CHECK_INT(s->phase, FmpShareWaitInfo);
    CHECK_INT(s->rx->path[0], 0);
    CHECK(file_equals("/ext/docs/fine.bin", body, 10));
    t_app_free(app);
}

static void test_write_errors(void) {
    T_BEGIN("share.write_error");
    t_wipe_all();
    t_dir("/ext/docs");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    CHECK(fmp_share_link_start(app));
    uint8_t data[200];
    fill_pattern(data, sizeof(data), 3);

    /* The very first chunk cannot be written at all. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    Tx r = offer(app, &seq, 0, 1, 200, "write.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    CHECK(t_exists("/ext/docs/write.bin"));
    fake_storage_limit_writes(0);
    r = send_chunk(app, &seq, 0, data, 128);
    fake_storage_reset_write_limit();
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_CANCEL && r.plen == 0);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "Cannot write file");
    CHECK(s->file == NULL);
    CHECK(!fmp_share_active(app));
    CHECK_INT(s->received, 0);
    CHECK_INT(s->hash, FMP_SHARE_HASH_BASIS);
    CHECK(!t_exists("/ext/docs/write.bin")); /* the empty partial file is removed */
    CHECK_INT(t_count_entries("/ext/docs"), 0);
    CHECK_INT(s->saved_count, 0);

    /* The card fills up after the first chunk: the first ACK is sent, the
     * second chunk fails and the 128 bytes already on disk are removed. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    r = offer(app, &seq, 0, 1, 200, "write.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    fake_storage_limit_writes(128);
    r = send_chunk(app, &seq, 0, data, 128);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 128);
    CHECK_INT(s->received, 128);
    CHECK_INT(s->hash, hash_of(data, 128));
    r = send_chunk(app, &seq, 128, data + 128, 72);
    fake_storage_reset_write_limit();
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_CANCEL && r.plen == 0);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "Cannot write file");
    CHECK(s->file == NULL);
    CHECK(!t_exists("/ext/docs/write.bin"));
    CHECK_INT(t_count_entries("/ext/docs"), 0);
    CHECK_INT(s->saved_count, 0);

    /* Once space is back, the same name arrives normally. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    CHECK_INT(phone_send(app, &seq, 0, 1, "write.bin", data, sizeof(data)), 0);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK(file_equals("/ext/docs/write.bin", data, sizeof(data)));
    t_app_free(app);
}

static void test_phone_cancel(void) {
    T_BEGIN("share.phone_cancel");
    t_wipe_all();
    t_dir("/ext/docs");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    CHECK(fmp_share_link_start(app));
    uint8_t data[300];
    fill_pattern(data, sizeof(data), 9);

    /* Cancel in the middle of a file: the partial file is removed, nothing is
     * sent back (the phone asked for this) and the screen says who cancelled. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    Tx r = offer(app, &seq, 0, 1, 300, "half.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, data, 128);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 128);
    CHECK(t_exists("/ext/docs/half.bin"));
    int before = fake_share_link_tx_seq();
    phone_cancel(app);
    fmp_share_tick(app);
    CHECK_INT(s->phase, FmpShareCancelled);
    CHECK_STR(s->error, "Cancelled from phone");
    CHECK(!fmp_share_active(app));
    CHECK(s->file == NULL);
    CHECK_INT(s->tx_busy, 0);
    CHECK(!t_exists("/ext/docs/half.bin"));
    CHECK_INT(t_count_entries("/ext/docs"), 0);
    for(int i = 0; i < 5; i++)
        fmp_share_tick(app);
    CHECK_INT(fake_share_link_tx_seq(), before); /* no CANCEL reply */
    CHECK_INT(s->phase, FmpShareCancelled);

    /* Cancel while still waiting for INFO. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    phone_cancel(app);
    fmp_share_tick(app);
    CHECK_INT(s->phase, FmpShareCancelled);
    CHECK_STR(s->error, "Cancelled from phone");
    CHECK_INT(fake_share_link_tx_seq(), before);

    /* Cancel while an ACCEPT is on its way out: the reply is dropped. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    phone_info(app, 0, 1, 300, "dropped.bin");
    fmp_share_tick(app); /* offer -> Reply (frame queued, not yet sent) */
    CHECK_INT(s->phase, FmpShareReply);
    phone_cancel(app);
    fmp_share_tick(app);
    CHECK_INT(s->phase, FmpShareCancelled);
    CHECK(!t_exists("/ext/docs/dropped.bin"));
    CHECK_INT(fake_share_link_tx_seq(), before);

    /* A late CANCEL after the file was saved changes nothing. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    CHECK_INT(phone_send(app, &seq, 0, 1, "kept.bin", data, 100), 0);
    CHECK_INT(s->phase, FmpShareDone);
    for(int i = 0; i < 5; i++)
        fmp_share_tick(app);
    phone_cancel(app);
    for(int i = 0; i < 3; i++)
        fmp_share_tick(app);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK(file_equals("/ext/docs/kept.bin", data, 100));
    CHECK_INT(s->saved_count, 1);

    /* The next session starts clean (no leftover CANCEL mailbox). */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    CHECK_INT(s->cancel_rx, 0);
    r = offer(app, &seq, 0, 1, 100, "kept.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    CHECK_STR(fmp_share_current_name(app), "kept (1).bin");
    t_app_free(app);
}

static void test_flipper_cancel_and_free(void) {
    T_BEGIN("share.flipper_cancel");
    t_wipe_all();
    t_dir("/ext/docs");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    CHECK(fmp_share_link_start(app));
    uint8_t data[300];
    fill_pattern(data, sizeof(data), 13);

    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    Tx r = offer(app, &seq, 0, 1, 300, "f.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, data, 128);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 128);

    /* Back on the Flipper: the CANCEL frame is sent first, then the state
     * becomes Cancelled and the half-written file is gone. */
    fmp_share_cancel(app);
    CHECK_INT(s->phase, FmpShareReply);
    CHECK_INT(s->reply_next, FmpShareCancelled);
    CHECK_INT(s->frame_ready, 1);
    CHECK(fmp_share_active(app));
    CHECK(!t_exists("/ext/docs/f.bin")); /* removed as soon as it is cancelled */
    r = expect_tx(app, &seq, 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_CANCEL && r.plen == 0);
    CHECK_INT(s->phase, FmpShareCancelled);
    CHECK_STR(s->error, "Cancelled");
    CHECK(!fmp_share_active(app));
    CHECK(s->file == NULL);
    CHECK_INT(s->saved_count, 0);

    /* Cancel is idempotent and never resurrects a finished transfer. */
    fmp_share_cancel(app);
    CHECK_INT(s->phase, FmpShareCancelled);
    int sent = fake_share_link_tx_seq();
    for(int i = 0; i < 5; i++)
        fmp_share_tick(app);
    CHECK_INT(fake_share_link_tx_seq(), sent);

    /* Starting again after a cancel resets everything. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    CHECK_INT(s->phase, FmpShareWaitInfo);
    CHECK_INT(s->error[0], 0);
    CHECK_INT(s->saved_count, 0);
    r = offer(app, &seq, 0, 1, 300, "f.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, data, 128);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 128);
    CHECK_INT(s->phase, FmpShareData);

    /* Freeing (app exit) with an open file must not leak or crash; the next
     * session allocates its buffers again and a full file arrives. */
    fmp_share_link_stop(app);
    fmp_share_free(app);
    CHECK_INT(s->phase, FmpShareIdle);
    CHECK(s->file == NULL);
    CHECK(s->tx_frame == NULL);
    CHECK(s->ring == NULL);
    CHECK(s->rx_buf == NULL);
    CHECK(s->rx == NULL);
    CHECK(s->tx == NULL);
    CHECK(!fmp_share_active(app));
    fmp_share_free(app); /* double free is harmless */
    /* The abandoned partial file is still on the card until the next session
     * reuses the name; a unique suffix protects it. */
    CHECK(fmp_share_link_start(app));
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    CHECK(s->rx != NULL);
    CHECK_INT(phone_send(app, &seq, 0, 1, "f.bin", data, 60), 0);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK(file_equals("/ext/docs/f (1).bin", data, 60));
    CHECK_INT(s->saved_count, 1);

    /* A session that is cancelled by itself is not active and cannot be cancelled twice. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    phone_cancel(app);
    fmp_share_tick(app);
    CHECK_INT(s->phase, FmpShareCancelled);
    fmp_share_cancel(app);
    CHECK_INT(s->phase, FmpShareCancelled);
    t_app_free(app);
}

static void test_link_lost(void) {
    T_BEGIN("share.link_lost");
    t_wipe_all();
    t_dir("/ext/docs");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    CHECK(fmp_share_link_start(app));
    uint8_t data[300];
    fill_pattern(data, sizeof(data), 17);
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    Tx r = offer(app, &seq, 0, 1, 300, "l.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, data, 128);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 128);

    /* The BLE reset arrives while an ACK is in flight. */
    s->tx_busy = 1;
    s->link_lost = 1;
    int sent = fake_share_link_tx_seq();
    fmp_share_tick(app);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "Bluetooth link lost");
    CHECK_INT(s->tx_busy, 0);
    CHECK(s->file == NULL);
    CHECK(!fmp_share_active(app));
    CHECK(!t_exists("/ext/docs/l.bin"));
    CHECK_INT(t_count_entries("/ext/docs"), 0);
    CHECK_INT(fake_share_link_tx_seq(), sent); /* nothing more can be sent */
    for(int i = 0; i < 5; i++)
        fmp_share_tick(app);
    CHECK_INT(s->phase, FmpShareError);

    /* Lost while waiting for INFO: same outcome, no partial file involved. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    s->link_lost = 1;
    fmp_share_tick(app);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "Bluetooth link lost");
    CHECK_INT(s->saved_count, 0);
    t_app_free(app);
}

static void test_tx_hold_and_retry(void) {
    T_BEGIN("share.tx_flow_control");
    t_wipe_all();
    t_dir("/ext/docs");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    CHECK(fmp_share_link_start(app));
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));

    /* Hold mode: the transport keeps the ACCEPT "in flight" (tx_busy) for a
     * while. The state machine waits and does not send anything else. */
    fake_share_link_set_hold(true);
    Tx r = offer(app, &seq, 0, 1, 5, "hold.txt");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    CHECK_INT(s->tx_busy, 1);
    CHECK_INT(s->phase, FmpShareData);
    r = send_chunk(app, &seq, 0, "hello", 5);
    CHECK(!r.valid); /* ACK cannot go out while the ACCEPT is still pending */
    CHECK_INT(s->phase, FmpShareData); /* the DATA itself was already written */
    CHECK_INT(s->received, 5);
    CHECK_INT(s->ack_rx, 1);
    CHECK_INT(s->frame_ready, 0);
    int sent = fake_share_link_tx_seq();
    for(int i = 0; i < 5; i++) {
        fmp_share_tick(app);
        CHECK_INT(fake_share_link_tx_seq(), sent);
    }
    CHECK_INT(s->phase, FmpShareData);
    CHECK_INT(s->ack_rx, 1);
    CHECK(s->rx->path[0] != 0); /* still on disk, not lost */
    fake_share_link_ack(app); /* phone confirms the ACCEPT */
    r = expect_tx(app, &seq, 10);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 5);
    CHECK_INT(s->tx_busy, 1);
    CHECK_INT(s->phase, FmpShareData);
    CHECK_INT(s->ack_rx, 0);
    fake_share_link_ack(app); /* phone confirms the ACK */
    r = finish_file(app, &seq, 5, hash_of((const uint8_t*)"hello", 5), 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[0] == 0 && r.p[1] == FMP_SHARE_DONE_OK);
    CHECK_INT(s->tx_busy, 1);
    fake_share_link_ack(app); /* phone confirms the DONE */
    fake_share_link_set_hold(false);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK(file_equals("/ext/docs/hold.txt", (const uint8_t*)"hello", 5));

    /* Reject mode: the first two transmit attempts are refused; the same
     * frame is offered again on the following ticks and is never lost. */
    fake_share_link_reject_next(2);
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    phone_info(app, 0, 1, 3, "retry.txt");
    fmp_share_tick(app); /* INFO -> offer -> Reply, nothing accepted yet */
    CHECK_INT(s->phase, FmpShareReply);
    CHECK_INT(s->frame_ready, 1);
    fmp_share_tick(app); /* refused (1) */
    CHECK_INT(s->phase, FmpShareReply);
    CHECK_INT(s->frame_ready, 1);
    fmp_share_tick(app); /* refused (2) */
    CHECK_INT(s->phase, FmpShareReply);
    CHECK_INT(s->frame_ready, 1);
    r = expect_tx(app, &seq, 5); /* third attempt is accepted */
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    CHECK_INT(s->phase, FmpShareData);
    CHECK_INT(s->frame_ready, 0);
    r = send_chunk(app, &seq, 0, "abc", 3);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 3);
    r = finish_file(app, &seq, 3, hash_of((const uint8_t*)"abc", 3), 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[0] == 0 && r.p[1] == FMP_SHARE_DONE_OK);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK(file_equals("/ext/docs/retry.txt", (const uint8_t*)"abc", 3));
    t_app_free(app);
}

static void test_parser_resync(void) {
    T_BEGIN("share.parser_resync");
    t_wipe_all();
    t_dir("/ext/docs");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;

    /* Nothing reaches the parser before the buffers exist. */
    fmp_share_rx(app, (const uint8_t*)"FM", 2); /* rx_buf is NULL: ignored */
    CHECK_INT(s->rx_len, 0);
    fmp_share_rx_drain(app); /* ring is NULL: ignored */
    fmp_share_rx_enqueue(app, (const uint8_t*)"FM", 2); /* ring is NULL: ignored */
    fmp_share_rx(app, NULL, 0); /* empty writes are harmless */
    CHECK(fmp_share_link_start(app));
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));

    /* Garbage in front of a real INFO frame is skipped. */
    uint8_t frame[64];
    uint8_t p[10 + 16];
    memset(p, 0, sizeof(p));
    p[0] = 0;
    p[1] = 1;
    wr64(p + 2, 5);
    memcpy(p + 10, "a.txt", 5);
    uint16_t n = fake_share_build_phone_frame(FMP_SHARE_TYPE_INFO, p, 15, frame, sizeof(frame));
    CHECK(n == 22);
    fmp_share_rx_enqueue(app, (const uint8_t*)"noise FM more noise", 19);
    fmp_share_rx_enqueue(app, frame, n);
    Tx r = expect_tx(app, &seq, 20);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    CHECK_INT(s->phase, FmpShareData);
    CHECK_STR(fmp_share_current_name(app), "a.txt");

    /* A DATA frame with a broken CRC is dropped; the retransmission works. */
    uint8_t d[8 + 5];
    wr64(d, 0);
    memcpy(d + 8, "hello", 5);
    uint16_t dn = fake_share_build_phone_frame(FMP_SHARE_TYPE_DATA, d, 13, frame, sizeof(frame));
    frame[dn - 1] ^= 0xFF; /* corrupt the CRC high byte */
    fmp_share_rx_enqueue(app, frame, dn);
    fmp_share_tick(app);
    fmp_share_tick(app);
    CHECK_INT(s->received, 0);
    CHECK_INT(fake_share_link_tx_seq(), 1); /* still only the ACCEPT */
    r = send_chunk(app, &seq, 0, "hello", 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 5);

    /* Byte-at-a-time delivery through fmp_share_rx() (no ring involved). */
    uint8_t end[17];
    wr64(end, 5);
    wr64(end + 8, hash_of((const uint8_t*)"hello", 5));
    end[16] = 0;
    uint16_t en = fake_share_build_phone_frame(FMP_SHARE_TYPE_END, end, 17, frame, sizeof(frame));
    for(uint16_t i = 0; i < en; i++)
        fmp_share_rx(app, &frame[i], 1);
    r = expect_tx(app, &seq, 10);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[0] == 0 && r.p[1] == FMP_SHARE_DONE_OK);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK(file_equals("/ext/docs/a.txt", (const uint8_t*)"hello", 5));

    /* An INFO whose length field is larger than any phone frame (0xFFFF) must
     * not stall the parser: the bytes slide by until the next good frame. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    int seq_before = fake_share_link_tx_seq(); /* ACCEPT + ACK + DONE so far */
    uint8_t bogus[5] = {'F', 'M', FMP_SHARE_TYPE_INFO, 0xFF, 0xFF};
    fmp_share_rx_enqueue(app, bogus, sizeof(bogus));
    for(int i = 0; i < 6; i++)
        fmp_share_tick(app);
    CHECK_INT(s->phase, FmpShareWaitInfo);
    CHECK_INT(fake_share_link_tx_seq(), seq_before); /* nothing sent */
    p[0] = 0;
    p[1] = 1;
    wr64(p + 2, 2);
    memcpy(p + 10, "b.txt", 5);
    n = fake_share_build_phone_frame(FMP_SHARE_TYPE_INFO, p, 15, frame, sizeof(frame));
    fmp_share_rx_enqueue(app, frame, n);
    r = expect_tx(app, &seq, 20);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    CHECK_STR(fmp_share_current_name(app), "b.txt");
    r = send_chunk(app, &seq, 0, "ok", 2);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 2);
    r = finish_file(app, &seq, 2, hash_of((const uint8_t*)"ok", 2), 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[1] == FMP_SHARE_DONE_OK);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK(file_equals("/ext/docs/b.txt", (const uint8_t*)"ok", 2));

    /* A second INFO while a file is being received is ignored. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    r = offer(app, &seq, 0, 2, 4, "first.txt");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    phone_info(app, 1, 2, 4, "second.txt");
    for(int i = 0; i < 3; i++)
        fmp_share_tick(app);
    CHECK_INT(s->phase, FmpShareData);
    CHECK_STR(fmp_share_current_name(app), "first.txt");
    CHECK(!t_exists("/ext/docs/second.txt"));
    r = send_chunk(app, &seq, 0, "abcd", 4);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 4);
    r = finish_file(app, &seq, 4, hash_of((const uint8_t*)"abcd", 4), 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[0] == 0 && r.p[1] == FMP_SHARE_DONE_OK);
    CHECK_INT(s->phase, FmpShareWaitInfo);
    CHECK(file_equals("/ext/docs/first.txt", (const uint8_t*)"abcd", 4));

    /* An INFO with fewer than 10 payload bytes is ignored (stays waiting). */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    uint8_t tiny[9] = {0};
    n = fake_share_build_phone_frame(FMP_SHARE_TYPE_INFO, tiny, 9, frame, sizeof(frame));
    uint8_t combined[80];
    memcpy(combined, frame, n);
    p[0] = 0;
    p[1] = 1;
    wr64(p + 2, 1);
    memcpy(p + 10, "c", 1);
    uint16_t n2 = fake_share_build_phone_frame(
        FMP_SHARE_TYPE_INFO, p, 11, combined + n, sizeof(combined) - n);
    fmp_share_rx_enqueue(app, combined, (size_t)n + n2);
    r = expect_tx(app, &seq, 20);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    CHECK_STR(fmp_share_current_name(app), "c");
    r = send_chunk(app, &seq, 0, "z", 1);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 1);
    r = finish_file(app, &seq, 1, hash_of((const uint8_t*)"z", 1), 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[1] == FMP_SHARE_DONE_OK);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK(file_equals("/ext/docs/c", (const uint8_t*)"z", 1));
    t_app_free(app);
}

static void test_begin_edges(void) {
    T_BEGIN("share.begin_edges");
    t_wipe_all();
    t_dir("/ext/docs");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;

    /* Bad arguments are refused and leave the share state idle. */
    CHECK(!fmp_share_begin_receive(app, NULL, FmpScreenBrowse));
    CHECK(!fmp_share_begin_receive(app, "", FmpScreenBrowse));
    char toolong[FMP_PATH_MAX + 8];
    memset(toolong, 'x', sizeof(toolong));
    toolong[0] = '/';
    toolong[sizeof(toolong) - 1] = 0;
    CHECK(!fmp_share_begin_receive(app, toolong, FmpScreenBrowse));
    CHECK_INT(s->phase, FmpShareIdle);
    CHECK(!fmp_share_active(app));
    CHECK(s->tx_frame == NULL); /* nothing allocated for a refused start */
    fmp_share_tick(app); /* idle tick is a no-op */
    CHECK_INT(s->phase, FmpShareIdle);
    fmp_share_cancel(app); /* cancelling an idle share is a no-op */
    CHECK_INT(s->phase, FmpShareIdle);

    /* Without a transport the ACCEPT is retried, not dropped. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    fake_share_link_set_fail_start(true);
    CHECK(!fmp_share_link_start(app)); /* no transport installed: tx is NULL */
    fake_share_link_set_fail_start(false);
    phone_info(app, 0, 1, 5, "x.txt");
    for(int i = 0; i < 5; i++)
        fmp_share_tick(app);
    CHECK_INT(s->phase, FmpShareReply);
    CHECK_INT(s->frame_ready, 1);
    CHECK_INT(s->tx_busy, 0);
    CHECK_INT(fake_share_link_tx_seq(), 0);
    CHECK(t_exists("/ext/docs/x.txt"));
    /* Installing a transport resumes exactly where it stopped. */
    CHECK(fmp_share_link_start(app));
    CHECK(fake_share_link_started());
    Tx r = expect_tx(app, &seq, 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    CHECK_INT(s->phase, FmpShareData);
    r = send_chunk(app, &seq, 0, "hello", 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 5);
    r = finish_file(app, &seq, 5, hash_of((const uint8_t*)"hello", 5), 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[1] == FMP_SHARE_DONE_OK);
    CHECK_INT(s->phase, FmpShareDone);

    /* Restart right after Done: saved_count and error are cleared, buffers kept. */
    uint8_t* tx_before = s->tx_frame;
    FmpShareRx* rx_before = s->rx;
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    CHECK_INT(s->phase, FmpShareWaitInfo);
    CHECK_INT(s->saved_count, 0);
    CHECK_INT(s->error[0], 0);
    CHECK(s->tx_frame == tx_before);
    CHECK(s->rx == rx_before);
    CHECK_STR(s->rx->name, "");
    CHECK_INT(s->rx->path[0], 0);
    CHECK_STR(s->rx->dir, "/ext/docs");
    r = offer(app, &seq, 0, 1, 4, "x.txt");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    CHECK_STR(fmp_share_current_name(app), "x (1).txt");
    r = send_chunk(app, &seq, 0, "abcd", 4);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 4);
    r = finish_file(app, &seq, 4, hash_of((const uint8_t*)"abcd", 4), 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[1] == FMP_SHARE_DONE_OK);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK_INT(s->saved_count, 1);
    CHECK(file_equals("/ext/docs/x.txt", (const uint8_t*)"hello", 5));
    CHECK(file_equals("/ext/docs/x (1).txt", (const uint8_t*)"abcd", 4));
    t_app_free(app);
}

/* ---- UI flow ------------------------------------------------------------ */

static void receive_fixture(void) {
    t_wipe_all();
    t_dir("/ext/docs/sub");
    t_dir("/ext/.file_manager_pro");
    t_put("/ext/docs/notes.txt", "notes for the flipper");
    t_putn("/ext/docs/photo.bmp", 1500, 21);
    t_put("/ext/docs/sub/inner.txt", "inner");
}

/* From the browser: Hold OK -> More... -> Receive from Phone. */
static bool ui_open_receive(FmpApp* app) {
    if(app->screen != FmpScreenBrowse) return false;
    fake_long_ok(app);
    if(app->screen != FmpScreenActionMenu) return false;
    /* Hold OK on an item opens the item menu (More... leads on); in an empty
     * folder it opens the page menu directly. */
    if(app->action_kind != FmpMenuBrowsePage && !t_pick(app, FmpActPageMenu)) return false;
    if(app->screen != FmpScreenActionMenu || app->action_kind != FmpMenuBrowsePage) return false;
    if(!t_pick(app, FmpActReceivePhone)) return false;
    return app->screen == FmpScreenSend;
}

static void test_ui_menu_entries(void) {
    T_BEGIN("share.ui_menu");
    receive_fixture();
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    t_open_dir(app, "/ext/docs");

    /* Send to Phone is gone: the file item menu has 9 entries and never
     * offers the phone screen. */
    CHECK(t_select_name(app, "notes.txt"));
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBrowseItem);
    CHECK_INT(t_action_count(app), 9);
    CHECK_INT(t_action_at(app, 0), FmpActOpen);
    CHECK_INT(t_action_at(app, 1), FmpActCopy);
    CHECK_INT(t_action_at(app, 2), FmpActCut);
    CHECK_INT(t_action_at(app, 3), FmpActRename);
    CHECK_INT(t_action_at(app, 4), FmpActDelete);
    CHECK_INT(t_action_at(app, 5), FmpActAddFav);
    CHECK_INT(t_action_at(app, 6), FmpActSelectMode);
    CHECK_INT(t_action_at(app, 7), FmpActInfo);
    CHECK_INT(t_action_at(app, 8), FmpActPageMenu);
    for(int i = 0; i < t_action_count(app); i++) {
        CHECK(t_action_at(app, i) != FmpActReceivePhone);
    }

    /* "More..." switches to the page menu, where Receive from Phone sits
     * right after New File (and after Paste when the clipboard has content). */
    CHECK(t_pick(app, FmpActPageMenu));
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBrowsePage);
    CHECK_STR(app->action_title, "docs"); /* "/ext" itself shows "SD Card" */
    CHECK_INT(t_action_count(app), 11);
    CHECK_INT(t_action_at(app, 0), FmpActNewFolder);
    CHECK_INT(t_action_at(app, 1), FmpActNewFile);
    CHECK_INT(t_action_at(app, 2), FmpActReceivePhone);
    CHECK_INT(t_action_at(app, 3), FmpActSelectMode);
    CHECK_INT(t_action_at(app, 4), FmpActSortByName);
    CHECK_INT(t_action_at(app, 5), FmpActSortBySize);
    CHECK_INT(t_action_at(app, 6), FmpActSortByType);
    CHECK_INT(t_action_at(app, 7), FmpActSortByModified);
    CHECK_INT(t_action_at(app, 8), FmpActSortToggleOrder);
    CHECK_INT(t_action_at(app, 9), FmpActFilterMenu);
    CHECK_INT(t_action_at(app, 10), FmpActRefresh);
    RENDER_OK(app);
    fake_back(app); /* Back from the page menu returns to the browser */
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_STR(app->browse.path, "/ext/docs");

    /* Folders get the 10-entry item menu (Add shortcut added) without it. */
    CHECK(t_select_name(app, "sub"));
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(t_action_count(app), 10);
    for(int i = 0; i < t_action_count(app); i++)
        CHECK(t_action_at(app, i) != FmpActReceivePhone);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Batch menu has no phone entry either. */
    CHECK(t_item_action(app, FmpActSelectMode));
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_INT(app->select_active, 1);
    CHECK(t_select_name(app, "notes.txt"));
    fake_ok(app);
    CHECK_INT(app->selected.count, 1);
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBatch);
    for(int i = 0; i < t_action_count(app); i++) {
        CHECK(t_action_at(app, i) != FmpActReceivePhone);
    }
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    fake_back(app); /* leaves select mode */
    CHECK_INT(app->select_active, 0);

    /* With a clipboard entry, Paste comes before Receive from Phone and Clear
     * is appended last: 13 entries, Receive at index 3. */
    t_dir("/ext/empty");
    FmpPathList l;
    fmp_list_init(&l, 2);
    fmp_list_push(&l, "/ext/docs/notes.txt");
    CHECK(fmp_clip_set(app, &l, FmpClipCopy));
    fmp_list_free(&l);
    t_open_dir(app, "/ext/empty");
    fake_ok(app); /* OK in an empty folder opens the page menu */
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBrowsePage);
    CHECK_INT(t_action_count(app), 13);
    CHECK_INT(t_action_at(app, 0), FmpActNewFolder);
    CHECK_INT(t_action_at(app, 1), FmpActNewFile);
    CHECK_INT(t_action_at(app, 2), FmpActPaste);
    CHECK_INT(t_action_at(app, 3), FmpActReceivePhone);
    CHECK_INT(t_action_at(app, 4), FmpActSelectMode);
    CHECK_INT(t_action_at(app, 12), FmpActClipClear);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    fmp_clip_clear(app);
    t_app_free(app);
}

static void test_ui_flow_single(void) {
    T_BEGIN("share.ui_single");
    receive_fixture();
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    t_open_dir(app, "/ext/docs");
    CHECK(ui_open_receive(app));
    EXPECT_SCREEN(app, FmpScreenSend);
    CHECK_INT(app->share.phase, FmpShareWaitInfo);
    CHECK_INT(app->share.saved_count, 0);
    CHECK_INT(app->share_return, FmpScreenBrowse);
    CHECK(fake_share_link_started());
    CHECK_INT(fake_share_link_starts(), 1);
    CHECK(fmp_ui_needs_tick(app));
    RENDER_OK(app);
    fmp_test_shot(app, "60_receive_waiting");

    /* Still waiting: ticks change nothing until the phone offers a file. */
    for(int i = 0; i < 20; i++)
        fmp_share_tick(app);
    CHECK_INT(app->share.phase, FmpShareWaitInfo);
    CHECK_INT(fake_share_link_tx_seq(), 0);

    /* A 300-byte file sent from the phone lands in the folder being browsed. */
    uint8_t data[300];
    fill_pattern(data, sizeof(data), 7);
    CHECK_INT(phone_send(app, &seq, 0, 1, "from_phone.txt", data, sizeof(data)), 0);
    CHECK_INT(app->share.phase, FmpShareDone);
    CHECK_INT(app->share.saved_count, 1);
    CHECK_STR(app->share.error, "");
    CHECK(file_equals("/ext/docs/from_phone.txt", data, sizeof(data)));
    EXPECT_SCREEN(app, FmpScreenSend);
    RENDER_OK(app);
    fmp_test_shot(app, "62_receive_done");

    /* OK leaves the screen, stops the link and refreshes the browser. */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK(!fake_share_link_started());
    CHECK_INT(fake_share_link_stops(), 1);
    CHECK(fmp_ui_needs_tick(app) == false);
    RENDER_OK(app);
    CHECK(t_exists("/ext/docs/from_phone.txt"));
    CHECK(t_exists("/ext/docs/notes.txt"));
    t_app_free(app);
}

static void test_ui_flow_multi(void) {
    T_BEGIN("share.ui_multi");
    receive_fixture();
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    t_open_dir(app, "/ext/docs");
    CHECK(ui_open_receive(app));
    EXPECT_SCREEN(app, FmpScreenSend);

    uint8_t first[5];
    uint8_t second[200];
    fill_pattern(first, sizeof(first), 1);
    fill_pattern(second, sizeof(second), 2);

    /* Phone offers two files: the screen stays on "Receiving..." between the
     * two and only shows "Saved!" after the last DONE. */
    CHECK_INT(phone_send(app, &seq, 0, 2, "first.txt", first, sizeof(first)), 0);
    CHECK_INT(app->share.phase, FmpShareWaitInfo);
    CHECK(fmp_share_active(app));
    CHECK_INT(app->share.saved_count, 1);
    CHECK(file_equals("/ext/docs/first.txt", first, sizeof(first)));
    EXPECT_SCREEN(app, FmpScreenSend);
    RENDER_OK(app);

    CHECK_INT(phone_send(app, &seq, 1, 2, "second.txt", second, sizeof(second)), 0);
    CHECK_INT(app->share.phase, FmpShareDone);
    CHECK(!fmp_share_active(app));
    CHECK_INT(app->share.saved_count, 2);
    CHECK(file_equals("/ext/docs/first.txt", first, sizeof(first)));
    CHECK(file_equals("/ext/docs/second.txt", second, sizeof(second)));
    EXPECT_SCREEN(app, FmpScreenSend);
    RENDER_OK(app);

    /* Back on a finished transfer leaves immediately. */
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK(!fake_share_link_started());
    CHECK_INT(fake_share_link_stops(), 1);
    CHECK_INT(fake_share_link_starts(), 1);
    t_app_free(app);
}

static void test_ui_back_cancels(void) {
    T_BEGIN("share.ui_back");
    receive_fixture();
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    t_open_dir(app, "/ext/docs");

    /* First Back while waiting cancels (and tells the phone), but stays on
     * screen to show the result. */
    CHECK(ui_open_receive(app));
    EXPECT_SCREEN(app, FmpScreenSend);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenSend);
    CHECK_INT(app->share.phase, FmpShareReply);
    CHECK_INT(app->share.reply_next, FmpShareCancelled);
    CHECK(fmp_share_active(app));
    Tx r = expect_tx(app, &seq, 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_CANCEL && r.plen == 0);
    CHECK_INT(app->share.phase, FmpShareCancelled);
    CHECK_STR(app->share.error, "Cancelled");
    CHECK(fake_share_link_started());
    RENDER_OK(app);
    /* Ticks after cancel do not send anything. */
    for(int i = 0; i < 10; i++)
        fmp_share_tick(app);
    CHECK_INT(fake_share_link_tx_seq(), 1);

    /* Second Back leaves and stops the link. */
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK(!fake_share_link_started());
    CHECK_INT(fake_share_link_stops(), 1);
    CHECK(RENDER_OK(app));
    CHECK_INT(t_count_entries("/ext/docs"), 3); /* notes.txt, photo.bmp, sub */

    /* Cancelling mid-transfer: the partial copy is removed, the existing file
     * with the same name is untouched, OK leaves once no longer active. */
    CHECK(ui_open_receive(app));
    EXPECT_SCREEN(app, FmpScreenSend);
    r = offer(app, &seq, 0, 1, 1500, "photo.bmp");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    CHECK_STR(fmp_share_current_name(app), "photo (1).bmp");
    uint8_t chunk[128];
    fill_pattern(chunk, sizeof(chunk), 4);
    r = send_chunk(app, &seq, 0, chunk, sizeof(chunk));
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 128);
    CHECK(t_exists("/ext/docs/photo (1).bmp"));
    fake_back(app);
    r = expect_tx(app, &seq, 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_CANCEL && r.plen == 0);
    CHECK_INT(app->share.phase, FmpShareCancelled);
    CHECK(!t_exists("/ext/docs/photo (1).bmp"));
    CHECK_INT(t_size("/ext/docs/photo.bmp"), 1500);
    CHECK_INT(t_count_entries("/ext/docs"), 3);
    RENDER_OK(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK(!fake_share_link_started());
    CHECK_INT(fake_share_link_stops(), 2);
    t_app_free(app);
}

static void test_ui_error_and_link_failure(void) {
    T_BEGIN("share.ui_failures");
    receive_fixture();
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    t_open_dir(app, "/ext/docs");

    /* Bluetooth unavailable: message, nothing started. */
    fake_share_link_set_fail_start(true);
    CHECK(!ui_open_receive(app));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Receive from Phone");
    CHECK_STR(app->message.lines[0], "Bluetooth not ready.");
    CHECK_STR(app->message.lines[1], "Nothing was saved.");
    CHECK_INT(fake_share_link_starts(), 1);
    CHECK(!fake_share_link_started());
    CHECK_INT(app->share.phase, FmpShareIdle);
    RENDER_OK(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_INT(app->share.phase, FmpShareIdle);
    CHECK(!fake_share_link_started());
    fake_share_link_set_fail_start(false);

    /* A file that fails verification: DONE [0, 1] goes out, the copy is
     * deleted and the screen offers "OK:Back" with "Nothing was saved.". */
    CHECK(ui_open_receive(app));
    EXPECT_SCREEN(app, FmpScreenSend);
    static const uint8_t body[] = "hello";
    Tx r = offer(app, &seq, 0, 1, 5, "broken.txt");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, body, 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 5);
    r = finish_file(app, &seq, 5, hash_of(body, 5) ^ 1, 0);
    CHECK(
        r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[0] == 0 &&
        r.p[1] == FMP_SHARE_DONE_VERIFY);
    CHECK_INT(app->share.phase, FmpShareError);
    CHECK_STR(app->share.error, "File did not verify");
    CHECK(!t_exists("/ext/docs/broken.txt"));
    EXPECT_SCREEN(app, FmpScreenSend);
    RENDER_OK(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK(!fake_share_link_started());
    CHECK_INT(fake_share_link_stops(), 1);
    CHECK_INT(t_count_entries("/ext/docs"), 3);

    /* Link lost while receiving: the partial file is deleted and the error
     * message is shown; Back returns to the browser. */
    CHECK(ui_open_receive(app));
    EXPECT_SCREEN(app, FmpScreenSend);
    r = offer(app, &seq, 0, 1, 1500, "lost.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    r = send_chunk(app, &seq, 0, body, 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 5);
    CHECK(t_exists("/ext/docs/lost.bin"));
    app->share.link_lost = 1;
    fmp_share_tick(app);
    CHECK_INT(app->share.phase, FmpShareError);
    CHECK_STR(app->share.error, "Bluetooth link lost");
    CHECK(!t_exists("/ext/docs/lost.bin"));
    EXPECT_SCREEN(app, FmpScreenSend);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK(!fake_share_link_started());
    CHECK_INT(fake_share_link_stops(), 2);
    CHECK(fmp_ui_needs_tick(app) == false);

    /* Read-only folder (the app's own private folder): refused before the
     * Bluetooth link is even started. */
    int starts_before = fake_share_link_starts();
    t_open_dir(app, FMP_BASE_DIR);
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBrowsePage);
    CHECK(t_pick(app, FmpActReceivePhone));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Receive from Phone");
    CHECK_STR(app->message.lines[0], "Cannot save here.");
    CHECK_STR(app->message.lines[1], "Open another folder.");
    CHECK_INT(fake_share_link_starts(), starts_before);
    CHECK_INT(app->share.phase, FmpShareError); /* refused start leaves the old state */
    RENDER_OK(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK(!fake_share_link_started());
    t_app_free(app);
}

/* Every line on the phone screen follows the app-wide inset: text starts at
 * x = 2, so 20 characters (x = 2..120) fit and columns 0, 1, 126 and 127 stay
 * blank below the title bar. The progress bar spans x = 2..123 (width 122),
 * also inside that inset. This screen draws no rows 54, 62 or 63 (like every
 * screen it has no footer bar). It has no highlight bars and no scrollbar, so
 * there is no exception to the edge rule here. */
static void send_edges(FmpApp* app, bool* right_clear, bool* bottom_clear) {
    fake_render(app);
    *right_clear = true;
    *bottom_clear = true;
    for(int y = 9; y < 64; y++)
        if(fake_pixel(0, y) || fake_pixel(1, y) || fake_pixel(126, y) || fake_pixel(127, y))
            *right_clear = false;
    for(int x = 0; x < 128; x++)
        if(fake_pixel(x, 54) || fake_pixel(x, 62) || fake_pixel(x, 63)) *bottom_clear = false;
}

static void test_text_lines_fit(void) {
    T_BEGIN("share.text_lines_fit");
    int n = 0;
    for(; n < 64 && fmp_send_text_lines[n]; n++) {
        const char* t = fmp_send_text_lines[n];
        CHECK(strlen(t) > 0);
        CHECK(strlen(t) <= 20); /* x = 2 .. 120, at least 2 blank columns left and 7 right */
        for(const char* q = t; *q; q++)
            CHECK((unsigned char)*q >= 32 && (unsigned char)*q < 127);
    }
    CHECK_INT(n, 9); /* waiting(5) + nearby + done(2) + error(1) */

    /* Every error string the state machine can show fits the same 20 columns. */
    static const char* const errors[] = {
        "Bad file name",
        "Cannot create file",
        "Not enough space",
        "Out of memory",
        "File did not verify",
        "Cannot write file",
        "Transfer out of sync",
        "Cancelled from phone",
        "Bluetooth link lost",
        "Cancelled",
    };
    for(size_t i = 0; i < sizeof(errors) / sizeof(errors[0]); i++) {
        CHECK(strlen(errors[i]) > 0 && strlen(errors[i]) <= 20);
    }

    t_wipe_all();
    t_dir("/ext/docs");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    CHECK(fmp_share_link_start(app));
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    app->screen = FmpScreenSend;
    bool right_clear = false, bottom_clear = false;

    /* Waiting for the phone: five hint lines (rows 10..53). */
    CHECK_INT(s->phase, FmpShareWaitInfo);
    for(int i = 0; i < 9; i++)
        CHECK(strlen(fmp_send_text_lines[i]) <= 20);
    send_edges(app, &right_clear, &bottom_clear);
    CHECK(right_clear);
    CHECK(bottom_clear);

    /* Receiving: long file name, progress bar, sizes and the hint line. */
    uint8_t chunk[128];
    fill_pattern(chunk, sizeof(chunk), 6);
    Tx r = offer(app, &seq, 0, 2, 3000, "a-very-long-file-name-for-the-screen.bin");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    CHECK(strlen(fmp_share_current_name(app)) > 20); /* must be fitted by the drawer */
    r = send_chunk(app, &seq, 0, chunk, sizeof(chunk));
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == 128);
    send_edges(app, &right_clear, &bottom_clear);
    CHECK(right_clear);
    CHECK(bottom_clear);
    /* Also with the "i/n" counter in the title bar and a 4-digit byte count. */
    s->file_count = 12;
    s->file_index = 10;
    s->received = 1299;
    send_edges(app, &right_clear, &bottom_clear);
    CHECK(right_clear);
    CHECK(bottom_clear);
    fmp_share_cancel(app);
    r = expect_tx(app, &seq, 5);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_CANCEL);
    CHECK_INT(s->phase, FmpShareCancelled);

    /* Cancelled: the reason, then blank rows below. */
    send_edges(app, &right_clear, &bottom_clear);
    CHECK(right_clear);
    CHECK(bottom_clear);

    /* Done: "Phone sent and / verified every file." + count. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    static const uint8_t one[] = "x";
    CHECK_INT(phone_send(app, &seq, 0, 1, "x.txt", one, 1), 0);
    CHECK_INT(s->phase, FmpShareDone);
    app->screen = FmpScreenSend;
    send_edges(app, &right_clear, &bottom_clear);
    CHECK(right_clear);
    CHECK(bottom_clear);
    s->saved_count = 255; /* longest count line: "255 file(s) saved." */
    send_edges(app, &right_clear, &bottom_clear);
    CHECK(right_clear);
    CHECK(bottom_clear);

    /* Error: the error text + "Nothing was saved." */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    app->screen = FmpScreenSend;
    CHECK_INT(phone_send_full(app, &seq, 0, 1, "y.txt", one, 1, 1, true, 0), 1);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "File did not verify");
    send_edges(app, &right_clear, &bottom_clear);
    CHECK(right_clear);
    CHECK(bottom_clear);
    t_app_free(app);
}

void run_tests_share(void) {
    test_crc16();
    test_receive_single();
    test_receive_multi_chunk_and_batch();
    test_receive_empty_file();
    test_unique_names();
    test_name_cleaning();
    test_accept_refusals();
    test_verify_failures();
    test_data_out_of_sync();
    test_write_errors();
    test_phone_cancel();
    test_flipper_cancel_and_free();
    test_link_lost();
    test_tx_hold_and_retry();
    test_parser_resync();
    test_begin_edges();
    test_ui_menu_entries();
    test_ui_flow_single();
    test_ui_flow_multi();
    test_ui_back_cancels();
    test_ui_error_and_link_failure();
    test_text_lines_fit();
}

/* ---- screenshots -------------------------------------------------------- */

void shots_capture_send(void) {
    t_wipe_all();
    t_dir("/ext/docs");
    FmpApp* app = t_app_new();
    fake_share_link_reset();
    int seq = 0;
    FmpShare* s = &app->share;
    t_open_dir(app, "/ext/docs");

    /* 1. Waiting for the phone. */
    CHECK(ui_open_receive(app));
    fmp_test_shot(app, "60_receive_waiting");

    /* 2. Two files: "photo.bmp" (3000 bytes) is about a fifth of the way in. */
    uint8_t photo[3000];
    fill_pattern(photo, sizeof(photo), 21);
    uint64_t hash = FMP_SHARE_HASH_BASIS;
    Tx r = offer(app, &seq, 0, 2, sizeof(photo), "photo.bmp");
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACCEPT && r.p[0] == FMP_SHARE_ACCEPT_OK);
    size_t off = 0;
    for(int i = 0; i < 5; i++) {
        r = send_chunk(app, &seq, off, photo + off, 128);
        CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == off + 128);
        hash = fmp_hash_update(hash, photo + off, 128);
        off += 128;
    }
    CHECK_INT(s->phase, FmpShareData);
    CHECK_INT(s->file_index, 0);
    CHECK_INT(s->file_count, 2);
    fmp_test_shot(app, "61_receive_progress");

    while(off < sizeof(photo)) {
        size_t n = sizeof(photo) - off > 128 ? 128 : sizeof(photo) - off;
        r = send_chunk(app, &seq, off, photo + off, n);
        CHECK(r.valid && r.type == FMP_SHARE_TYPE_ACK && rd64(r.p) == off + n);
        hash = fmp_hash_update(hash, photo + off, n);
        off += n;
    }
    r = finish_file(app, &seq, sizeof(photo), hash, 0);
    CHECK(r.valid && r.type == FMP_SHARE_TYPE_DONE && r.p[0] == 0 && r.p[1] == FMP_SHARE_DONE_OK);
    CHECK_INT(s->phase, FmpShareWaitInfo);

    static const char note[] = "notes for the flipper";
    CHECK_INT(phone_send(app, &seq, 1, 2, "notes.txt", note, sizeof(note) - 1), 0);
    CHECK_INT(s->phase, FmpShareDone);
    CHECK_INT(s->saved_count, 2);
    CHECK(file_equals("/ext/docs/photo.bmp", photo, sizeof(photo)));
    fmp_test_shot(app, "62_receive_done");

    /* 3. Failure: the hash sent with END does not match the received bytes. */
    CHECK(fmp_share_begin_receive(app, "/ext/docs", FmpScreenBrowse));
    uint8_t broken[64];
    fill_pattern(broken, sizeof(broken), 5);
    CHECK_INT(
        phone_send_full(
            app, &seq, 0, 1, "broken.bin", broken, sizeof(broken), sizeof(broken), true, 0),
        1);
    CHECK_INT(s->phase, FmpShareError);
    CHECK_STR(s->error, "File did not verify");
    CHECK(!t_exists("/ext/docs/broken.bin"));
    fmp_test_shot(app, "63_receive_error");

    t_app_free(app);
}
