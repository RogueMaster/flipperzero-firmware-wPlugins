#include "study_asset.h"
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
static uint32_t hash(const char* b) {
    uint32_t h = 2166136261u;
    do {
        h = (h ^ (uint8_t)*b) * 16777619u;
    } while(*b++);
    return h;
}
int main(int argc, char** argv) {
    char a[STUDY_RECORD_CAP], b[STUDY_RECORD_CAP];
    if(argc > 1) {
        unsigned ordinal = (unsigned)(argv[1][0] - '0');
        strcpy(a, "dirty");
        strcpy(b, "dirty");
        assert(!study_asset_load(ordinal, false, false, a, b));
        assert(!a[0] && !b[0]);
        puts("PASS rejected corrupt/missing asset");
        return 0;
    }
    for(unsigned i = 0; i < STUDY_LESSONS; i++)
        for(unsigned pl = 0; pl < 2; pl++) {
            assert(study_asset_load(i, pl, false, a, b));
            printf("%u %u %u\n", (unsigned)strlen(a) + 1, hash(a), 0u);
            assert(study_asset_load(i, pl, true, a, b));
            printf("%u %u %u\n", (unsigned)strlen(b) + 1, hash(b), 1u);
            printf("%u %u %u\n", (unsigned)strlen(a) + 1, hash(a), 2u);
        }
    assert(!study_asset_load(STUDY_LESSONS, false, false, a, b));
    assert(!a[0] && !b[0]);
    return 0;
}
