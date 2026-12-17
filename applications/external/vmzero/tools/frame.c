/*
 * Render N seconds of a game and print a hash of the picture.
 *
 * The point is comparing load paths: run a bare .VMS with a trimmed 64 KiB
 * card, run a 128 KiB card image of the same game, and the hash must match.
 *
 *   cc -O2 -I src -o build/frame tools/frame.c src/vmu_core.c
 *   build/frame GAME.vms 8            # trimmed (VMU_CORE_GAME_BYTES)
 *   build/frame CARD.bin 8 full       # full 128 KiB card image
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vmu_core.h"

int main(int argc, char** argv) {
    static unsigned char img[VMU_CORE_FLASH_BYTES];
    FILE* file;
    size_t n;
    VmuCore* core;
    long frames, i;
    unsigned long hash = 2166136261ul;

    if(argc < 3) {
        fprintf(stderr, "usage: %s GAME_OR_CARD SECONDS [full]\n", argv[0]);
        return 2;
    }
    if(!(file = fopen(argv[1], "rb"))) {
        perror(argv[1]);
        return 1;
    }
    n = fread(img, 1, sizeof img, file);
    fclose(file);

    core = (argc > 3 && !strcmp(argv[3], "full")) ? vmu_core_create() :
                                                    vmu_core_create_sized(VMU_CORE_GAME_BYTES);
    if(!core) {
        puts("out of memory");
        return 1;
    }
    vmu_core_load_flash(core, img, n);
    vmu_core_reset(core);
    vmu_core_set_datetime(core, 2026, 3, 14, 12, 0, 0);

    frames = (long)(atof(argv[2]) * 60);
    for(i = 0; i < frames; i++) {
        vmu_core_set_buttons(core, 0);
        vmu_core_run(core, 16667);
    }

    for(int y = 0; y < 32; y++)
        for(int x = 0; x < 48; x++)
            hash = (hash ^ (unsigned)(vmu_core_pixel(core, x, y) + 2)) * 16777619ul;
    printf(
        "%08lx icons %x screen %d exit %d\n",
        hash & 0xffffffffu,
        vmu_core_icons(core),
        vmu_core_screen_on(core),
        vmu_core_bios_exit(core));

    vmu_core_destroy(core);
    return 0;
}
