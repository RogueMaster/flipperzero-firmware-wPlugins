// Host test for mt_qr: links of the sizes Meshtastic makes fit the screen, and come out as
// QR codes (decoded back with the zbar library when it is installed; see run_tests.sh).
// SPDX-License-Identifier: GPL-3.0-only
#include "../src/mt_qr.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t qr[MT_QR_BUFFER_LEN], temp[MT_QR_BUFFER_LEN];

// A link of n characters past the address, of base64 letters.
static void link_of(char* out, const char* place, size_t n) {
    strcpy(out, place);
    size_t len = strlen(out);
    for(size_t i = 0; i < n; i++)
        out[len + i] = "ABCDEFGHabcdefgh0123456789-_"[i % 28];
    out[len + n] = '\0';
}

int main(int argc, char** argv) {
    char url[700];
    // a contact with its public key and short names: 73 bytes, 98 characters of base64
    link_of(url, "https://meshtastic.org/v/#", 98);
    int size = mt_qr_encode(url, qr, temp);
    printf("contact (%zu chars): %d modules\n", strlen(url), size);
    assert(size > 0 && size <= 41);
    // a contact at its largest (24-byte names): about 125 bytes, 167 characters
    link_of(url, "https://meshtastic.org/v/#", 167);
    size = mt_qr_encode(url, qr, temp);
    printf("largest contact (%zu chars): %d modules\n", strlen(url), size);
    assert(size > 0 && size + 2 <= 64);
    // the default channel and two more with 16-byte keys
    link_of(url, "https://meshtastic.org/e/#", 120);
    size = mt_qr_encode(url, qr, temp);
    printf("three channels (%zu chars): %d modules\n", strlen(url), size);
    assert(size > 0 && size + 2 <= 64);
    // a full set of eight channels is too much for one screen
    link_of(url, "https://meshtastic.org/e/#", 600);
    assert(mt_qr_encode(url, qr, temp) == 0);

    // write it out for a decoder to read back, as a PBM with a quiet zone
    if(argc > 1) {
        link_of(url, "https://meshtastic.org/v/#", 98);
        size = mt_qr_encode(url, qr, temp);
        FILE* f = fopen(argv[1], "w");
        int q = 4, scale = 4, w = (size + 2 * q) * scale;
        fprintf(f, "P1\n%d %d\n", w, w);
        for(int y = 0; y < w; y++) {
            for(int x = 0; x < w; x++) {
                int mx = x / scale - q, my = y / scale - q;
                bool dark = mx >= 0 && my >= 0 && mx < size && my < size &&
                            mt_qr_module(qr, mx, my);
                fputs(dark ? "1 " : "0 ", f);
            }
            fputc('\n', f);
        }
        fclose(f);
        printf("%s\n", url);
    }
    printf("test_qr: ok\n");
    return 0;
}
