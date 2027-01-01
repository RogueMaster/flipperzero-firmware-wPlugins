// Pocket Angler - hand-coded 14x14 gear-screen icons (loot gear card).
//
// Three-level ASCII art for draw_spr3(): '#' ink, '-' white detail, '.' clear.
// One row per line, 14 rows of exactly 14 columns; drawn at 2x inside the GEAR
// screen's framed preview tray (30x30 with the generated 1 px white outline).
// Indexed by LureId / BaitId so the focus card pairs an item with its art.
//
// Pure data header: included after game.h, no furi/storage.

#pragma once

#include "../game/game.h"

#define GEAR_ART_SIZE 14

// Empty-hook motif for the TRINKETS NONE row (no trinket worn).
static const char* const GEAR_EMPTY_HOOK_ART[GEAR_ART_SIZE] = {
    "....####......",
    "....#..#......",
    "....####......",
    ".....##.......",
    ".....##.......",
    ".....##.......",
    ".....##.......",
    ".....##.......",
    ".####.##......",
    ".#..#.##......",
    ".#...###......",
    ".#...##.......",
    "..##.##.......",
    "...###........",
};

// Lures, indexed by LureId: FLOAT (bobber), SPOON, JIG.
static const char* const GEAR_LURE_ART[LureCount][GEAR_ART_SIZE] = {
    // LureFloat - round bobber: antenna, glass ball with a centre band, stem.
    {
        "..............",
        "......##......",
        "......##......",
        "....######....",
        "...#------#...",
        "..#--------#..",
        "..#--------#..",
        "..#--####--#..",
        "..#--------#..",
        "..#--------#..",
        "...#------#...",
        "....######....",
        "......##......",
        "..............",
    },
    // LureSpoon - spoon lure: round bowl with a glint and a stem knob.
    {
        "..............",
        "....######....",
        "...#------#...",
        "..#-#------#..",
        "..#--------#..",
        "..#--------#..",
        "...#------#...",
        "....######....",
        "......##......",
        "......##......",
        "......##......",
        "......##......",
        ".....####.....",
        "..............",
    },
    // LureJig - ring-eyed jig head with a three-strand skirt.
    {
        "..............",
        ".....####.....",
        "....#----#....",
        "...#------#...",
        "...#--##--#...",
        "...#------#...",
        "....#----#....",
        ".....####.....",
        "....#.#.#.....",
        "....#.#.#.....",
        ".....#.#.#....",
        ".....#.#.#....",
        "......#.#.....",
        "..............",
    },
};

// Baits, indexed by BaitId: WORM, MAGGOT, MINNOW, CHEESE.
static const char* const GEAR_BAIT_ART[BaitCount][GEAR_ART_SIZE] = {
    // BaitWorm - earthworm curled into an S: thin outline, white body.
    {
        "..............",
        "..............",
        "......####....",
        ".....#----#...",
        "....#------#..",
        "....#------#..",
        ".....#--#--#..",
        ".......##--#..",
        "........#--#..",
        "........#--#..",
        ".......##--#..",
        "......#----#..",
        "......####....",
        "..............",
    },
    // BaitMaggot - segmented grub: upright oval with two dark bands.
    {
        "..............",
        "..............",
        ".....####.....",
        "....#----#....",
        "...#------#...",
        "...#--##--#...",
        "...#--##--#...",
        "...#------#...",
        "...#--##--#...",
        "...#--##--#...",
        "....#----#....",
        ".....####.....",
        "..............",
        "..............",
    },
    // BaitMinnow - small silver fish with a forked tail and an eye.
    {
        "..............",
        "..............",
        ".......####...",
        ".....#------#.",
        "....#--------#",
        "....#----#---#",
        "#####--------#",
        "..###--------#",
        "#####--------#",
        "....#--------#",
        "....#--------#",
        ".....#------#.",
        ".......####...",
        "..............",
    },
    // BaitCheese - wedge with holes over a rind base.
    {
        "..............",
        "..............",
        ".......####...",
        "......#----#..",
        ".....#--#---#.",
        "....#----#---#",
        "...#---------#",
        "..#---#------#",
        ".#############",
        ".#-----------#",
        "..#---------#.",
        "...#########..",
        "..............",
        "..............",
    },
};
