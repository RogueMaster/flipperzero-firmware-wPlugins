/* Host-side tests for the settings.txt codec in src/app/settings.c. */

#include "../src/app/settings.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(const char* name, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if(!ok) failures++;
}

static void parse_str(const char* text, WmbusSettings* s) {
    wmbus_settings_defaults(s);
    wmbus_settings_parse(text, strlen(text), s);
}

static int same(const WmbusSettings* a, const WmbusSettings* b) {
    return a->mode == b->mode && a->freq_hz == b->freq_hz && a->logging == b->logging &&
           a->auto_decrypt == b->auto_decrypt && a->filter == b->filter && a->type == b->type &&
           a->sort == b->sort && a->module == b->module && a->show_brand == b->show_brand &&
           a->sound == b->sound && a->vibration == b->vibration && a->scan_led == b->scan_led &&
           a->history == b->history;
}

static void test_defaults(void) {
    WmbusSettings d, s;
    wmbus_settings_defaults(&d);
    check("defaults: mode CT", d.mode == WmbusModeCT);
    check("defaults: 868.95 MHz", d.freq_hz == 868950000u);
    check("defaults: logging off", !d.logging);
    check("defaults: auto decrypt on", d.auto_decrypt);
    check("defaults: filter All", d.filter == WmbusFilterAll);
    check("defaults: sort Signal", d.sort == WmbusSortRssi);
    check("defaults: module Auto", d.module == WmbusModuleAuto);
    check("defaults: sound, vibration and scan LED on", d.sound && d.vibration && d.scan_led);

    parse_str("", &s);
    check("empty file keeps defaults", same(&s, &d));
    wmbus_settings_defaults(&s);
    wmbus_settings_parse(NULL, 0, &s);
    check("NULL text keeps defaults", same(&s, &d));
}

static void test_round_trip(void) {
    char buf[256];
    int all = 1;
    for(int m = 0; m < WmbusMode_Count; m++)
        for(int f = 0; f < WmbusFilter_Count; f++)
            for(int so = 0; so < WmbusSort_Count; so++)
                for(int mo = 0; mo < WmbusModule_Count; mo++) {
                    WmbusSettings in, out;
                    wmbus_settings_defaults(&in);
                    in.mode = (WmbusMode)m;
                    in.freq_hz = wmbus_settings_freq_for_mode(in.mode);
                    in.filter = (WmbusFilter)f;
                    in.sort = (WmbusSort)so;
                    in.module = (WmbusModuleSetting)mo;
                    size_t n = wmbus_settings_format(&in, buf, sizeof(buf));
                    wmbus_settings_defaults(&out);
                    wmbus_settings_parse(buf, n, &out);
                    if(n == 0 || !same(&in, &out)) all = 0;
                }
    check("round trip of every value", all);
}

static void test_alert_toggles(void) {
    WmbusSettings in, out, d;
    char buf[256];
    wmbus_settings_defaults(&d);

    /* Every combination is stored, and each key changes only its own field. */
    int all = 1;
    for(int bits = 0; bits < 8; bits++) {
        in = d;
        in.sound = bits & 1;
        in.vibration = bits & 2;
        in.scan_led = bits & 4;
        size_t n = wmbus_settings_format(&in, buf, sizeof(buf));
        wmbus_settings_defaults(&out);
        wmbus_settings_parse(buf, n, &out);
        if(n == 0 || !same(&in, &out)) all = 0;
    }
    check("alerts: round trip of every combination", all);

    parse_str("sound=Off\n", &out);
    check("alerts: sound alone", !out.sound && out.vibration && out.scan_led);
    parse_str("vibration=off\n", &out);
    check("alerts: vibration alone", out.sound && !out.vibration && out.scan_led);
    parse_str("LED=OFF\n", &out);
    check("alerts: scan LED alone", out.sound && out.vibration && !out.scan_led);

    /* settings.txt as written before these keys existed. */
    parse_str(
        "# wM-Buster settings\nmode=S1\nfilter=All\nsort=ID\nmodule=Auto\ncolumn=Type\n", &out);
    check(
        "alerts: an older file leaves all on",
        out.mode == WmbusModeS1 && out.sound && out.vibration && out.scan_led);

    parse_str("sound=0\nvibration=\nled=Offf\n", &out);
    check("alerts: bad values are ignored", same(&out, &d));
}

static void test_history(void) {
    WmbusSettings in, out;
    char buf[256];
    wmbus_settings_defaults(&in);
    check("history: off by default", !in.history);
    in.history = true;
    size_t n = wmbus_settings_format(&in, buf, sizeof(buf));
    wmbus_settings_defaults(&out);
    wmbus_settings_parse(buf, n, &out);
    check("history: stored", n && out.history && same(&in, &out));
    parse_str("led=On\n", &out);
    check("history: an older file leaves it off", !out.history);
    parse_str("history=yes\n", &out);
    check("history: a bad value is ignored", !out.history);
}

static void test_type(void) {
    WmbusSettings in, out;
    char buf[256];
    wmbus_settings_defaults(&in);
    check("type: All by default", in.type == WmbusTypeAll);
    int all = 1;
    for(int t = 0; t < WmbusType_Count; t++) {
        in.type = (WmbusTypeFilter)t;
        size_t n = wmbus_settings_format(&in, buf, sizeof(buf));
        wmbus_settings_defaults(&out);
        wmbus_settings_parse(buf, n, &out);
        if(!n || !same(&in, &out)) all = 0;
    }
    check("type: round trip of every value", all);
    in.type = WmbusType_Count;
    check("type: out of range is not written", !wmbus_settings_format(&in, buf, sizeof(buf)));
    parse_str("filter=Top5\n", &out);
    check("type: an older file leaves All", out.type == WmbusTypeAll);
    parse_str("type=hca\ntype=Oil\n", &out);
    check("type: a bad value is ignored", out.type == WmbusTypeHca);
}

/* settings_file.c reads and writes through a 256-byte buffer. */
static void test_longest_file_fits(void) {
    char buf[256];
    WmbusSettings s;
    wmbus_settings_defaults(&s);
    s.filter = WmbusFilterTop10;
    s.type = WmbusTypeElectricity;
    s.sort = WmbusSortPackets;
    s.module = WmbusModuleExternal;
    s.show_brand = true;
    s.sound = s.vibration = s.scan_led = false;
    size_t n = wmbus_settings_format(&s, buf, sizeof(buf));
    check("longest file is under 150 bytes", n > 0 && n < 150);
}

static void test_logging_not_stored(void) {
    char buf[256];
    WmbusSettings in, out;
    wmbus_settings_defaults(&in);
    in.logging = true;
    size_t n = wmbus_settings_format(&in, buf, sizeof(buf));
    check("logging: no key written", n > 0 && strstr(buf, "log") == NULL);
    wmbus_settings_defaults(&out);
    wmbus_settings_parse(buf, n, &out);
    check("logging: starts off after reload", !out.logging);
    parse_str("logging=1\nlogging=On\n", &out);
    check("logging: a hand-written key is ignored", !out.logging);
}

static void test_freq(void) {
    WmbusSettings s;
    parse_str("mode=S1\n", &s);
    check("S1 -> 868.30 MHz", s.mode == WmbusModeS1 && s.freq_hz == 868300000u);
    parse_str("mode=T1\n", &s);
    check("T1 -> 868.95 MHz", s.mode == WmbusModeT1 && s.freq_hz == 868950000u);
    parse_str("mode=C1\nfreq_hz=868300000\n", &s);
    check("freq is derived, never read", s.freq_hz == 868950000u);
}

static void test_tolerant_parse(void) {
    WmbusSettings s, d;
    wmbus_settings_defaults(&d);

    parse_str("sort=Recent\n", &s);
    check(
        "missing keys keep defaults",
        s.sort == WmbusSortRecent && s.mode == d.mode && s.filter == d.filter &&
            s.module == d.module);

    parse_str("mode=X9\nfilter=Top7\nsort=4\nmodule=\nmode\n=CT\n", &s);
    check("bad values and lines are ignored", same(&s, &d));

    parse_str("mode=S1\nfilter=garbage\nsort=ID\n", &s);
    check(
        "one bad value keeps the others",
        s.mode == WmbusModeS1 && s.filter == WmbusFilterAll && s.sort == WmbusSortId);

    parse_str("filter=Mine\n", &s);
    check("filter Mine parses", s.filter == WmbusFilterMine);

    parse_str("column=Brand\n", &s);
    check("column Brand parses", s.show_brand);
    parse_str("column=brand\ncolumn=1\n", &s);
    check("bad column is ignored", s.show_brand);
    char buf[256];
    size_t n = wmbus_settings_format(&s, buf, sizeof(buf));
    wmbus_settings_defaults(&s);
    check("column defaults to Type", !s.show_brand);
    wmbus_settings_parse(buf, n, &s);
    check("column round trip", s.show_brand);

    parse_str("color=red\nmodule=External\n", &s);
    check("unknown keys are ignored", s.module == WmbusModuleExternal);

    parse_str("# comment\r\n  mode = s1 \r\n\r\nFILTER=top3\r\n#sort=ID\r\n", &s);
    check(
        "CRLF, spaces, comments, any case",
        s.mode == WmbusModeS1 && s.filter == WmbusFilterTop3 && s.sort == WmbusSortRssi);

    parse_str("mode=C1\nmode=T1\n", &s);
    check("last value wins", s.mode == WmbusModeT1);

    parse_str("mode=CT1\nsort=Packet\n", &s);
    check("prefixes are not matches", s.mode == WmbusModeCT && s.sort == WmbusSortRssi);

    const char partial[] = "mode=S1\nfilter=Top5\n";
    wmbus_settings_defaults(&s);
    wmbus_settings_parse(partial, 11, &s); /* "mode=S1\nfil" */
    check(
        "truncated read: complete lines apply",
        s.mode == WmbusModeS1 && s.filter == WmbusFilterAll);

    const char nul[] = "mode=S1\0filter=Top5\n";
    wmbus_settings_defaults(&s);
    wmbus_settings_parse(nul, sizeof(nul) - 1, &s);
    check("stops at a NUL byte", s.mode == WmbusModeS1 && s.filter == WmbusFilterAll);
}

static void test_format_limits(void) {
    char buf[256];
    WmbusSettings s;
    wmbus_settings_defaults(&s);
    check("buffer too small -> 0", wmbus_settings_format(&s, buf, 10) == 0 && buf[0] == 0);
    check("zero-size buffer -> 0", wmbus_settings_format(&s, buf, 0) == 0);
    s.mode = WmbusMode_Count;
    check("out-of-range value is not written", wmbus_settings_format(&s, buf, sizeof(buf)) == 0);
}

int main(void) {
    test_defaults();
    test_round_trip();
    test_alert_toggles();
    test_history();
    test_type();
    test_longest_file_fits();
    test_logging_not_stored();
    test_freq();
    test_tolerant_parse();
    test_format_limits();
    if(failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all settings tests passed\n");
    return 0;
}
