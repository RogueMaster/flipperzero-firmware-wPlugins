#include "include/infrastructure/settings_storage.h"
#include <assert.h>
#include <string.h>

int main(void) {
    Settings s = settings_default();
    assert(s.lang == LangEn);
    assert(s.last_id == 0u);
    assert(s.last_id_valid == false);

    assert(settings_apply_kv(&s, "lang", "es") == true);
    assert(s.lang == LangEs);

    assert(settings_apply_kv(&s, "lang", "en") == true);
    assert(s.lang == LangEn);

    assert(settings_apply_kv(&s, "last_id", "1234") == true);
    assert(s.last_id == 1234u);
    assert(s.last_id_valid == true);

    /* Unknown keys / malformed values must leave prior state intact. */
    Settings before = s;
    assert(settings_apply_kv(&s, "future_key", "anything") == false);
    assert(memcmp(&s, &before, sizeof(s)) == 0);

    assert(settings_apply_kv(&s, "lang", "fr") == false);
    assert(s.lang == LangEn);
    assert(settings_apply_kv(&s, "last_id", "not-a-number") == false);
    assert(s.last_id == 1234u);

    char key[32];
    char value[64];
    assert(settings_split_line("lang=es", key, sizeof(key), value, sizeof(value)) == true);
    assert(strcmp(key, "lang") == 0 && strcmp(value, "es") == 0);

    assert(settings_split_line("# trivia v1", key, sizeof(key), value, sizeof(value)) == false);
    assert(settings_split_line("", key, sizeof(key), value, sizeof(value)) == false);
    assert(settings_split_line("   ", key, sizeof(key), value, sizeof(value)) == false);
    assert(settings_split_line("garbage", key, sizeof(key), value, sizeof(value)) == false);

    assert(settings_split_line("last_id=42\n", key, sizeof(key), value, sizeof(value)) == true);
    assert(strcmp(key, "last_id") == 0 && strcmp(value, "42") == 0);

    assert(settings_apply_kv(&s, "future_key", "7") == false);
    assert(s.last_id == 1234u);

    assert(settings_apply_kv(&s, "last_id", "4294967295") == true);
    assert(s.last_id == 0xFFFFFFFFu);
    assert(settings_apply_kv(&s, "last_id", "4294967296") == false);
    assert(s.last_id == 0xFFFFFFFFu);

    assert(settings_split_line("  lang  =  es  \n", key, sizeof(key), value, sizeof(value)));
    assert(strcmp(key, "lang") == 0 && strcmp(value, "es") == 0);

    /* The stored key and value must fit with their terminator, and not one byte less. */
    assert(settings_split_line("abc=x", key, 4u, value, sizeof(value)) == true);
    assert(settings_split_line("abcd=x", key, 4u, value, sizeof(value)) == false);
    assert(settings_split_line("a=xyz", key, sizeof(key), value, 4u) == true);
    assert(settings_split_line("a=xyzw", key, sizeof(key), value, 4u) == false);
    assert(settings_split_line("abcdefgh=x", key, 4u, value, sizeof(value)) == false);
    assert(settings_split_line("a=xyzwxyzw", key, sizeof(key), value, 4u) == false);

    /* Lines longer than the internal buffer are cut, still terminated. */
    char long_line[400] = "k=";
    memset(long_line + 2, 'v', sizeof(long_line) - 3u);
    long_line[sizeof(long_line) - 1u] = '\0';
    char long_value[300];
    assert(settings_split_line(long_line, key, sizeof(key), long_value, sizeof(long_value)));
    assert(strlen(long_value) == 157u);

    return 0;
}
