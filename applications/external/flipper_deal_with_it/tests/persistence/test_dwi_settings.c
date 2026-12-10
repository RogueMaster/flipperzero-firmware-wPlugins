#include "include/persistence/dwi_settings.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void assert_defaults(const DwiSettings* s) {
    assert(s->lang == DwiLangEn);
    assert(s->source == DwiSourceSoftware);
}

static void test_defaults_en_software(void) {
    DwiSettings s = {DwiLangEs, DwiSourceSubGhz};
    dwi_settings_default(&s);
    assert_defaults(&s);
}

static void test_exact_format(void) {
    DwiSettings s;
    dwi_settings_default(&s);
    char buf[64];
    size_t n = dwi_settings_write(&s, buf, sizeof buf);
    assert(n == strlen("version=1\nlang=en\nsource=software\n"));
    assert(strcmp(buf, "version=1\nlang=en\nsource=software\n") == 0);
}

static void test_roundtrip(void) {
    for(int l = DwiLangEn; l <= DwiLangEs; l++) {
        for(int src = DwiSourceSoftware; src <= DwiSourceSubGhz; src++) {
            DwiSettings in = {(DwiLang)l, (DwiSource)src}, out;
            char buf[64];
            assert(dwi_settings_write(&in, buf, sizeof buf) > 0);
            assert(dwi_settings_parse(buf, &out));
            assert(out.lang == in.lang && out.source == in.source);
        }
    }
}

static void test_write_cap_too_small(void) {
    DwiSettings s;
    dwi_settings_default(&s);
    char buf[64];
    size_t need = strlen("version=1\nlang=en\nsource=software\n");
    assert(dwi_settings_write(&s, buf, need) == 0);
    assert(buf[0] == '\0');
    assert(dwi_settings_write(&s, buf, need + 1) == need);
    assert(dwi_settings_write(&s, buf, 0) == 0);
}

static void test_any_order_crlf_no_final_newline(void) {
    DwiSettings s;
    assert(dwi_settings_parse("source=infrared\r\nlang=es\r\nversion=1", &s));
    assert(s.lang == DwiLangEs && s.source == DwiSourceInfrared);
}

static void test_unknown_keys_ignored(void) {
    DwiSettings s;
    assert(dwi_settings_parse("version=1\nfoo=bar\nlang=es\nsource=subghz\n", &s));
    assert(s.lang == DwiLangEs && s.source == DwiSourceSubGhz);
    assert(dwi_settings_parse(
        "versio2=9\nland=fr\nsorce=x\nversion=1\nlang=es\nsource=subghz\n", &s));
    assert(s.lang == DwiLangEs && s.source == DwiSourceSubGhz);
}

static void test_lines_without_equals_are_ignored(void) {
    DwiSettings s;
    assert(dwi_settings_parse("version=1\nlang=es\nsource=subghz\nlang\nsource\nversion\n", &s));
    assert(s.lang == DwiLangEs && s.source == DwiSourceSubGhz);
}

static void test_unknown_version_falls_back_to_defaults(void) {
    DwiSettings s = {DwiLangEs, DwiSourceSubGhz};
    assert(!dwi_settings_parse("version=2\nlang=es\nsource=infrared\n", &s));
    assert_defaults(&s);
}

static void test_missing_version_or_fields_fall_back(void) {
    const char* bad[] = {
        "lang=es\nsource=infrared\n",
        "version=1\nsource=infrared\n",
        "version=1\nlang=es\n",
        "version=1\nlang=fr\nsource=infrared\n",
        "version=1\nlang=es\nsource=laser\n",
        "version=1\nlang=\nsource=infrared\n",
    };
    for(size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        DwiSettings s = {DwiLangEs, DwiSourceSubGhz};
        assert(!dwi_settings_parse(bad[i], &s));
        assert_defaults(&s);
    }
}

static void test_garbage_falls_back(void) {
    const char* bad[] = {"", "\n\n", "hello", "=", "version", "version=\n", "\xff\xfe=\x01\n"};
    for(size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        DwiSettings s = {DwiLangEs, DwiSourceSubGhz};
        assert(!dwi_settings_parse(bad[i], &s));
        assert_defaults(&s);
    }
}

int main(void) {
    test_defaults_en_software();
    test_exact_format();
    test_roundtrip();
    test_write_cap_too_small();
    test_any_order_crlf_no_final_newline();
    test_unknown_keys_ignored();
    test_lines_without_equals_are_ignored();
    test_unknown_version_falls_back_to_defaults();
    test_missing_version_or_fields_fall_back();
    test_garbage_falls_back();
    puts("test_dwi_settings: ok");
    return 0;
}
