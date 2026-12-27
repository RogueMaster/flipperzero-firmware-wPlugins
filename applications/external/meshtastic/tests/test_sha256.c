// Host test for mt_sha256, against FIPS 180-4's examples and a long message.
// SPDX-License-Identifier: GPL-3.0-only
#include "../src/mt_sha256.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void is(const char* text, size_t len, const char* want) {
    uint8_t out[32];
    char hex[65];
    mt_sha256((const uint8_t*)text, len, out);
    for(int i = 0; i < 32; i++)
        snprintf(hex + i * 2, 3, "%02x", out[i]);
    if(strcmp(hex, want) != 0) {
        printf("sha256 of %zu bytes: %s\\n            want: %s\n", len, hex, want);
        assert(0);
    }
}

int main(void) {
    is("", 0, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    is("abc", 3, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const char* two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    is(two, strlen(two), "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    static char million[1000000];
    memset(million, 'a', sizeof(million));
    is(million,
       sizeof(million),
       "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    // 55, 56 and 64 bytes: the padding's edges
    static char a[64];
    memset(a, 'a', sizeof(a));
    is(a, 55, "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318");
    is(a, 56, "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a");
    is(a, 64, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");
    printf("test_sha256: ok\n");
    return 0;
}
