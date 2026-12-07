// Host test: gcc -Wall -Wextra ../flipper-apps/value-block-editor/vbe_keyparse.c test_vbe_keyparse.c -o t && ./t
#include "../vbe_keyparse.h"
#include <stdio.h>
#include <string.h>
static int fails, checks;
#define CHECK(c)                                        \
    do {                                                \
        checks++;                                       \
        if(!(c)) {                                      \
            fails++;                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c); \
        }                                               \
    } while(0)
int main(void) {
    uint8_t k[6];
    CHECK(vbe_keyparse_line("A0A1A2A3A4A5", k) && k[0] == 0xA0 && k[5] == 0xA5);
    CHECK(vbe_keyparse_line("a0a1a2a3a4a5", k) && k[1] == 0xA1);
    CHECK(vbe_keyparse_line("FFFFFFFFFFFF\r\n", k) && k[5] == 0xFF);
    CHECK(vbe_keyparse_line("D3F7D3F7D3F7 trailing text", k) && k[2] == 0xD3);
    CHECK(!vbe_keyparse_line("# comment AABBCCDDEEFF", k));
    CHECK(!vbe_keyparse_line("", k));
    CHECK(!vbe_keyparse_line("\n", k));
    CHECK(!vbe_keyparse_line("AABBCCDDEE", k)); // 10 chars
    CHECK(!vbe_keyparse_line("AABBCCDDEEFG", k)); // not hex
    CHECK(!vbe_keyparse_line(" AABBCCDDEEFF", k));
    memcpy(k, "\1\2\3\4\5\6", 6);
    CHECK(!vbe_keyparse_line("AABBCCDDEEZZ", k) && k[0] == 1); // untouched on failure
    printf("%d checks, %d failures\n", checks, fails);
    return fails != 0;
}
