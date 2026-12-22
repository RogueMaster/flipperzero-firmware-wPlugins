#include "recorder.h"
#include "line_reader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if(!(x)) {                                                                                 \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x);                                \
            exit(1);                                                                               \
        }                                                                                          \
    } while(0)
typedef struct {
    FwRecorder r;
    char last[64];
    unsigned sends, writes, finishes, abandons, messages, prepares;
    bool write_fail, finish_fail, send_fail;
    uint8_t data[4096];
    size_t size;
    uint32_t now;
} Fake;
static bool send_command(void* ctx, const char* s) {
    Fake* f = ctx;
    strcpy(f->last, s);
    ++f->sends;
    return !f->send_fail;
}
static bool write_bytes(void* ctx, const uint8_t* p, size_t n) {
    Fake* f = ctx;
    ++f->writes;
    if(f->write_fail)
        return false;
    CHECK(f->size + n <= sizeof(f->data));
    memcpy(f->data + f->size, p, n);
    f->size += n;
    return true;
}
static bool finish(void* ctx, const FwCaptureInfo* info) {
    Fake* f = ctx;
    ++f->finishes;
    CHECK(info->bytes == f->size);
    return !f->finish_fail;
}
static void abandon(void* ctx, const char* s) {
    Fake* f = ctx;
    CHECK(*s);
    ++f->abandons;
}
static void tell(void* ctx, const char* s) {
    Fake* f = ctx;
    CHECK(*s);
    ++f->messages;
}
static void init(Fake* f) {
    memset(f, 0, sizeof(*f));
    fw_recorder_init(&f->r, (FwRecorderIo){f, send_command, write_bytes, finish, abandon, tell});
    CHECK(fw_recorder_start(&f->r, 60, 0, 0));
    fw_recorder_tick(&f->r, 0);
    CHECK(!strcmp(f->last, "status"));
}
static void reply(Fake* f, const char* s) {
    fw_recorder_line(&f->r, s);
    fw_recorder_prompt(&f->r);
    fw_recorder_tick(&f->r, ++f->now);
}
static void started(Fake* f) {
    init(f);
    reply(f, "STATUS radio=idle aps=1 target=1 deauth=available storage=stream-only");
    CHECK(!strcmp(f->last, "target show"));
    reply(f, "TARGET bssid=02:00:00:00:00:01 channel=1");
    CHECK(!strcmp(f->last, "capture start 60 0"));
    reply(f, "OK capture id=7 seconds=60 epoch=0 limit=1048576 format=pcap-radiotap");
    CHECK(!strcmp(f->last, "capture read 7 0"));
}
static const uint8_t global[24] = {0xd4, 0xc3, 0xb2, 0xa1, 2,    0, 4, 0, 0,   0, 0, 0,
                                   0,    0,    0,    0,    0x0f, 9, 0, 0, 127, 0, 0, 0};
static void chunk(char* line, uint32_t seq, const uint8_t* p, size_t size) {
    int n = snprintf(line, FW_LINE_MAX, "DATA 7 %lu %u %08lx ", (unsigned long)seq, (unsigned)size,
                     (unsigned long)fw_crc32(p, size));
    for(size_t i = 0; i < size; ++i)
        snprintf(line + n + i * 2, 3, "%02x", p[i]);
}
static void header(Fake* f) {
    char line[FW_LINE_MAX];
    chunk(line, 0, global, 24);
    reply(f, line);
    CHECK(!strcmp(f->last, "capture ack 7 0"));
    reply(f, "ACK 7 0");
    CHECK(!strcmp(f->last, "capture read 7 1"));
}
static void final_line(char* line, uint32_t sequence, uint32_t records, uint32_t bytes) {
    snprintf(line, FW_LINE_MAX,
             "CAPTURE id=7 active=0 queued=0 sequence=%lu reason=timeout seen=10 retained=%lu "
             "bytes=%lu dropped=2 invalid=0 filtered=8 eapol=4 m1=1 m2=1 m3=1 m4=1 "
             "validation=unvalidated pmf_ap=unknown",
             (unsigned long)sequence, (unsigned long)records, (unsigned long)bytes);
}
static void empty_complete(Fake* f) {
    char line[FW_LINE_MAX];
    reply(f, "END 7 1");
    CHECK(!strcmp(f->last, "capture status"));
    final_line(line, 1, 0, 0);
    reply(f, line);
    CHECK(!strcmp(f->last, "capture close 7"));
    reply(f, "OK capture closed");
}
static void test_success(void) {
    Fake f;
    started(&f);
    header(&f);
    empty_complete(&f);
    CHECK(f.r.phase == FwDone);
    CHECK(f.writes == 1 && f.finishes == 1 && !f.abandons);
    CHECK(f.r.info.dropped == 2 && f.r.info.eapol == 4);
    CHECK(!memcmp(f.data, global, 24));
    CHECK(fw_recorder_start(&f.r, 1, 1700000000, 100));
}
static void test_retries(void) {
    Fake f;
    char line[FW_LINE_MAX];
    started(&f);
    chunk(line, 0, global, 24);
    line[strlen(line) - 1] = 'f';
    reply(&f, line);
    CHECK(!f.writes);
    fw_recorder_tick(&f.r, f.now += 3000);
    CHECK(!strcmp(f.last, "capture read 7 0"));
    chunk(line, 0, global, 24);
    reply(&f, line);
    CHECK(f.writes == 1);
    fw_recorder_tick(&f.r, f.now += 3000);
    CHECK(!strcmp(f.last, "capture ack 7 0"));
    fw_recorder_line(&f.r, line);
    CHECK(f.writes == 1);
    reply(&f, "ACK 7 99");
    CHECK(f.r.info.sequence == 0);
    reply(&f, "ACK 7 0");
    CHECK(f.r.info.sequence == 1);
    reply(&f, "ACK 7 0");
    CHECK(f.r.info.sequence == 1);
    empty_complete(&f);
    CHECK(f.r.phase == FwDone && f.size == 24);
}
static void test_lost_prompt(void) {
    Fake f;
    started(&f);
    char line[FW_LINE_MAX];
    chunk(line, 0, global, 24);
    fw_recorder_line(&f.r, line);
    CHECK(f.writes == 1);
    fw_recorder_tick(&f.r, f.now += 3000);
    CHECK(!strcmp(f.last, ""));
    fw_recorder_line(&f.r, line);
    CHECK(f.writes == 1);
    fw_recorder_prompt(&f.r);
    fw_recorder_tick(&f.r, ++f.now);
    CHECK(!strcmp(f.last, "capture ack 7 0"));
}
static void test_failures(void) {
    Fake f;
    init(&f);
    reply(&f, "STATUS radio=capturing aps=1 target=1");
    CHECK(f.r.phase == FwFailed && !strcmp(f.last, "status"));
    init(&f);
    reply(&f, "STATUS radio=idle");
    reply(&f, "TARGET none");
    CHECK(f.r.phase == FwFailed && !f.r.possible_start);
    init(&f);
    reply(&f, "STATUS radio=idle");
    reply(&f, "TARGET bssid=02:00:00:00:00:01 channel=1");
    unsigned before = f.sends;
    fw_recorder_tick(&f.r, f.now += 3000);
    CHECK(f.r.phase == FwAbort && f.sends == before);
    fw_recorder_tick(&f.r, ++f.now);
    CHECK(!strcmp(f.last, "capture discard"));
    reply(&f, "OK capture discarded");
    CHECK(f.r.phase == FwFailed);
    init(&f);
    reply(&f, "STATUS radio=idle");
    reply(&f, "TARGET bssid=02:00:00:00:00:01 channel=1");
    reply(&f, "error: busy");
    CHECK(f.r.phase == FwFailed && !strcmp(f.last, "capture start 60 0"));
    started(&f);
    f.write_fail = true;
    char line[FW_LINE_MAX];
    chunk(line, 0, global, 24);
    reply(&f, line);
    CHECK(f.r.phase == FwAbort && !strcmp(f.last, "capture discard") && !f.size);
    started(&f);
    header(&f);
    reply(&f, "END 7 1");
    final_line(line, 1, 0, 1);
    reply(&f, line);
    CHECK(f.r.phase == FwAbort && !f.finishes);
    started(&f);
    header(&f);
    f.finish_fail = true;
    empty_complete(&f);
    CHECK(f.r.phase == FwFailed && f.abandons == 1);
    started(&f);
    reply(&f, "ready: show, reset");
    CHECK(f.r.phase == FwFailed);
    /* Board restarts during a WAIT backoff pause (!r->sent) must abort immediately. */
    const char* restarts[] = {"ready: boot", "ready:boot", "restarting"};
    for(unsigned i = 0; i < sizeof(restarts) / sizeof(restarts[0]); ++i) {
        started(&f);
        header(&f);
        reply(&f, "WAIT 7 1");
        CHECK(fw_recorder_active(&f.r) && !f.r.sent);
        fw_recorder_line(&f.r, restarts[i]);
        CHECK(f.r.phase == FwFailed && !f.r.possible_start && f.abandons == 1);
        CHECK(!strcmp(f.r.error, "error: board restarted; partial retained"));
    }
    started(&f);
    for(unsigned i = 0; i < 5; ++i)
        fw_recorder_tick(&f.r, f.now += 3000);
    CHECK(f.r.phase == FwAbort);
    started(&f);
    fw_recorder_tick(&f.r, 121000);
    CHECK(f.r.phase == FwAbort);
    started(&f);
    reply(&f, "END 7 0");
    CHECK(f.r.phase == FwAbort);
}
static void test_stop_and_commands(void) {
    Fake f;
    started(&f);
    header(&f);
    CHECK(fw_recorder_command(&f.r, "deauth once 2"));
    CHECK(!fw_recorder_command(&f.r, "show"));
    reply(&f, "WAIT 7 1");
    fw_recorder_tick(&f.r, f.now += 50);
    CHECK(!strcmp(f.last, "deauth once 7 2 1"));
    reply(&f, "DEAUTH supported=1");
    CHECK(f.r.phase == FwRead);
    CHECK(!fw_recorder_command(&f.r, "capture read 7 1"));
    CHECK(!fw_recorder_command(&f.r, "capture ack 7 1"));
    CHECK(!fw_recorder_command(&f.r, "capture close 7"));
    CHECK(!fw_recorder_command(&f.r, "capture stream 60"));
    CHECK(fw_recorder_command(&f.r, "stop"));
    reply(&f, "WAIT 7 1");
    fw_recorder_tick(&f.r, f.now += 50);
    CHECK(!strcmp(f.last, "stop"));
    reply(&f, "OK stop requested");
    CHECK(!strcmp(f.last, "capture read 7 1"));
    empty_complete(&f);
    CHECK(f.r.phase == FwDone);
    init(&f);
    fw_recorder_stop(&f.r, false);
    CHECK(f.r.phase == FwFailed && !f.r.possible_start);
}
static void test_queued_stop_and_numeric_shortcut(void) {
    Fake f;
    started(&f);
    header(&f);
    CHECK(fw_recorder_command(&f.r,
                              "deauth once 000000000000000000000000000000000000000000000000002"));
    CHECK(!strcmp(f.r.queued, "deauth once 7 2 1"));
    CHECK(fw_recorder_command(&f.r, "stop"));
    reply(&f, "WAIT 7 1");
    fw_recorder_tick(&f.r, f.now += 50);
    CHECK(!strcmp(f.last, "stop"));
    reply(&f, "OK stop requested");
    /* A stop must cancel queued work instead of submitting it after stopping. */
    CHECK(!f.r.queued[0]);
}

static void test_protocol(void) {
    uint32_t n;
    CHECK(fw_number("4294967295", UINT32_MAX, &n) && n == UINT32_MAX);
    CHECK(!fw_number("4294967296", UINT32_MAX, &n));
    CHECK(!fw_number("-1", UINT32_MAX, &n));
    CHECK(!fw_number("", UINT32_MAX, &n));
    CHECK(!fw_number(" 1", UINT32_MAX, &n));
    CHECK(!fw_number("9", 8, &n));
    CHECK(!fw_number("60x", 600, &n));
    CHECK(fw_mac("02:00:00:00:00:01"));
    CHECK(!fw_mac("01:00:00:00:00:01"));
    CHECK(!fw_mac("00:00:00:00:00:00"));
    CHECK(!fw_mac("zz:00:00:00:00:01"));
    CHECK(fw_filename("test-01_A.pcap"));
    CHECK(!fw_filename("../test.pcap"));
    CHECK(!fw_filename("test.pcap.partial"));
    CHECK(!fw_filename(".pcap"));
    CHECK(!fw_filename("C:\\test.pcap"));
    CHECK(!fw_filename("test.pcap:stream"));
    char long_name[FW_FILENAME_MAX + 2];
    memset(long_name, 'a', sizeof(long_name));
    strcpy(long_name + FW_FILENAME_MAX - 5, ".pcap");
    CHECK(fw_filename(long_name));
    strcpy(long_name + FW_FILENAME_MAX - 4, ".pcap");
    long_name[FW_FILENAME_MAX - 5] = 'a';
    CHECK(!fw_filename(long_name));
    CHECK(!fw_command("show\rreset"));
    CHECK(fw_command("capture stream 60 deauth 2"));
    CHECK(fw_crc32((const uint8_t*)"123456789", 9) == 0xcbf43926u);
    char field[12];
    CHECK(fw_field("ROW x=1 y=2", "x", field, sizeof(field)) && !strcmp(field, "1"));
    CHECK(!fw_field("ROW x=1 x=2", "x", field, sizeof(field)));
    uint8_t data[256];
    size_t size;
    char line[FW_LINE_MAX];
    chunk(line, 0, global, 24);
    CHECK(fw_chunk(line, 7, 0, data, &size) && size == 24);
    CHECK(!fw_chunk(line, 8, 0, data, &size));
    CHECK(!fw_chunk(line, 7, 1, data, &size));
    strcat(line, " extra");
    CHECK(!fw_chunk(line, 7, 0, data, &size));
}
static void test_directory_names(void) {
    const char* extensions[] = {".pcap", ".pcapng"};
    const char* suffixes[] = {"", ".partial", ".json"};
    for(unsigned i = 0; i < sizeof(extensions) / sizeof(*extensions); ++i) {
        char base[FW_FILENAME_MAX + 1];
        memset(base, 'a', sizeof(base));
        strcpy(base + FW_FILENAME_MAX - strlen(extensions[i]), extensions[i]);
        for(unsigned j = 0; j < sizeof(suffixes) / sizeof(*suffixes); ++j) {
            /* Model storage_dir_read truncating a long entry to fit its buffer. */
            char entry[FW_DIR_NAME_SIZE];
            snprintf(entry, sizeof(entry), "%s%s", base, suffixes[j]);
            CHECK(fw_filename(entry) == (suffixes[j][0] == '\0'));
        }
    }
}
static void test_chunk_boundaries(void) {
    uint8_t bytes[FW_CHUNK_MAX], decoded[FW_CHUNK_MAX];
    char line[FW_LINE_MAX + 1], original[FW_LINE_MAX + 1];
    for(unsigned i = 0; i < FW_CHUNK_MAX; ++i)
        bytes[i] = (uint8_t)i;
    for(unsigned length = 1; length <= FW_CHUNK_MAX; ++length) {
        chunk(line, UINT32_MAX, bytes, length);
        strcpy(original, line);
        size_t size = 999;
        CHECK(fw_chunk(line, 7, UINT32_MAX, decoded, &size));
        CHECK(size == length && !memcmp(bytes, decoded, length));
        CHECK(!strcmp(line, original)); /* Read-only input, including failed CRCs. */
        line[strlen(line) - 1] = line[strlen(line) - 1] == '0' ? '1' : '0';
        strcpy(original, line);
        size = 999;
        CHECK(!fw_chunk(line, 7, UINT32_MAX, decoded, &size) && size == 999);
        CHECK(!strcmp(line, original));
    }
    size_t size = 999;
    CHECK(fw_chunk("DATA 4294967295 4294967295 1 D202EF8D 00", UINT32_MAX, UINT32_MAX, decoded,
                   &size) &&
          size == 1 && !decoded[0]);
    const char* invalid[] = {"",
                             "DATA",
                             "DATA ",
                             "DATA 7",
                             "DATA 7 0",
                             "DATA 7 0 1",
                             "DATA 7 0 0 D202EF8D 00",
                             "DATA 7 0 257 D202EF8D 00",
                             "DATA 4294967296 0 1 D202EF8D 00",
                             "DATA 7 4294967296 1 D202EF8D 00",
                             "DATA 7  0 1 D202EF8D 00",
                             "DATA 7\t0 1 D202EF8D 00",
                             "DATA 7 0 1 D202EF8 00",
                             "DATA 7 0 1 D202EF8G 00",
                             "DATA 7 0 1 D202EF8D 0",
                             "DATA 7 0 1 D202EF8D 00 "};
    for(unsigned i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        size = 999;
        CHECK(!fw_chunk(invalid[i], 7, 0, decoded, &size) && size == 999);
    }
    /* Long zero-padded numbers used to fit the line-copy parser. Preserve them,
     * and enforce the UART limit even when no terminator exists in the buffer. */
    const char* tail = "7 0 1 d202ef8d 00";
    memset(line, '0', FW_LINE_MAX);
    memcpy(line, "DATA ", 5);
    strcpy(line + FW_LINE_MAX - 1 - strlen(tail), tail);
    CHECK(strlen(line) == FW_LINE_MAX - 1);
    CHECK(fw_chunk(line, 7, 0, decoded, &size) && size == 1);
    memset(line, 'X', sizeof(line));
    line[FW_LINE_MAX] = 0;
    CHECK(!fw_chunk(line, 7, 0, decoded, &size));
    char unterminated[FW_LINE_MAX];
    memset(unterminated, 'X', sizeof(unterminated));
    CHECK(!fw_chunk(unterminated, 7, 0, decoded, &size));
}

static void test_pcap(void) {
    uint8_t bytes[24 + 16 + 15 + 4] = {0};
    memcpy(bytes, global, 24);
    bytes[32] = 19;
    bytes[36] = 19;
    bytes[42] = 15;
    bytes[44] = 0x2a;
    bytes[50] = 0x6c;
    bytes[51] = 9;
    bytes[52] = 0x80;
    bytes[54] = 0xd0;
    for(size_t step = 1; step <= sizeof(bytes); ++step) {
        FwPcap p = {.channel = 1};
        for(size_t off = 0; off < sizeof(bytes); off += step) {
            size_t count = sizeof(bytes) - off;
            if(count > step)
                count = step;
            CHECK(fw_pcap_feed(&p, bytes + off, count));
        }
        CHECK(fw_pcap_complete(&p) && p.records == 1 && p.bytes == sizeof(bytes));
    }
    for(size_t cut = 0; cut < sizeof(bytes); ++cut) {
        FwPcap p = {.channel = 1};
        CHECK(fw_pcap_feed(&p, bytes, cut));
        CHECK(fw_pcap_complete(&p) == (cut == 24));
    }
    FwPcap p = {.channel = 2};
    CHECK(!fw_pcap_feed(&p, bytes, sizeof(bytes)));
    p = (FwPcap){0};
    bytes[52] = 0;
    CHECK(!fw_pcap_feed(&p, bytes, sizeof(bytes)));
    bytes[52] = 0x80;
    p = (FwPcap){0};
    bytes[36] = 18;
    CHECK(!fw_pcap_feed(&p, bytes, sizeof(bytes)));
    bytes[36] = 19;
    p = (FwPcap){0};
    bytes[0] = 0;
    CHECK(!fw_pcap_feed(&p, bytes, sizeof(bytes)));
    p = (FwPcap){.bytes = FW_BYTE_LIMIT + 24};
    CHECK(!fw_pcap_feed(&p, global, 1));
}
typedef struct {
    unsigned lines, prompts, overflows;
    char last[FW_LINE_MAX];
} LineFake;
static void got_line(void* p, const char* s) {
    LineFake* f = p;
    ++f->lines;
    strcpy(f->last, s);
}
static void got_prompt(void* p) { ++((LineFake*)p)->prompts; }
static void got_overflow(void* p) { ++((LineFake*)p)->overflows; }
static void test_lines(void) {
    const char* text = "\r\r\n> \r\nDATA fragment\r\n> ";
    FwLines reader = {0};
    LineFake f = {0};
    for(size_t i = 0; i < strlen(text); ++i)
        fw_lines_feed(&reader, (const uint8_t*)text + i, 1, &f, got_line, got_prompt, got_overflow);
    CHECK(f.prompts == 2 && f.lines == 3 && !f.overflows && !strcmp(f.last, "DATA fragment"));
    uint8_t huge[1200];
    memset(huge, 'A', sizeof(huge));
    fw_lines_feed(&reader, huge, sizeof(huge), &f, got_line, got_prompt, got_overflow);
    const char* suffix = "DATA 7 0 fake\nOK\n";
    fw_lines_feed(&reader, (const uint8_t*)suffix, strlen(suffix), &f, got_line, got_prompt,
                  got_overflow);
    CHECK(f.overflows == 1 && !strcmp(f.last, "OK"));
}

static void test_startup_probe(void) {
    const char* response = "\r\nerror: invalid or too long command\r\n> ";
    for(unsigned offset = 0; offset <= 2; offset += 2) {
        const uint8_t* data = (const uint8_t*)response + offset;
        size_t length = strlen(response) - offset;
        for(size_t n = 0; n < length; ++n)
            CHECK(!fw_startup_skip(data, n));
        size_t skip = fw_startup_skip(data, length);
        CHECK(skip == length - 2 && !memcmp(data + skip, "> ", 2));
    }
    const char* keep[] = {"\r\n> ", "error: other\r\n> ", "ready: boot\r\n> ",
                          "error: invalid or too long command\r\nmore\r\n> "};
    for(unsigned i = 0; i < sizeof(keep) / sizeof(keep[0]); ++i)
        CHECK(!fw_startup_skip((const uint8_t*)keep[i], strlen(keep[i])));
}

static bool refuse_open(void* ctx) {
    Fake* f = ctx;
    ++f->prepares;
    CHECK(f->r.phase == FwTarget && f->r.reply && f->r.prompt);
    CHECK(!f->r.possible_start);
    return false;
}
static void pending_line(void* ctx, const char* line) { fw_recorder_line(&((Fake*)ctx)->r, line); }
static void pending_prompt(void* ctx) { fw_recorder_prompt(&((Fake*)ctx)->r); }
static void unexpected_overflow(void* ctx) {
    (void)ctx;
    CHECK(false);
}

static void test_terminal_preflight(void) {
    Fake f;
    const char* rejection = "TARGET none\r\nNext: help - list command syntax\r\n> ";
    size_t n = strlen(rejection);
    for(size_t split = 0; split < n; ++split) {
        init(&f);
        f.r.prepare = refuse_open;
        reply(&f, "STATUS radio=idle");
        CHECK(fw_recorder_pending(&f.r) && !strcmp(f.last, "target show"));
        FwLines lines = {0};
        fw_lines_feed(&lines, (const uint8_t*)rejection, split, &f, pending_line, pending_prompt,
                      unexpected_overflow);
        fw_recorder_tick(&f.r, ++f.now);
        /* Even the final space of the board prompt belongs to this reply. */
        CHECK(fw_recorder_active(&f.r) && !f.messages);
        fw_lines_feed(&lines, (const uint8_t*)rejection + split, n - split, &f, pending_line,
                      pending_prompt, unexpected_overflow);
        fw_recorder_tick(&f.r, ++f.now);
        CHECK(f.r.phase == FwFailed && !fw_recorder_pending(&f.r));
        CHECK(!strcmp(f.r.error, "error: select an AP before sd capture"));
        CHECK(f.sends == 2 && !f.prepares && !f.writes && !f.abandons && !f.messages);
    }
    init(&f);
    f.r.prepare = refuse_open;
    fw_recorder_line(&f.r, "STATUS radio=busy");
    fw_recorder_tick(&f.r, 2999);
    CHECK(f.r.phase == FwReject && !f.prepares && !f.abandons);
    fw_recorder_tick(&f.r, 3000);
    CHECK(f.r.phase == FwFailed && f.sends == 1);

    init(&f);
    f.r.prepare = refuse_open;
    reply(&f, "STATUS radio=idle");
    fw_recorder_line(&f.r, "TARGET bssid=02:00:00:00:00:01 channel=1");
    fw_recorder_tick(&f.r, ++f.now);
    CHECK(!f.prepares && f.sends == 2);
    fw_recorder_prompt(&f.r);
    fw_recorder_tick(&f.r, ++f.now);
    CHECK(f.prepares == 1 && !f.abandons && f.r.phase == FwFailed);
    CHECK(f.sends == 2 && !f.r.possible_start && !f.writes);
    CHECK(fw_recorder_start(&f.r, 1, 0, ++f.now) && !f.r.prepare);
}
static void test_hil_health(void) {
    char text[FW_HIL_BODY_SIZE + 1];
    fw_hil_health(text, "123456789abc", "clean", 0, 1);
    CHECK(!strcmp(text, "HIL git=123456789abc src=clean tick=0000000000 heap=000001"));
    CHECK(strlen(text) + 6 == 64);
    fw_hil_health(text, "0123456789abcdef", "dirty", UINT32_MAX, 999999);
    CHECK(!strcmp(text, "HIL git=0123456789ab src=dirty tick=4294967295 heap=999999"));
    CHECK(strlen(text) + 6 == 64);
    static const struct {
        const char* revision;
        const char* state;
        size_t heap;
    } bad[] = {
        {"unknown", "unknown", 1},          {"123456789abc", "unknown", 1},
        {"123456789ab", "clean", 1},        {"123456789abz", "clean", 1},
        {"123456789abc", "dirty", 1000000},
    };
    for(size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        fw_hil_health(text, bad[i].revision, bad[i].state, 42, bad[i].heap);
        CHECK(strlen(text) + 6 == 64 && !strncmp(text, "error: HIL ", 11));
    }
}

int main(void) {
    test_hil_health();
    test_success();
    test_retries();
    test_lost_prompt();
    test_failures();
    test_stop_and_commands();
    test_queued_stop_and_numeric_shortcut();
    test_protocol();
    test_directory_names();
    test_chunk_boundaries();
    test_pcap();
    test_lines();
    test_startup_probe();
    test_terminal_preflight();
    printf("PASS: %u checks across 14 protocol/recorder suites\n", checks);
    return 0;
}
