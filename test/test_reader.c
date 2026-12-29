// The reader's thread, against a receiver roughly as measured on a Flipper and a tag as flipper-hitag2
// describes a real one. The clock, the timer and the DMA are made up: see stub/reader.
#include "../hitag2_reader.c"
#include "check.h"
#include "made_up.h"
#include "sample_fob.h"

#define SESSION_US (40000) // a tag takes a login only after this long without a command
#define START_US   (560000) // replies are lost for this long after the field starts

static Hitag2Reader* reader;
static Capture capture;

static uint64_t now_us, field_at, stop_at;
static uint64_t fob_at, heard_from, last_command;
static uint32_t deaf_us = 130000; // and for this long after such a pause
static bool logged_in, wait_password;
static int logins, plays_from_top;
static uint64_t lose_from = UINT64_MAX, lose_until = UINT64_MAX; // one edge in 50 meanwhile

static void tick(void) {
    static uint32_t calls;
    if(++calls > 50000000) {
        printf("FAIL the reader hangs\n");
        exit(1);
    }
    if(now_us >= stop_at || reader->session.state != Hitag2Reading) reader->stop = true;
}

void furi_delay_ms(uint32_t ms) {
    now_us += ms * 1000;
    tick();
}

void furi_hal_rfid_tim_read_capture_start(Capture callback, void* context) {
    (void)context;
    capture = callback;
    field_at = now_us;
}

// ---- The DMA. A whole script is played at once, and its edges are handed out one by one

static uint32_t dma_from, dma_length, dma_at;
static struct {
    uint32_t at, us;
    bool rise;
} edge[4000];
static int edges, next_edge;
static uint32_t rise_us;

void LL_DMA_SetMemoryAddress(int dma, int channel, uint32_t address) {
    (void)dma, (void)channel;
    dma_from = address - (uint32_t)(uintptr_t)reader->script.period;
}
void LL_DMA_SetDataLength(int dma, int channel, uint32_t length) {
    (void)dma, (void)channel;
    dma_length = length;
}
uint32_t LL_DMA_GetDataLength(int dma, int channel) {
    (void)dma, (void)channel;
    return dma_from + dma_length - dma_at;
}

static void add_edge(uint32_t at, uint32_t us, uint32_t later_us, bool rise) {
    edge[edges].at = at + later_us / HT2_T0_US;
    edge[edges].us = us + later_us;
    edge[edges++].rise = rise;
}

static void add_reply(uint32_t at, uint32_t us, uint32_t word) {
    Ht2Reply reply;
    make_reply(&reply, word, 1900, 0, 0);
    for(int i = 0; i < reply.count; i++)
        add_edge(at, us, reply.event[i] & 0x7FFF, reply.event[i] >> 15); // see Ht2Reply
}

/** What the tag does with a command. @param bits with a 1 on top */
static void tag_hears(uint64_t bits, uint32_t at, uint32_t us) {
    const uint64_t time = now_us + us;
    if(time < fob_at) return;
    const bool fresh = !last_command || time - last_command > SESSION_US;
    if(fresh) {
        logged_in = wait_password = false;
        heard_from = time + deaf_us;
        if(heard_from < field_at + START_US) heard_from = field_at + START_US;
    }
    last_command = time;

    uint32_t word;
    if(bits == (1ULL << 5 | 0x18)) {
        if(!fresh) return;
        wait_password = true;
        word = sample_fob.page[0];
    } else if(bits == (1ULL << 32 | PAXTON_PASSWORD)) {
        if(!wait_password) return;
        wait_password = false;
        logged_in = true;
        logins++;
        word = sample_fob.page[3];
    } else {
        if(!logged_in) return;
        const uint32_t page = sample_fob.page[bits >> 5 & 7];
        word = (bits >> 8 & 3) == 1 ? ~page : page;
    }
    if(time >= heard_from) add_reply(at, us, word);
}

void LL_DMA_EnableChannel(int dma, int channel) {
    (void)dma, (void)channel;
    const uint8_t* period = reader->script.period;
    CHECK(dma_from + dma_length == reader->script.size, "plays %u + %u", dma_from, dma_length);
    CHECK(period[dma_from] > 20, "starts without a gap");
    dma_at = dma_from;
    edges = next_edge = 0;
    rise_us = 0;
    if(reader->session.state != Hitag2Reading) return; // it took its time before this round
    if(!dma_from) plays_from_top++;

    const Commands sent = read_commands(&period[dma_from], dma_length);
    uint32_t us = 0;
    int next = 0;
    for(uint32_t i = 0; i < dma_length; i++) {
        if(next < sent.count && sent.reply_at[next] == i) {
            tag_hears(sent.command[next++], dma_from + i, us);
        }
        us += period[dma_from + i] + 1;
    }
    now_us += us;
}

size_t furi_stream_buffer_send(FuriStreamBuffer* b, const void* from, size_t size, uint32_t wait) {
    (void)wait;
    static int sent;
    if(now_us >= lose_from && now_us < lose_until && ++sent % 50 == 0) return 0;
    memcpy(&b->data[b->tail], from, size);
    b->tail += size;
    return size;
}

size_t furi_stream_buffer_receive(FuriStreamBuffer* b, void* to, size_t size, uint32_t wait) {
    tick();
    if(b->head == b->tail && next_edge < edges) {
        static int waits;
        if(++waits % 100 == 0) return 0; // none in time
        const int i = next_edge++;
        dma_at = edge[i].at;
        capture(!edge[i].rise, edge[i].us - rise_us, reader);
        if(edge[i].rise) rise_us = edge[i].us;
    } else if(next_edge >= edges) {
        // Nothing more comes, so the thread sleeps for as long as it asked to
        const uint64_t left_us = (uint64_t)(reader->script.size - dma_at) * HT2_T0_US;
        if(wait * 1000ULL > left_us) now_us += wait * 1000ULL - left_us;
        dma_at = reader->script.size;
    }
    if(b->tail - b->head < size) return 0;
    memcpy(to, &b->data[b->head], size);
    b->head += size;
    return size;
}

// ----

/** Read until an ending, for ms at most, with a fob that comes after fob_ms.
 *  @return how long the fob lay there, in ms */
static uint32_t read_fob(uint32_t ms, uint32_t fob_ms, Hitag2Session* session) {
    now_us = 1000;
    last_command = 0;
    logged_in = false;
    logins = plays_from_top = 0;
    stop_at = now_us + ms * 1000ULL;
    fob_at = now_us + fob_ms * 1000ULL;
    hitag2_reader_start(reader);
    hitag2_reader_stop(reader);
    hitag2_reader_get_session(reader, session);
    return now_us < fob_at ? 0 : (now_us - fob_at) / 1000;
}

int main(void) {
    reader = hitag2_reader_alloc();
    Hitag2Session session;

    for(int i = 0; i < 2; i++) { // also when it is started again
        read_fob(3000, 0, &session);
        CHECK(session.state == Hitag2Done, "not read, known %02X", session.fob.known);
        CHECK(!memcmp(&session.fob, &sample_fob, sizeof(sample_fob)), "another fob");
        CHECK(logins == 1, "%d logins for a fob that answers", logins);
        CHECK(plays_from_top == 1, "%d rounds with a login", plays_from_top);
        CHECK(
            now_us < 1300000,
            "a fob that is there at the start took %u ms",
            (unsigned)(now_us / 1000));
    }

    // Nothing of the round with the login is heard: the one after it has to come all the same
    const uint32_t usual = deaf_us;
    deaf_us = 330000;
    read_fob(4000, 1000, &session);
    CHECK(session.state == Hitag2Done, "not read when the receiver is slow");
    deaf_us = usual;

    uint32_t total = 0, longest = 0;
    const int tries = 1000;
    for(int i = 0; i < tries; i++) {
        const uint32_t took = read_fob(9000, 1000 + roll() % 2000, &session);
        CHECK(session.state == Hitag2Done, "a fob that came later is not read");
        total += took;
        if(took > longest) longest = took;
    }
    printf("a fob put down any time      read in %u ms, %u at most\n", total / tries, longest);
    CHECK(longest < 2000, "too slow");

    read_fob(3000, 9000, &session);
    CHECK(session.state == Hitag2Reading && !session.pages, "a fob out of nothing");

    lose_from = 630000; // after two rounds, which brought a page or two
    read_fob(4000, 0, &session);
    CHECK(!session.fob.known, "a round with lost edges counts");
    CHECK(session.heard && !session.pages, "a signal from before");
    lose_until = 2000000;
    read_fob(4000, 0, &session);
    CHECK(session.state == Hitag2Done, "not read after lost edges");

    hitag2_reader_free(reader);
    printf("reader: %d failures\n", failures);
    return failures != 0;
}
