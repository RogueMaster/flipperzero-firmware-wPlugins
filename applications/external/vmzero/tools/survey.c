/*
 * Screen a whole game library for the failure modes that make a game
 * unplayable, rather than guessing from a handful of tries.
 *
 *   cc -O2 -I src -o build/survey tools/survey.c src/vmu_core.c
 *   build/survey vmu_pack/*.vms
 *
 * Per game, for N seconds of VMU time with no input, report:
 *   lit     pixels lit in the final frame (0 => blank screen)
 *   chg     how many times the picture changed (0 => frozen)
 *   exit    whether the game signalled BIOS exit
 *   icon    the icon/buzzer bits it left set
 *
 * A playable game should animate and keep its screen on. Blank or frozen
 * output with no exit suggests the emulator asked something of it that we do
 * not implement; an immediate exit suggests a load/format problem.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vmu_core.h"

#define W       48
#define H       32
#define SECONDS 6

static void snapshot(const VmuCore* core, unsigned char* out) {
    for(int y = 0; y < H; y++)
        for(int x = 0; x < W; x++)
            out[y * W + x] = (unsigned char)vmu_core_pixel(core, x, y);
}

int main(int argc, char** argv) {
    static unsigned char img[VMU_CORE_FLASH_BYTES];
    unsigned char a[W * H], b[W * H];
    const char* name;
    int bad = 0;

    if(argc < 2) {
        fprintf(stderr, "usage: %s GAME.vms ...\n", argv[0]);
        return 2;
    }

    printf("%-46s %5s %5s %5s %5s\n", "game", "lit", "chg", "exit", "icon");
    for(int i = 1; i < argc; i++) {
        FILE* file = fopen(argv[i], "rb");
        VmuCore* core;
        size_t n;
        int lit = 0, chg = 0;

        if(!file) {
            perror(argv[i]);
            continue;
        }
        n = fread(img, 1, sizeof img, file);
        fclose(file);

        /* A .vms is the game's own bytes at block 0; a .dci or a card image is
         * not, so skip anything that cannot be a 64 KiB-or-less VMS. */
        if(n == 0 || n > VMU_CORE_GAME_BYTES) {
            printf("%-46s  skipped (%zu bytes)\n", argv[i], n);
            continue;
        }

        core = vmu_core_create_sized(VMU_CORE_GAME_BYTES);
        if(!core) {
            puts("out of memory");
            return 1;
        }
        vmu_core_load_flash(core, img, n);
        vmu_core_reset(core);
        vmu_core_set_datetime(core, 2026, 3, 14, 12, 0, 0);

        snapshot(core, a);
        for(int f = 0; f < SECONDS * 60; f++) {
            vmu_core_set_buttons(core, 0);
            vmu_core_run(core, 16667);
            snapshot(core, b);
            if(memcmp(a, b, sizeof a) != 0) {
                chg++;
                memcpy(a, b, sizeof a);
            }
        }
        for(int p = 0; p < W * H; p++)
            lit += a[p];

        name = strrchr(argv[i], '/');
        name = name ? name + 1 : argv[i];
        printf(
            "%-46.46s %5d %5d %5d %5x\n",
            name,
            lit,
            chg,
            vmu_core_bios_exit(core),
            vmu_core_icons(core));

        // bios_exit is -1 when the game never asked to leave; only >= 0 is a signal.
        if(lit == 0 || chg == 0 || vmu_core_bios_exit(core) >= 0) bad++;
        vmu_core_destroy(core);
    }

    fprintf(stderr, "\n%d of %d look broken\n", bad, argc - 1);
    return 0;
}
