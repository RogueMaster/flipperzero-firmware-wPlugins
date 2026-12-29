// Reading: from the edges to the pages, on recordings and on made-up replies.
#include "check.h"
#include "made_up.h"
#include "sample_fob.h"

static uint32_t random_word(void) {
    return (uint32_t)roll() << 1 ^ (uint32_t)roll();
}

// ---- The script

static Hitag2Script script;

// Recording: "HT2P", script length, edge count, 0, 0, the script, the edges. They come from an
// older reader, which played one script in a loop, with a login in every round.
// An edge: bit 31 set for a fall, 15 bits of time since the last rise, 16 bits of script position.
typedef struct {
    uint32_t size, edges;
    uint8_t* script;
    uint32_t* edge;
} Recording;

static Recording load(const char* path) {
    char magic[4] = "";
    uint32_t head[4] = {0};
    FILE* file = fopen(path, "rb");
    if(!file) {
        CHECK(false, "no %s", path);
        exit(1);
    }
    size_t got = fread(magic, 1, 4, file) + fread(head, 4, 4, file);
    const Recording r = {head[0], head[1], malloc(head[0]), malloc(head[1] * 4)};
    got += fread(r.script, 1, r.size, file) + fread(r.edge, 4, r.edges, file);
    fclose(file);
    CHECK(got == 8 + r.size + r.edges && !memcmp(magic, "HT2P", 4), "%s is damaged", path);
    return r;
}

static void test_script(void) {
    hitag2_script_build(&script);
    CHECK(script.size <= HT2_SCRIPT_MAX, "%u bytes", script.size);

    // A simulated fob answered every command of the recording, so ours have to be the same
    const Recording r = load("test/recordings/fob1.rec");
    const Commands ours = read_commands(script.period, script.size);
    const Commands recorded = read_commands(r.script, r.size);
    CHECK(ours.count == COMMANDS && recorded.count == COMMANDS, "%d commands", ours.count);
    CHECK(!memcmp(ours.command, recorded.command, sizeof(ours.command)), "other commands");
    CHECK(
        ours.bits == recorded.bits && !memcmp(ours.bit_length, recorded.bit_length, ours.bits),
        "other bit lengths");
    CHECK(!memcmp(&ours.reply_at[2], script.reply_at, sizeof(script.reply_at)), "reply_at");
    for(int i = 1; i < COMMANDS; i++) {
        const int wait = ours.reply_at[i] - ours.reply_at[i - 1];
        const int recorded_wait = recorded.reply_at[i] - recorded.reply_at[i - 1];
        CHECK(wait >= recorded_wait, "wait %d is shorter than the one that worked", i);
    }

    const uint8_t carrier = r.script[0], gap = r.script[first_gap(r.script)];
    for(size_t i = 0; i < script.size; i++) {
        const uint8_t period = script.period[i];
        CHECK(period == carrier || period == gap, "period %u at %zu", period, i);
    }
    CHECK(
        script.size == script.reply_at[HT2_REPLIES - 1] + HT2_REPLY_WAIT + HT2_IDLE,
        "the idle time at the end");

    // Played from pages_at it starts at a gap, as at the top, and has only the page reads in it
    CHECK(is_gap(script.period[0]) && is_gap(script.period[script.pages_at]), "first gaps");
    const Commands again =
        read_commands(&script.period[script.pages_at], script.size - script.pages_at);
    CHECK(again.count == HT2_REPLIES, "%d page reads", again.count);
    CHECK(!memcmp(again.command, &ours.command[2], HT2_REPLIES * 8), "other page reads");

    // The end of the script is one past it: edges after that came between two rounds
    Hitag2Round round = {0};
    const uint16_t idle_at = script.size - HT2_IDLE;
    const uint16_t position[] = {idle_at - 1, idle_at, script.size - 1, script.size};
    for(int i = 0; i < COUNT(position); i++) {
        const Hitag2Edge edge = {.time_us = 300000, .position = position[i]};
        hitag2_script_sort(&script, &round, &edge);
    }
    CHECK(round.idle_edges == 2, "%u idle edges", round.idle_edges);

    // An answer to the login is no answer to a page read
    memset(&round, 0, sizeof(round));
    for(uint32_t at = 0; at < script.pages_at; at += 16) {
        const Hitag2Edge edge = {.time_us = 300000 + at * 8, .position = at, .rise = at & 16};
        hitag2_script_sort(&script, &round, &edge);
    }
    for(int i = 0; i < HT2_REPLIES; i++)
        CHECK(!round.reply[i].count, "an edge of the login in reply %d", i);
    printf("script                       %u bytes, %d commands\n", script.size, ours.count);
}

// ---- Recordings

/** @param late how many periods an interrupt can come too late */
static void replay(const char* path, int least, bool expect_fob, int late) {
    const Recording r = load(path);
    static Hitag2Script old;
    const Commands commands = read_commands(r.script, r.size);
    CHECK(commands.count == COMMANDS, "commands");
    memcpy(old.reply_at, &commands.reply_at[2], sizeof(old.reply_at));
    old.size = r.size;
    CHECK(old.size == old.reply_at[HT2_REPLIES - 1] + HT2_REPLY_WAIT + HT2_IDLE, "idle time");

    Hitag2Round round = {0};
    Hitag2Session session = {0};
    int rounds = 0, right = 0, wrong = 0, done_at = 0;
    uint32_t before = 0, rise_us = 0;
    for(uint32_t i = 0; i < r.edges; i++) {
        const uint32_t position = r.edge[i] & 0xFFFF;
        if(position < before) {
            int pages = 0;
            for(int p = 0; p < PAXTON_PAGES; p++) {
                uint32_t page;
                if(!ht2_decode_page(
                       &round.reply[HT2_REPLY_PAGE(p)], &round.reply[HT2_REPLY_INVERTED(p)], &page))
                    continue;
                if(page == sample_fob.page[p])
                    pages++;
                else
                    wrong++;
            }
            rounds++;
            right += pages == PAXTON_PAGES;

            hitag2_session_round(&session, &round);
            if(session.state != Hitag2Reading && !done_at) done_at = rounds;
            memset(&round, 0, sizeof(round));
        }
        before = position;

        // As the capture interrupt does it
        Hitag2Edge edge = {
            .time_us = rise_us + (r.edge[i] >> 16 & 0x7FFF),
            .position = position + (late ? roll() % late : 0),
            .rise = !(r.edge[i] >> 31),
        };
        if(edge.rise) rise_us = edge.time_us;
        hitag2_script_sort(&old, &round, &edge);
    }
    printf(
        "%-28s %2d rounds, whole fob right in %2d, wrong pages %d, done in round %d\n",
        late ? "  with late interrupts" : path,
        rounds,
        right,
        wrong,
        done_at);
    CHECK(session.state == (expect_fob ? Hitag2Done : Hitag2Reading), "state %d", session.state);
    CHECK(!expect_fob || !memcmp(&session.fob, &sample_fob, sizeof(sample_fob)), "another fob");
    CHECK(!expect_fob || done_at <= 4, "took %d rounds", done_at);
    CHECK(wrong == 0, "wrong pages");
    CHECK(right >= least, "only %d right", right);
    free(r.script);
    free(r.edge);
}

/** Rounds as the app's own reader heard them on a Flipper, from the start of the field on. Here it
 *  had to log in twice. The file is a plain copy of Hitag2Round: when that changes, record again. */
static void test_app_rounds(void) {
    FILE* file = fopen("test/recordings/app.rounds", "rb");
    Hitag2Round round;
    Hitag2Session session = {0};
    int rounds = 0, done_at = 0;
    while(file && fread(&round, sizeof(round), 1, file) == 1) {
        rounds++;
        hitag2_session_round(&session, &round);
        if(session.state != Hitag2Reading && !done_at) done_at = rounds;
    }
    if(file) fclose(file);
    CHECK(rounds == 5, "%d rounds in the file", rounds);
    CHECK(session.state == Hitag2Done && done_at == 5, "done in round %d", done_at);
    CHECK(!memcmp(&session.fob, &sample_fob, sizeof(sample_fob)), "another fob");
    printf("rounds from the app          %d, done in round %d\n", rounds, done_at);
}

// ---- Made-up replies

static void test_any_word(void) {
    static const uint32_t corner[] = {
        0, ~0U, 1, 0x80000000, 0x7FFFFFFF, 0xFFFFFFFE, 0xAAAAAAAA, 0x55555555};
    const int tries = 20000;
    int decoded = 0;
    for(int i = 0; i < tries; i++) {
        const bool special = i < COUNT(corner);
        const uint32_t word = special ? corner[i] : random_word();
        const int narrow = special ? 0 : (roll() % 3) * 24;
        const int jitter = special ? 0 : roll() % 12;
        Ht2Reply a, b;
        make_reply(&a, word, 1900 + roll() % 200, narrow, jitter);
        make_reply(&b, ~word, 1900 + roll() % 200, narrow, jitter);
        uint32_t page = 0;
        if(ht2_decode_page(&a, &b, &page)) {
            decoded++;
            CHECK(page == word, "%08X read as %08X", word, page);
        } else {
            CHECK(!special, "%08X not read", word);
        }
    }
    printf("made-up words                %d of %d read, none wrong\n", decoded, tries);
    CHECK(decoded > tries * 99 / 100, "too few");
}

static void test_damage(void) {
    const int tries = 20000;
    int wrong_missing = 0, wrong_moved = 0;
    for(int i = 0; i < tries; i++) {
        const uint32_t word = random_word();
        Ht2Reply a, b, *hit = roll() & 1 ? &a : &b;
        uint32_t page;

        // Take one whole low away: it may fail to read, but must never give a wrong value
        make_reply(&a, word, 2000, 0, 8);
        make_reply(&b, ~word, 2000, 0, 8);
        const int low = 1 + 2 * (roll() % (hit->count / 2));
        if(low + 2 < hit->count) {
            memmove(&hit->event[low], &hit->event[low + 2], (hit->count - low - 2) * 2);
            hit->count -= 2;
            if(ht2_decode_page(&a, &b, &page) && page != word) wrong_missing++;
        }

        // Move one edge a long way. Some of these are new, valid words: two equal readings are for that
        make_reply(&a, word, 2000, 0, 8);
        make_reply(&b, ~word, 2000, 0, 8);
        hit->event[roll() % hit->count] += (roll() & 1 ? 1 : -1) * (40 + roll() % 90);
        if(ht2_decode_page(&a, &b, &page) && page != word) wrong_moved++;
    }
    printf("one mark missing             %d of %d read wrong\n", wrong_missing, tries);
    printf("one edge moved               %d of %d read wrong\n", wrong_moved, tries);
    CHECK(wrong_missing == 0, "%d wrong", wrong_missing);
    CHECK(wrong_moved < tries * 3 / 100, "%d wrong", wrong_moved);

    // Too many edges are never a reply, however many there are
    Ht2Reply good, inverted;
    make_reply(&good, 0x55555555, 2000, 0, 0);
    make_reply(&inverted, 0xAAAAAAAA, 2000, 0, 0);
    for(int noise = HT2_EVENTS_MAX + 1; noise < 2000; noise++) {
        Ht2Reply reply = {0};
        for(int i = 0; i < noise; i++)
            ht2_reply_add(&reply, 900 + i / 2, !(i & 1));
        for(int i = 0; i < good.count; i++)
            ht2_reply_add(&reply, good.event[i] & 0x7FFF, good.event[i] >> 15);
        uint32_t page;
        CHECK(!ht2_decode_page(&reply, &inverted, &page), "%d edges too many", noise);
    }
}

/** Edges at random times, over the time that a reply takes. */
static void make_noise(Ht2Reply* reply) {
    memset(reply, 0, sizeof(*reply));
    const int edges = 4 + 2 * (roll() % 16);
    int time = 2000;
    for(int i = 0; i < edges; i++) {
        ht2_reply_add(reply, i == edges - 1 ? 11600 : time, !(i & 1));
        time += roll() % (2 * 9600 / edges);
        if(time > 11590) time = 11590;
    }
}

static void test_noise(void) {
    const int tries = 200000;
    int decoded = 0;
    for(int i = 0; i < tries; i++) {
        Ht2Reply a, b;
        make_noise(&a);
        make_noise(&b);
        uint32_t page;
        decoded += ht2_decode_page(&a, &b, &page);
    }
    printf("noise                        %d of %d taken for a page\n", decoded, tries);
    // Now and then one is, which is why two readings have to agree
    CHECK(decoded <= 5, "noise is a page");
}

// ---- How a reading ends

/** A round as a fob would answer it. @param shown the pages it does not keep to itself */
static Hitag2Round make_round(const uint32_t* page, uint8_t shown) {
    Hitag2Round round = {0};
    for(int i = 0; i < PAXTON_PAGES; i++) {
        if(!(shown & 1U << i)) continue;
        make_reply(&round.reply[HT2_REPLY_PAGE(i)], page[i], 2000, 0, 8);
        make_reply(&round.reply[HT2_REPLY_INVERTED(i)], ~page[i], 2000, 0, 8);
    }
    return round;
}

static void run(Hitag2Session* session, const Hitag2Round* round, int rounds) {
    while(rounds--)
        hitag2_session_round(session, round);
}

static int rounds_until_end(const Hitag2Round* round, Hitag2Session* session) {
    *session = (Hitag2Session){0};
    for(int count = 1; count <= 600; count++) {
        hitag2_session_round(session, round);
        if(session->state != Hitag2Reading) return count;
    }
    return 0;
}

static bool is_sample(const Hitag2Session* session) {
    return session->state == Hitag2Done && !memcmp(&session->fob, &sample_fob, sizeof(sample_fob));
}

static void test_fob_endings(void) {
    const uint32_t* first = sample_fob.page;
    const Hitag2Round fob = make_round(first, 0xFF), nothing = {0};
    Hitag2Session session;

    CHECK(rounds_until_end(&fob, &session) == 2 && is_sample(&session), "fob");
    CHECK(session.pages == PAXTON_PAGES, "%u pages", session.pages);
    const Hitag2Session done = session;
    run(&session, &nothing, 5);
    CHECK(!memcmp(&session, &done, sizeof(done)), "changed after the end");

    // Page 1 is the password it took, page 2 is not worth waiting for, the others are
    static const int rounds_without[PAXTON_PAGES] = {[1] = 2, [2] = 8}; // 0: it never ends
    for(int hidden = 0; hidden < PAXTON_PAGES; hidden++) {
        const Hitag2Round part = make_round(first, 0xFF & ~(1U << hidden));
        const int rounds = rounds_until_end(&part, &session);
        CHECK(rounds == rounds_without[hidden], "without page %d: %d", hidden, rounds);
        CHECK(session.pages == PAXTON_PAGES - 1, "%u pages", session.pages);
        if(hidden == 1)
            CHECK(session.fob.known == 0xFF && session.fob.page[1] == PAXTON_PASSWORD, "page 1");
        if(hidden != 2) continue;
        CHECK(session.fob.known == 0xFB && !session.fob.page[2], "page 2");

        // Lifted while the reader still hopes for page 2: what it has is a whole fob
        for(int rounds = 2; rounds < 8; rounds++) {
            session = (Hitag2Session){0};
            run(&session, &part, rounds);
            run(&session, &nothing, 6);
            CHECK(session.state == Hitag2Done && session.fob.known == 0xFB, "lifted: lost");
        }
    }

    // A wrong page 1 makes the whole round worthless
    uint32_t bad[PAXTON_PAGES];
    memcpy(bad, first, sizeof(bad));
    bad[1] ^= 1U << 7;
    const Hitag2Round bad_password = make_round(bad, 0xFF);
    CHECK(!rounds_until_end(&bad_password, &session) && !session.fob.known, "wrong page 1");
    CHECK(!session.pages, "a signal from another kind of tag");

    // One reading is not enough, nor are two that differ. The next good one settles it.
    memcpy(bad, first, sizeof(bad));
    bad[5] ^= 1U << 7;
    const Hitag2Round misread = make_round(bad, 0xFF);
    session = (Hitag2Session){0};
    run(&session, &misread, 1);
    CHECK(!session.fob.known, "one reading");
    run(&session, &fob, 1);
    CHECK(session.fob.known == (0xFF & ~(1U << 5)), "two that differ: %02X", session.fob.known);
    run(&session, &fob, 1);
    CHECK(is_sample(&session), "a misread page is never read again");
}

static void test_two_fobs(void) {
    const uint32_t* first = sample_fob.page;
    uint32_t second[PAXTON_PAGES];
    for(int i = 0; i < PAXTON_PAGES; i++)
        second[i] = i == 1 || i == 3 ? first[i] : first[i] ^ 0x5A5A5A5A;
    const Hitag2Round nothing = {0};
    Hitag2Session session;

    // Pages without a UID could be anyone's
    const Hitag2Round uid_page = make_round(first, 0x01), no_uid = make_round(second, 0xF0);
    session = (Hitag2Session){0};
    run(&session, &uid_page, 2);
    run(&session, &no_uid, 5);
    CHECK(session.fob.known == 0x03, "pages without a UID, known %02X", session.fob.known);

    // Whatever is seen of either: the result is one of them, never a mix
    int swaps = 0;
    for(int i = 0; i < 3000; i++) {
        session = (Hitag2Session){0};
        for(int n = roll() % 6; n > 0; n--) {
            const Hitag2Round part = make_round(first, roll());
            run(&session, &part, 1);
        }
        if(roll() & 1) run(&session, &nothing, roll() % 10);
        for(int n = 0; n < 60 && session.state == Hitag2Reading; n++) {
            const Hitag2Round part = make_round(second, roll());
            run(&session, &part, 1);
        }
        if(session.state != Hitag2Done) continue;
        const uint32_t* whose = session.fob.page[0] == first[0] ? first : second;
        for(int p = 0; p < PAXTON_PAGES; p++) {
            if(session.fob.known & 1U << p)
                CHECK(session.fob.page[p] == whose[p], "two fobs mixed, page %d", p);
        }
        swaps += whose == second;
    }
    printf("two fobs                     %d swaps read, none mixed\n", swaps);
    CHECK(swaps > 1000, "only %d swaps read", swaps);

    // A fob that was taken away is forgotten, but not for a few bad rounds
    const Hitag2Round part = make_round(first, 0x0F);
    session = (Hitag2Session){0};
    run(&session, &part, 2);
    for(int i = 0; i < 3; i++) {
        run(&session, &nothing, 7);
        CHECK(session.fob.known == 0x0F && session.heard, "forgotten too early");
        run(&session, &part, 1);
    }
    run(&session, &nothing, 8);
    CHECK(session.fob.known == 0 && !session.heard, "still there");

    // A fob is there from its first page on, whichever that is
    session = (Hitag2Session){0};
    run(&session, &nothing, 5);
    CHECK(!session.heard, "a fob out of nothing");
    run(&session, &no_uid, 1);
    CHECK(session.heard && !session.fob.known, "a page without a UID is not heard");
}

/** An EM4100 tag sends all the time, over our replies as well. */
static Hitag2Round make_talker(void) {
    Hitag2Round round = {0};
    for(uint32_t at = 5; at < script.size; at += 64) {
        const Hitag2Edge edge = {
            .time_us = 5000 + at * HT2_T0_US, .position = at, .rise = at / 64 % 2};
        hitag2_script_sort(&script, &round, &edge);
    }
    return round;
}

static void test_other_tags(void) {
    const Hitag2Round talker = make_talker(), nothing = {0}, quiet = {.idle_edges = 5};
    Hitag2Session session;
    CHECK(
        rounds_until_end(&talker, &session) == 4 && session.state == Hitag2TalksFirst,
        "a tag that talks first");
    CHECK(!rounds_until_end(&quiet, &session), "noise is not a tag");
    CHECK(!rounds_until_end(&nothing, &session) && !session.pages, "nothing there");

    // Only rounds in a row count
    session = (Hitag2Session){0};
    for(int n = 0; n < 5; n++) {
        run(&session, &talker, 3);
        run(&session, &nothing, 1);
    }
    CHECK(session.state == Hitag2Reading, "not in a row");

    // One long pulse per reply, as a badly placed fob gives, is no signal and no tag
    Hitag2Round pulses = {0};
    for(int i = 0; i < HT2_REPLIES; i++)
        make_reply(&pulses.reply[i], ~0U, 2000, 0, 0);
    CHECK(!rounds_until_end(&pulses, &session) && !session.pages, "pulses taken for a signal");

    // A fob that gave a page is a Paxton fob, also when it slips
    const Hitag2Round part = make_round(sample_fob.page, 0x0F);
    session = (Hitag2Session){0};
    run(&session, &part, 2);
    run(&session, &talker, 7);
    CHECK(session.state == Hitag2Reading && session.fob.known == 0x0F, "forgotten too early");
    session = (Hitag2Session){0};
    run(&session, &part, 1); // also when the page came out only once
    run(&session, &talker, 7);
    CHECK(session.state == Hitag2Reading && session.heard, "one page is not proof enough");
    // but when another tag has taken its place, that one gets its verdict
    run(&session, &talker, 1);
    CHECK(session.state == Hitag2Reading && !session.heard, "a verdict from the old fob");
    run(&session, &talker, 4);
    CHECK(session.state == Hitag2TalksFirst, "the old fob hides the new tag");

    // Noise next to a fob does not count against the one that follows it
    Hitag2Round noisy = part;
    noisy.idle_edges = 9;
    session = (Hitag2Session){0};
    run(&session, &noisy, 10);
    uint32_t bad[PAXTON_PAGES];
    memcpy(bad, sample_fob.page, sizeof(bad));
    bad[0] ^= 1U << 7;
    Hitag2Round other = make_round(bad, 0x0F);
    other.idle_edges = 9;
    run(&session, &other, 3);
    CHECK(session.state == Hitag2Reading, "a fob called something else");
}

int main(void) {
    test_script();
    replay("test/recordings/fob1.rec", 11, true, 0);
    replay("test/recordings/fob1.rec", 11, true, 20);
    replay("test/recordings/fob2.rec", 11, true, 0);
    replay("test/recordings/nothing.rec", 0, false, 0);
    test_app_rounds();
    test_any_word();
    test_damage();
    test_noise();
    test_fob_endings();
    test_two_fobs();
    test_other_tags();
    printf("reading: %d failures\n", failures);
    return failures != 0;
}
