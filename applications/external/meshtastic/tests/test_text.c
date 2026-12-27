// Host test for mt_text. Built by run_tests.sh.
// SPDX-License-Identifier: GPL-3.0-only
#include "../src/mt_text.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void ascii(const char* src, size_t size, const char* want) {
    char out[64];
    memset(out, 'x', sizeof(out));
    size_t n = mt_text_ascii(out, size, src);
    if(strcmp(out, want) != 0 || n != strlen(want)) {
        printf("mt_text_ascii(\"%s\", %zu) = \"%s\", want \"%s\"\n", src, size, out, want);
        assert(0);
    }
}

static void age(uint32_t now, uint32_t then, const char* want) {
    char out[8];
    mt_text_age(out, sizeof(out), now, then);
    if(strcmp(out, want) != 0) {
        printf("mt_text_age(%u, %u) = \"%s\", want \"%s\"\n", now, then, out, want);
        assert(0);
    }
}

// A lookup that knows three emoji: thumbs up = 5, red heart = 300, fire = 16383.
static int32_t lookup(void* context, uint32_t cp) {
    (void)context;
    return cp == 0x1F44D ? 5 : cp == 0x2764 ? 300 : cp == 0x1F525 ? 16383 : -1;
}

static void emoji(const char* src, size_t size, const char* want) {
    char out[64];
    memset(out, 'x', sizeof(out));
    size_t n = mt_text_emoji(out, size, src, lookup, NULL);
    if(strcmp(out, want) != 0 || n != strlen(want)) {
        printf("mt_text_emoji(\"%s\", %zu) gave %zu bytes\n", src, size, n);
        assert(0);
    }
}

#define E_THUMB "\x80\x85" // 5
#define E_HEART "\x82\xAC" // 300
#define E_FIRE  "\xFF\xFF" // 16383

static void emoji_tests(void) {
    uint16_t index = 0;
    emoji("plain text", 64, "plain text");
    emoji("ok \xF0\x9F\x91\x8D", 64, "ok " E_THUMB);
    emoji("\xF0\x9F\x91\x8D\xF0\x9F\x91\x8D!", 64, E_THUMB E_THUMB "!");
    emoji("love \xE2\x9D\xA4\xEF\xB8\x8F it", 64, "love " E_HEART " it"); // with VS16
    emoji("\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD", 64, E_THUMB); // a skin tone goes
    emoji("\xF0\x9F\x94\xA5", 64, E_FIRE);
    emoji("a \xF0\x9F\xA6\x84 b", 64, "a b"); // one the lookup has no picture for
    emoji("caf\xC3\xA9 \xE4\xB8\xAD", 64, "caf"); // other scripts go, as before
    emoji("\xFF\xFEhi\xF0\x9F", 64, "hi"); // not UTF-8 at all, and a cut-off tail
    emoji("\xF0\x9F\x91\x8D", 3, E_THUMB); // just fits
    emoji("\xF0\x9F\x91\x8D", 2, ""); // never half a pair
    emoji("ab\xF0\x9F\x91\x8D", 4, "ab");
    emoji("  \xF0\x9F\x91\x8D  ", 64, E_THUMB);

    assert(mt_text_emoji_at(E_HEART, &index) && index == 300);
    assert(mt_text_emoji_at(E_FIRE, &index) && index == 16383);
    assert(!mt_text_emoji_at("a" E_HEART, &index));
    assert(mt_text_has_emoji("ok " E_THUMB, 5) && !mt_text_has_emoji("ok " E_THUMB, 3));
    assert(!mt_text_has_emoji("plain", 5));

    // in place: the result never runs ahead of what is read
    char buf[32] = "go \xF0\x9F\x94\xA5\xF0\x9F\x91\x8D now";
    assert(mt_text_emoji(buf, sizeof(buf), buf, lookup, NULL) == 11);
    assert(strcmp(buf, "go " E_FIRE E_THUMB " now") == 0);
    // lists still split: a pair's bytes are never the separator
    assert(mt_text_list_count("Hi|" E_THUMB "|Bye", '|') == 3);

    char utf8[5] = {0};
    assert(mt_text_utf8_put(utf8, 0x1F44D) == 4 && memcmp(utf8, "\xF0\x9F\x91\x8D", 4) == 0);
    assert(mt_text_utf8_put(utf8, 0x2764) == 3 && memcmp(utf8, "\xE2\x9D\xA4", 3) == 0);
    assert(mt_text_utf8_put(utf8, 0xA9) == 2 && memcmp(utf8, "\xC2\xA9", 2) == 0);
}

static void templates(void) {
    char out[64];
    MtTextTemplateValues v = {"14:05", "87%", "-7.5dB", "41"};
    mt_text_template(out, sizeof(out), "at {time}, bat {battery}, {snr}, {nodes} up", &v);
    assert(strcmp(out, "at 14:05, bat 87%, -7.5dB, 41 up") == 0);
    mt_text_template(out, sizeof(out), "{time}{time} {x} {battery", &v);
    assert(strcmp(out, "14:0514:05 {x} {battery") == 0); // others are let be
    MtTextTemplateValues none = {NULL, "", NULL, NULL};
    mt_text_template(out, sizeof(out), "bat {battery} snr {snr}", &none);
    assert(strcmp(out, "bat ? snr ?") == 0);
    assert(mt_text_template(out, 8, "bat {battery}!", &v) == 7 && strcmp(out, "bat 87%") == 0);
    assert(mt_text_template(out, sizeof(out), "plain", &v) == 5);
}

int main(void) {
    templates();
    emoji_tests();
    ascii("Base Camp", 40, "Base Camp");
    ascii("\xF0\x9F\x8F\x95", 5, ""); // an emoji short name: nothing the font can draw
    ascii("\xF0\x9F\x8F\x95 Camp \xF0\x9F\x94\xA5 7", 40, "Camp 7"); // no gap left behind
    ascii("  a   b  ", 40, "a b");
    ascii("Caf\xC3\xA9", 40, "Caf");
    ascii("tab\there", 40, "tabhere");
    ascii("truncated", 5, "trun"); // room for 4 and the NUL
    ascii("ab cd", 4, "ab"); // the cut must not leave a trailing space
    ascii("", 40, "");
    ascii("x", 1, "");

    const uint32_t t = 1800000000u;
    age(t, 0, "-");
    age(t, t, "now");
    age(t, t + 500, "now"); // the radio's clock ahead of ours
    age(t, t - 59, "now");
    age(t, t - 60, "1m");
    age(t, t - 3599, "59m");
    age(t, t - 3600, "1h");
    age(t, t - 47 * 3600, "47h");
    age(t, t - 48 * 3600, "2d");
    age(t, t - 400u * 86400u, "400d");

    // canned messages, as the radio hands them over
    char item[8];
    assert(mt_text_list_count("Hi|Bye|Yes|No|Ok", '|') == 5);
    assert(
        mt_text_list_item("Hi|Bye|Yes|No|Ok", '|', 0, item, sizeof(item)) && !strcmp(item, "Hi"));
    assert(
        mt_text_list_item("Hi|Bye|Yes|No|Ok", '|', 4, item, sizeof(item)) && !strcmp(item, "Ok"));
    assert(!mt_text_list_item("Hi|Bye|Yes|No|Ok", '|', 5, item, sizeof(item)));
    assert(mt_text_list_count("", '|') == 0);
    assert(mt_text_list_count("|", '|') == 0);
    assert(mt_text_list_count("|a||b|", '|') == 2); // empty items do not count
    assert(mt_text_list_item("|a||b|", '|', 1, item, sizeof(item)) && !strcmp(item, "b"));
    assert(mt_text_list_count("one", '|') == 1);
    assert(mt_text_list_item("On my way home|x", '|', 0, item, sizeof(item)));
    assert(!strcmp(item, "On my w")); // cut to fit

    // numbers with decimals, without printf's doubles
    char f[16];
    mt_text_fixed(f, sizeof(f), 3.46f, 1, false);
    assert(!strcmp(f, "3.5"));
    mt_text_fixed(f, sizeof(f), -0.04f, 1, false);
    assert(!strcmp(f, "0.0")); // no "-0.0"
    mt_text_fixed(f, sizeof(f), -7.25f, 2, false);
    assert(!strcmp(f, "-7.25"));
    mt_text_fixed(f, sizeof(f), 4.0f, 2, false);
    assert(!strcmp(f, "4.00"));
    mt_text_fixed(f, sizeof(f), 1013.4f, 0, false);
    assert(!strcmp(f, "1013"));
    mt_text_fixed(f, sizeof(f), 2.5f, 1, true);
    assert(!strcmp(f, "+2.5"));
    mt_text_fixed(f, sizeof(f), -2.5f, 1, true);
    assert(!strcmp(f, "-2.5"));
    mt_text_fixed(f, sizeof(f), 0.05f, 1, false);
    assert(!strcmp(f, "0.1"));

    // a Detection Sensor's state report is not an alert
    assert(mt_text_is_sensor_state((const uint8_t*)"Gate state: 0", 13));
    assert(mt_text_is_sensor_state((const uint8_t*)"Back door state: 1", 18));
    assert(mt_text_is_sensor_state((const uint8_t*)"Gate state: -1", 14));
    assert(!mt_text_is_sensor_state((const uint8_t*)"Gate detected", 13));
    assert(!mt_text_is_sensor_state((const uint8_t*)"Gate detected\a", 14));
    assert(!mt_text_is_sensor_state((const uint8_t*)"state: 1", 8));
    assert(!mt_text_is_sensor_state((const uint8_t*)"Gate state: ", 12));
    assert(!mt_text_is_sensor_state((const uint8_t*)"Gate status: 1", 14));

    printf("test_text: ok\n");
    return 0;
}
