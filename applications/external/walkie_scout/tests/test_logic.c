/* Host-side checks for the parts that need no Flipper:
 *   gcc -Wall -Wextra -I.. test_logic.c ../channels.c ../tones.c -o test && ./test */
#include "channels.h"
#include "tones.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;
#define CHECK(condition)                                          \
    do {                                                          \
        if(!(condition)) {                                        \
            printf("FAILED line %d: %s\n", __LINE__, #condition); \
            failures++;                                           \
        }                                                         \
    } while(0)

static uint32_t play(ToneSequence* seq, int* steps) {
    bool level;
    uint32_t us, total = 0;
    tones_rewind(seq);
    for(*steps = 0; tones_next(seq, &level, &us); (*steps)++) {
        CHECK(us > 2 && us < 1000000);
        if(*steps == 0) CHECK(level); /* the radio driver drops a leading low level */
        total += us;
    }
    return total / 1000;
}

int main(void) {
    Channel list[CHANNELS_MAX];
    size_t count = channels_load_defaults(list, CHANNELS_MAX);
    CHECK(count == 19);
    int sendable = 0;
    for(size_t i = 0; i < count; i++) {
        CHECK(channel_can_send(list[i].hz) == (list[i].name[0] == 'S'));
        sendable += channel_can_send(list[i].hz);
    }
    CHECK(sendable == 4);
    CHECK(channels_load_defaults(list, 5) == 5);

    CHECK(!channel_can_send(0) && !channel_can_send(434040000) && !channel_can_send(434790000));
    CHECK(channel_can_send(434052500) && !channel_can_send(434052499));
    CHECK(channel_can_send(434777500) && !channel_can_send(434777501));
    CHECK(!channel_can_send(433920000) && !channel_can_send(462125000));

    Channel c;
    CHECK(
        channel_parse_line("MYCH,462.5625\n", &c) && c.hz == 462562500 && !strcmp(c.name, "MYCH"));
    CHECK(
        channel_parse_line("  A B , 446\r\n", &c) && c.hz == 446000000 && !strcmp(c.name, "A B"));
    CHECK(channel_parse_line("LONGNAME123,434.1", &c) && !strcmp(c.name, "LONGNAME"));
    CHECK(channel_parse_line("X,434.123456", &c) && c.hz == 434123456);
    const char* bad[] = {
        "",
        "\n",
        "# note",
        "NOCOMMA",
        ",434.1",
        "X,",
        "X,43.4",
        "X,4341",
        "X,434.1234567",
        "X,434.1abc",
        "X,-434",
        "X,434.1,5"};
    for(size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
        CHECK(!channel_parse_line(bad[i], &c));

    static ToneSequence seq;
    int steps;
    tones_build_beep(&seq);
    CHECK(tones_duration_ms(&seq) == 400 + 8 * 150 + 100);
    CHECK(abs((int)play(&seq, &steps) - (int)tones_duration_ms(&seq)) < 10);

    /* "PARIS" is 43 units plus the word gap, by definition. */
    CHECK(tones_build_morse(&seq, "PARIS", 20));
    CHECK(tones_duration_ms(&seq) == 400 + 43 * 60 + 100);
    CHECK(abs((int)play(&seq, &steps) - (int)tones_duration_ms(&seq)) < 40);
    CHECK(tones_build_morse(&seq, "paris paris", 20));
    CHECK(tones_duration_ms(&seq) == 400 + (43 * 2 + 7) * 60 + 100);
    CHECK(!tones_build_morse(&seq, "", 13) && !tones_build_morse(&seq, "  !@", 13));

    /* The longest text the screen accepts must never overflow the buffer. */
    CHECK(tones_build_morse(&seq, "000000000000000000000000", 10));
    printf(
        "longest text: %lu ms, %zu segments\n", (unsigned long)tones_duration_ms(&seq), seq.count);
    CHECK(tones_build_morse(&seq, "????????????????????????", 10));
    CHECK(!tones_build_morse(&seq, "????????????????????????????????????????????????????", 10));

    printf(failures ? "%d checks FAILED\n" : "all checks passed\n", failures);
    return failures != 0;
}
