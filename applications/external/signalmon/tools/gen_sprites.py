#!/usr/bin/env python3
"""Generate 24 cute, crisp, high-readability original 24x24 monochrome Signalmon
pixel sprites, 12x12 mini icons, filled silhouettes, and the 10x10 Flipper menu icon.

Design rules for 128x64 Flipper Zero LCD:
  - Strong, clean outer silhouette
  - Cute, expressive eyes/face
  - Minimal interior pixel clutter (NO noisy cage/grid lines!)
  - Instant recognition at both 24x24 and 12x12
"""
import os
import struct
import zlib

SPRITE_GRIDS = {
    # ===================== NFC POOL (Magical & Digital) =====================
    "Taglet": [  # Cute round buddy with a notched NFC tag ear
        "........................",
        "........................",
        "....######..............",
        "...#..##..#.............",
        "...#......#.............",
        "....######..#####.......",
        ".....#..####.....##.....",
        ".....###...........#....",
        "....#...............#...",
        "...#...##.......##...#..",
        "...#...##.......##...#..",
        "...#.................#..",
        "...#........###......#..",
        "...#.........#.......#..",
        "....#...............#...",
        ".....##...........##....",
        ".......###########......",
        ".......#..#...#..#......",
        ".......#..#...#..#......",
        "......#####...#####.....",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Pixbit": [  # Happy bouncy pixel slime with shiny cheek dots
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........########........",
        "......##........##......",
        ".....#..#.........#.....",
        "....#..#...........#....",
        "...#................#...",
        "...#...##......##...#...",
        "...#...##......##...#...",
        "...#................#...",
        "..#...#...####...#...#..",
        "..#..................#..",
        "...#................#...",
        "....##............##....",
        "......############......",
        "........##.##.##........",
        ".......#..#..#..#.......",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Tapling": [  # Cute lop-eared rune bunny with big ears & smile
        "........................",
        ".....###........###.....",
        "....#...#......#...#....",
        "....#...#......#...#....",
        "....#.#.#......#.#.#....",
        ".....#..#......#..#.....",
        ".....####.####.####.....",
        "....#..............#....",
        "...#...##......##...#...",
        "...#...##......##...#...",
        "...#.......##.......#...",
        "...#.....#.##.#.....#...",
        "....#.....####.....#....",
        ".....##..........##.....",
        "......#..#....#..#......",
        ".....#.#..####..#.#.....",
        ".....##...#..#...##.....",
        ".......#........#.......",
        ".......####..####.......",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Phasely": [  # Unmistakable cute floating ghost with wavy hem & signal arc!
        "........................",
        "..........####..........",
        "........##....##........",
        ".......#........#.......",
        "......#..........#......",
        ".....#............#.....",
        ".....#...##..##...#.....",
        "....#....##..##....#....",
        "....#..............#....",
        "....#.....####.....#....",
        "...##....#....#....##...",
        "..#..#............#..#..",
        "..#...#..........#...#..",
        "...###............###...",
        "....#..............#....",
        "....#..............#....",
        "....#..............#....",
        "....#...##....##...#....",
        "....#..#..#..#..#..#....",
        ".....##....##....##.....",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Runehex": [  # Cute floating diamond lantern with glowing eyes
        "........................",
        "...........##...........",
        "..........#..#..........",
        "........##....##........",
        ".......#...##...#.......",
        ".....##..........##.....",
        "....#..............#....",
        "...#................#...",
        "..#...##........##...#..",
        "..#...##........##...#..",
        ".#....................#.",
        ".#........####........#.",
        "..#..................#..",
        "..#..................#..",
        "...#................#...",
        "....#..............#....",
        ".....##..........##.....",
        ".......#...##...#.......",
        "........##....##........",
        "..........#..#..........",
        "...........##...........",
        "........................",
        "........................",
        "........................",
    ],
    "Nexcrown": [  # Royal crowned digital star-wisp
        "........................",
        "....##.....##.....##....",
        "....#.#...#..#...#.#....",
        "....#..###....###..#....",
        "....#..............#....",
        "....################....",
        ".....#..##.##.##..#.....",
        "......#..........#......",
        ".....#...##..##...#.....",
        "....#....##..##....#....",
        "....#..............#....",
        "...#......####......#...",
        "...#................#...",
        "....#..............#....",
        ".....#............#.....",
        "......#...#..#...#......",
        ".......#.#.##.#.#.......",
        "........##....##........",
        ".........#.##.#.........",
        "..........####..........",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    # ===================== RFID POOL (Mechanical & Armored) =====================
    "Boltle": [  # Cute tiny turtle with clean domed shell & stubby legs
        "........................",
        "........................",
        "........................",
        "........................",
        ".........######.........",
        ".......##......##.......",
        "......#...#..#...#......",
        ".....#............#.....",
        "....#....######....#....",
        "....#..............#....",
        "...#................#...",
        "..#####..........#####..",
        ".#..#..#........#.....#.",
        ".#..#..#........#..##.#.",
        ".#.....#........#..##.#.",
        "..#####..........#####..",
        "....#..#..####..#..#....",
        "....####..#..#..####....",
        "...#####..####..#####...",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Coglet": [  # Cute smiling gear-buddy with chunky teeth & eyes
        "........................",
        "..........####..........",
        "..........#..#..........",
        ".....##..##..##..##.....",
        "....#..##......##..#....",
        ".....##..........##.....",
        "....#..............#....",
        "..###..##......##..###..",
        "..#.#..##......##..#.#..",
        "..###..............###..",
        "....#.....####.....#....",
        "....#..............#....",
        ".....##..........##.....",
        "....#..##......##..#....",
        ".....##..##..##..##.....",
        "..........#..#..........",
        "..........####..........",
        ".......###....###.......",
        "......#####..#####......",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Clankit": [  # Cute armored beetle with stubby horns
        "........................",
        "......##........##......",
        ".....#..#......#..#.....",
        "......##..####..##......",
        ".......###....###.......",
        "......#..........#......",
        ".....#...##..##...#.....",
        ".....#...##..##...#.....",
        "....#..............#....",
        "....################....",
        "...#................#...",
        "...#.......##.......#...",
        "..##.......##.......##..",
        "...#................#...",
        "....#..............#....",
        ".....##..........##.....",
        "......#..######..#......",
        ".....####......####.....",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Guardix": [  # Cute chunky robot with big visor eyes
        "........................",
        "..........####..........",
        "..........#..#..........",
        "......############......",
        ".....#............#.....",
        ".....#.##########.#.....",
        ".....#.#.##..##.#.#.....",
        ".....#.#.##..##.#.#.....",
        ".....#.##########.#.....",
        ".....#............#.....",
        "....###..######..###....",
        "...#..#.#......#.#..#...",
        "...#..#.#..##..#.#..#...",
        "...#..#.#......#.#..#...",
        "...###...######...###...",
        "......#...#..#...#......",
        "......#####..#####......",
        "......#...#..#...#......",
        ".....#####....#####.....",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Relicron": [  # Cute ancient bot with antenna & heart screen
        "........................",
        "...........##...........",
        "...........##...........",
        ".......##########.......",
        "......#..........#......",
        ".....#...##..##...#.....",
        ".....#...##..##...#.....",
        ".....#............#.....",
        ".....#....####....#.....",
        "......############......",
        "....###....##....###....",
        "...#..#..#....#..#..#...",
        "...#..#.#..##..#.#..#...",
        "...#..#..#....#..#..#...",
        "...###....####....###...",
        "......#...#..#...#......",
        "......####....####......",
        "......#..#....#..#......",
        ".....#####....#####.....",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Aegitron": [  # Winged clockwork guardian with clean wings
        "........................",
        "..##......####......##..",
        ".#..#....#....#....#..#.",
        "#...#...#..##..#...#...#",
        "#....###...##...###....#",
        ".#...#..#..##..#..#...#.",
        ".#...#...#.##.#...#...#.",
        "..###....######....###..",
        "....#...##.##.##...#....",
        ".....#..##.##.##..#.....",
        "......#..........#......",
        "......#...####...#......",
        ".....#.#........#.#.....",
        ".....#..#..##..#..#.....",
        "......#..######..#......",
        ".......#...##...#.......",
        ".......####..####.......",
        ".......#..#..#..#.......",
        "......#####..#####......",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    # ===================== INFRARED POOL (Light, Flame & Energy) =====================
    "Flickit": [  # Adorable cheerful firefly with wings & bright tail
        "........................",
        "......####....####......",
        ".....#....#..#....#.....",
        ".....#.....##.....#.....",
        "......####.##.####......",
        "........###..###........",
        ".......#........#.......",
        "......#..##..##..#......",
        "......#..##..##..#......",
        "......#..........#......",
        ".......#..####..#.......",
        "......#.##....##.#......",
        ".....#.#........#.#.....",
        ".....#.#..####..#.#.....",
        "......#..#.##.#..#......",
        ".......#..####..#.......",
        "........#......#........",
        ".........######.........",
        "..........####..........",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Beamie": [  # Cute prism buddy with big eyes & smile
        "........................",
        "...........##...........",
        "..........#..#..........",
        ".........#....#.........",
        "........#......#........",
        ".......#........#.......",
        "......#...#..#...#......",
        ".....#...##..##...#.....",
        "....#....##..##....#....",
        "...#................#...",
        "..#.......####.......#..",
        "..#..................#..",
        "...##..............##...",
        ".....##############.....",
        ".......#..#..#..#.......",
        "......#...#..#...#......",
        "......####....####......",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Emberip": [  # Cute bouncy flame sprite with happy face
        "........................",
        "...........##...........",
        "..........###...........",
        ".........#...#..........",
        "........#.....#.........",
        ".......#.......##.......",
        "......#.........#.#.....",
        ".....#..##...##..#.#....",
        ".....#..##...##...#.#...",
        "....#..............#.#..",
        "....#.....####.....#.#..",
        "....#....#....#....#.#..",
        ".....#....####....#.#...",
        "......##........##.#....",
        "........########..#.....",
        ".......#..#..#..#.......",
        "......####....####......",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Glowtail": [  # Cute sleek fox with a big fluffy glowing tail
        "........................",
        "....##....##............",
        "...#..#..#..#...........",
        "...#...##...#......##...",
        "....#......#......#..#..",
        "...#........#....#....#.",
        "...#.##..##.#...#......#",
        "...#.##..##.#...#......#",
        "....#..##..#...#...##.#.",
        ".....######....#..#..#..",
        "....#......#..#..#..#...",
        "...#........#.#..#.#....",
        "...#........##..###.....",
        "....#.#..#.#...##.......",
        ".....######..##.........",
        "......#..#..#...........",
        ".....#####..##..........",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Prismor": [  # Cute luminous moth with clean wide wings
        "........................",
        ".........##..##.........",
        "........#..##..#........",
        "..#####..######..#####..",
        ".#.....##......##.....#.",
        "#...#..#..#..#..#..#...#",
        "#..#.#.#.##..##.#.#.#..#",
        "#...#..#.##..##.#..#...#",
        ".#.....#........#.....#.",
        "..#####.#..##..#.#####..",
        "...#...#..####..#...#...",
        "....#.#..#....#..#.#....",
        ".....#....####....#.....",
        "......##...##...##......",
        "........##.##.##........",
        "..........####..........",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Luxdrake": [  # Cute mini star-dragon with clean wings & horns
        "........................",
        "..##......####......##..",
        ".#..#....#....#....#..#.",
        "#....#..#..##..#..#....#",
        "#.....##........##.....#",
        ".#...#...##..##...#...#.",
        ".#...#...##..##...#...#.",
        "..###.#..........#.###..",
        "....#.#...####...#.#....",
        ".....#.#........#.#.....",
        "......#..######..#......",
        "......#..........#......",
        ".....#.#........#.#.....",
        ".....#..#..##..#..#.....",
        "......###..##..###......",
        ".......#...##...#.......",
        "........###..###........",
        "..........####..........",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    # ===================== SUB-GHZ POOL (Radio, Wind & Space) =====================
    "Wavlet": [  # Cute round puff with a curly wave-shaped tail
        "........................",
        "........................",
        "........................",
        "........########........",
        "......##........##......",
        ".....#............#.....",
        "....#...##....##...#....",
        "....#...##....##...#....",
        "...#................#...",
        "...#......####......#...",
        "...#................#...",
        "....#..............#..#.",
        ".....#............#..#.#",
        "......##........##.##..#",
        "........########..#...#.",
        ".......#..#..#..##...#..",
        "......####....###...#...",
        ".................###....",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Breezo": [  # Happy swirling cloud-wind buddy
        "........................",
        "........................",
        "........########........",
        "......##........##......",
        ".....#............#.....",
        "....#...##....##...#....",
        "....#...##....##...#....",
        "...#................#...",
        "...#......####......#...",
        "...#................#...",
        "....##............##....",
        "......##..####..##...#..",
        "..###...##....#...##.#..",
        ".#...###......#..#..##..",
        "..###.....####..##..#...",
        "...........##....###....",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Antennibird": [  # Adorable chubby bird with a bobbing antenna crest
        "........................",
        "...........##...........",
        "...........##...........",
        "...........#............",
        ".........######.........",
        ".......##......##.......",
        "......#..##..##..#......",
        "......#..##..##..###....",
        ".....#..............#...",
        ".....#...####...####....",
        "....#...#....#..#.......",
        "...#.#...####...#.......",
        "...#..#........#........",
        "....#.#........#........",
        ".....#.##....##.........",
        "......##########........",
        "........#....#..........",
        ".......###..###.........",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Echokite": [  # Cute smiling kite-glider riding radio waves
        "........................",
        "...........##...........",
        "..........#..#..........",
        "........##....##........",
        "......##........##......",
        "....##...##..##...##....",
        "..##.....##..##.....##..",
        ".#....................#.",
        "..##......####......##..",
        "....##............##....",
        "......##........##......",
        "........##....##........",
        "..........#..#..........",
        "...........##...........",
        "..........#..#..........",
        "...........##...........",
        "............#...........",
        "...........#............",
        "............#...........",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Orbiton": [  # Cute ringed mini-planet with sweet face & moon
        "........................",
        "..................##....",
        "..........####...#..#...",
        "........##....##..##....",
        ".......#........#.#.....",
        "......#..##..##..#......",
        ".....#...##..##...#.....",
        "....#..............#....",
        "..##.....######.....##..",
        ".#..#..............#..#.",
        ".#...##..........##...#.",
        "..##...##########...##..",
        "....###..........###....",
        "......#..........#......",
        ".......#........#.......",
        "........##....##........",
        "..........####..........",
        "...##...................",
        "..#..#..................",
        "...##...................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
    "Novawave": [  # Cute chubby cosmic whale with spout & tail fin
        "........................",
        "........#..##..#........",
        ".........##..##.........",
        "......##########........",
        "....##..........##......",
        "...#..............#.....",
        "..#...##......##...#..#.",
        "..#...##......##...#.#.#",
        "..#................###..",
        "..#......####......#.#..",
        "...#..............#..#..",
        "....##..........###.#...",
        "......##########..###...",
        ".......#..#..#..#.......",
        "......####....####......",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    ],
}

ORDER = [
    # cat 0
    "Taglet",
    "Pixbit",
    "Tapling",
    "Phasely",
    "Runehex",
    "Nexcrown",
    "Tapbit",
    "Tagpup",
    "Runelet",
    "Pixling",
    "Chiplet",
    "Codecub",
    "Wavimp",
    "Signalix",
    "Dataimp",
    "Hexipup",
    "Nexbit",
    "Phantomag",
    "Runebun",
    "Tagfox",
    "Pixowl",
    "Chipcharm",
    "Novabit",
    "Glyphlet",
    "Echohex",
    "Pixelynx",
    "Tagmole",
    "Runeimp",
    "Datadroplet",
    "Hexhaven",
    "Nexsprite",
    "Phaseling",
    "Runelisk",
    "Taglynx",
    "Pixsprite",
    "Chipbun",
    "Codefoxy",
    "Waveimp",
    "Signalynx",
    "Datafox",
    "Hexowl",
    "Nexling",
    "Phantipup",
    "Runemole",
    "Taglynxx",
    "Pixcub",
    "Chipsprite",
    "Codeimp",
    "Wavebun",
    "Signalfox",
    "Dataowl",
    "Hexsprite",
    "Neximp",
    "Phantlynx",
    "Runefown",
    "Tagsprite",
    "Pixmole",
    "Chipowl",
    "Codelynx",
    "Wavecub",
    # cat 1
    "Boltle",
    "Coglet",
    "Clankit",
    "Guardix",
    "Relicron",
    "Aegitron",
    "Gearlet",
    "Boltpup",
    "Platebit",
    "Rivetling",
    "Crankcub",
    "Axlet",
    "Sprocket",
    "Cogimp",
    "Turbodrop",
    "Hingelet",
    "Drillit",
    "Latchling",
    "Pistonpup",
    "Axlefox",
    "Rivetmole",
    "Gearfox",
    "Boltdrop",
    "Plateimp",
    "Crankbun",
    "Axleowl",
    "Sprocklynx",
    "Cogcub",
    "Turbopup",
    "Hingeling",
    "Drillimp",
    "Latchfox",
    "Pistonmole",
    "Axleimp",
    "Rivetfox",
    "Gearowl",
    "Boltsprite",
    "Platelisk",
    "Cranklynx",
    "Axlesprite",
    "Sprocketimp",
    "Cogmole",
    "Turbofox",
    "Hingeowl",
    "Drillbun",
    "Latchsprite",
    "Pistonlynx",
    "Axlecub",
    "Rivetbun",
    "Gearlynx",
    "Boltowl",
    "Platesprite",
    "Crankimp",
    "Axlelynx",
    "Sprocketcub",
    "Cogbun",
    "Turbolynx",
    "Hingecub",
    "Drillowl",
    "Latchlynx",
    # cat 2
    "Flickit",
    "Beamie",
    "Emberip",
    "Glowtail",
    "Prismor",
    "Luxdrake",
    "Flarelet",
    "Beampup",
    "Prismimp",
    "Solarbit",
    "Glintcub",
    "Emberlet",
    "Lumenpup",
    "Rayling",
    "Sparkimp",
    "Torchlet",
    "Glowpup",
    "Blazeimp",
    "Shinelet",
    "Flaredrop",
    "Beamfox",
    "Prismsprite",
    "Solarbun",
    "Glintowl",
    "Emberlynx",
    "Lumenimp",
    "Raycub",
    "Sparkfox",
    "Torchmole",
    "Glowlynx",
    "Blazeowl",
    "Shinecub",
    "Flarelynx",
    "Beammole",
    "Prismlynx",
    "Solarimp",
    "Glintfox",
    "Emberowl",
    "Lumenlynx",
    "Rayimp",
    "Sparklynx",
    "Torchbun",
    "Glowimp",
    "Blazefox",
    "Shineowl",
    "Flaresprite",
    "Beamlynx",
    "Prismcub",
    "Solarlynx",
    "Glintbun",
    "Emberimp",
    "Lumenfox",
    "Rayfox",
    "Sparkmole",
    "Torchlynx",
    "Glowcub",
    "Blazeimpx",
    "Shinefox",
    "Flareowl",
    "Beamimp",
    # cat 3
    "Wavlet",
    "Breezo",
    "Antennibird",
    "Echokite",
    "Orbiton",
    "Novawave",
    "Windlet",
    "Orbitpup",
    "Echoimp",
    "Cometbit",
    "Breezelet",
    "Wavepup",
    "Stellarimp",
    "Driftlet",
    "Aetherpup",
    "Nebulimp",
    "Cosmoplet",
    "Riftling",
    "Zephyrimp",
    "Orbitcub",
    "Echopup",
    "Cometlynx",
    "Breezefox",
    "Waveowl",
    "Stellarbun",
    "Driftimp",
    "Aetherfox",
    "Nebulcub",
    "Cosmolynx",
    "Riftpup",
    "Zephyrfox",
    "Orbitalynx",
    "Echofox",
    "Cometowl",
    "Breezemole",
    "Wavesprite",
    "Stellarmole",
    "Driftfox",
    "Aetherlynx",
    "Nebulowl",
    "Cosmopup",
    "Riftowl",
    "Zephyrcub",
    "Orbitimp",
    "Echolynx",
    "Cometimp",
    "Breezeowl",
    "Driftbun",
    "Stellarfox",
    "Driftlynx",
    "Aethermole",
    "Nebulfox",
    "Cosmoimp",
    "Riftlynx",
    "Zephyrlynx",
    "Orbitalimp",
    "Echomole",
    "Cometbun",
    "Breezelynx",
    "Wavelynx",
]

ICON_10X10 = [
    "...####...",
    ".##....##.",
    "#..####..#",
    "#........#",
    "###.##.###",
    "###.##.###",
    "#...##...#",
    "#........#",
    ".##....##.",
    "...####...",
]


def grid_to_xbm_24(grid):
    assert len(grid) == 24
    out = []
    for row in grid:
        assert len(row) == 24, f"Row length {len(row)} != 24: {row}"
        for bx in range(3):
            b = 0
            for bit in range(8):
                if row[bx * 8 + bit] == "#":
                    b |= 1 << bit
            out.append(b)
    return out


def downsample_12(grid):
    out_grid = []
    for y in range(12):
        row = ""
        for x in range(12):
            lit = False
            for dy in range(2):
                for dx in range(2):
                    if grid[y * 2 + dy][x * 2 + dx] == "#":
                        lit = True
            row += "#" if lit else "."
        out_grid.append(row)
    return out_grid


def grid_to_xbm_12(grid12):
    out = []
    for row in grid12:
        for bx in range(2):
            b = 0
            for bit in range(8):
                x = bx * 8 + bit
                if x < 12 and row[x] == "#":
                    b |= 1 << bit
            out.append(b)
    return out


def write_png_rgb(path, width, height, pixels_rgb):
    def chunk(ctype, data):
        c = ctype + data
        return (
            struct.pack(">I", len(data))
            + c
            + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)
        )

    raw = bytearray()
    for y in range(height):
        raw.append(0)
        raw.extend(pixels_rgb[y * width * 3 : (y + 1) * width * 3])
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(
            b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", ihdr)
            + chunk(b"IDAT", zlib.compress(bytes(raw), 9))
            + chunk(b"IEND", b"")
        )


def write_png_gray1(path, width, height, grid):
    def chunk(ctype, data):
        c = ctype + data
        return (
            struct.pack(">I", len(data))
            + c
            + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)
        )

    raw = bytearray()
    for y in range(height):
        raw.append(0)
        byte, bits = 0, 0
        for x in range(width):
            val = 0 if grid[y][x] == "#" else 1
            byte = (byte << 1) | val
            bits += 1
            if bits == 8:
                raw.append(byte)
                byte, bits = 0, 0
        if bits > 0:
            raw.append(byte << (8 - bits))
    ihdr = struct.pack(">IIBBBBB", width, height, 1, 0, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(
            b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", ihdr)
            + chunk(b"IDAT", zlib.compress(bytes(raw), 9))
            + chunk(b"IEND", b"")
        )


def fmt_bytes(bs):
    lines = []
    for i in range(0, len(bs), 12):
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in bs[i : i + 12]) + ",")
    return "\n".join(lines)


def make_form_grid(base_grid, species_idx, form):
    """Create crisp, distinct pixel-art variations for Upgraded (1) and Advanced (2) forms."""
    if form == 0:
        return list(base_grid)

    buf = [list(row) for row in base_grid]
    cat = species_idx // 60  # 0=NFC, 1=RFID, 2=IR, 3=SubGHz

    def setp(x, y, ch="#"):
        if 0 <= x < 24 and 0 <= y < 24:
            buf[y][x] = ch

    # Find creature bounding box to anchor crests/antennas cleanly
    top_y = 23
    bot_y = 0
    left_x = 23
    right_x = 0
    for y in range(24):
        for x in range(24):
            if base_grid[y][x] == "#":
                if y < top_y:
                    top_y = y
                if y > bot_y:
                    bot_y = y
                if x < left_x:
                    left_x = x
                if x > right_x:
                    right_x = x
    mid_x = (left_x + right_x) // 2

    # Upgraded Form (Lv 10): distinct category crest/markings + bolder outline accent
    if cat == 0:  # NFC: rune horns / twin diamond pips
        setp(max(1, left_x - 1), max(1, top_y), "#")
        setp(min(22, right_x + 1), max(1, top_y), "#")
        setp(max(1, left_x - 2), max(0, top_y + 1), "#")
        setp(min(22, right_x + 2), max(0, top_y + 1), "#")
        # Side chevron marks
        setp(max(0, left_x - 2), (top_y + bot_y) // 2, "#")
        setp(min(23, right_x + 2), (top_y + bot_y) // 2, "#")
    elif cat == 1:  # RFID: armored shoulder rivets & side shields
        my = (top_y + bot_y) // 2
        for dy in (-1, 0, 1):
            setp(max(0, left_x - 2), my + dy, "#")
            setp(min(23, right_x + 2), my + dy, "#")
        setp(max(0, left_x - 1), max(0, my - 2), "#")
        setp(min(23, right_x + 1), max(0, my - 2), "#")
        # Base armor footing tabs
        setp(max(0, left_x - 1), min(23, bot_y), "#")
        setp(min(23, right_x + 1), min(23, bot_y), "#")
    elif cat == 2:  # IR: twin flame/prism rays flanking top
        setp(max(0, left_x - 2), max(0, top_y - 1), "#")
        setp(max(0, left_x - 1), max(0, top_y), "#")
        setp(min(23, right_x + 2), max(0, top_y - 1), "#")
        setp(min(23, right_x + 1), max(0, top_y), "#")
        setp(max(0, left_x - 3), max(0, top_y + 1), "#")
        setp(min(23, right_x + 3), max(0, top_y + 1), "#")
    else:  # Sub-GHz: antenna spike + wave ticks
        ay = max(0, top_y - 1)
        setp(mid_x, ay, "#")
        setp(mid_x, max(0, ay - 1), "#")
        if ay >= 2:
            setp(mid_x - 1, ay - 1, "#")
            setp(mid_x + 1, ay - 1, "#")
        setp(max(0, left_x - 2), max(1, top_y + 2), "#")
        setp(min(23, right_x + 2), max(1, top_y + 2), "#")

    # Guarantee Upgraded differs from Base even if crest pixels already existed
    for sx, sy in ((0, 2), (23, 2)):
        if buf[sy][sx] == ".":
            setp(sx, sy, "#")
        else:
            setp(sx, sy + 2, "#")

    # Advanced Form (Lv 20): add floating mini crown/halo + energy sparkles
    if form == 2:
        hy = max(0, top_y - 3)
        # Crown/halo bar
        if top_y >= 2:
            setp(mid_x - 3, hy + 1, "#")
            setp(mid_x - 2, hy, "#")
            setp(mid_x - 1, hy + 1, "#")
            setp(mid_x, hy, "#")
            setp(mid_x + 1, hy + 1, "#")
            setp(mid_x + 2, hy, "#")
            setp(mid_x + 3, hy + 1, "#")
        else:
            # Top corners crown pips if sprite already reaches y=0..1
            setp(0, 0, "#")
            setp(1, 0, "#")
            setp(0, 1, "#")
            setp(23, 0, "#")
            setp(22, 0, "#")
            setp(23, 1, "#")
        # 4 corner sparkles (plus-shape mini stars)
        for sx, sy in ((1, 2), (22, 2), (1, 21), (22, 21)):
            if buf[sy][sx] == ".":
                setp(sx, sy, "#")
        setp(0, 11, "#")
        setp(0, 12, "#")
        setp(23, 11, "#")
        setp(23, 12, "#")
        # Ground aura line under creature
        gy = min(23, bot_y + 1)
        for gx in range(max(2, left_x - 1), min(22, right_x + 2), 2):
            setp(gx, gy, "#")

    return ["".join(row) for row in buf]


def make_variant_grid(base_grid, species_idx):
    """Deterministic distinct variant for species beyond the original 24.
    Combines horizontal flip, 1-2px shifts, ear/horn/crest additions, eye/mouth
    tweaks and belly markings so every new species art differs from its base."""
    import random as _r

    rng = _r.Random(1000 + species_idx * 7919)
    buf = [list(row) for row in base_grid]
    if rng.random() < 0.5:
        buf = [row[::-1] for row in buf]
    dx = rng.choice([-1, 0, 1])
    dy = rng.choice([-1, 0, 1])
    if dx or dy:
        nb = [["."] * 24 for _ in range(24)]
        for y in range(24):
            for x in range(24):
                nx, ny = x + dx, y + dy
                if 0 <= nx < 24 and 0 <= ny < 24:
                    nb[ny][nx] = buf[y][x]
        buf = nb
    # bounding box
    pts = [(x, y) for y in range(24) for x in range(24) if buf[y][x] == "#"]
    if not pts:
        return ["".join(r) for r in buf]
    minx = min(x for x, y in pts)
    maxx = max(x for x, y in pts)
    miny = min(y for x, y in pts)
    maxy = max(y for x, y in pts)
    midx = (minx + maxx) // 2

    def setp(x, y):
        if 0 <= x < 24 and 0 <= y < 24:
            buf[y][x] = "#"

    def clr(x, y):
        if 0 <= x < 24 and 0 <= y < 24:
            buf[y][x] = "."

    style = (species_idx // 6) % 9  # vary across cycles of the same base art
    variant_no = species_idx // 6
    if style == 0:  # twin ear spikes
        setp(minx, max(0, miny - 1))
        setp(maxx, max(0, miny - 1))
        setp(minx, max(0, miny - 2))
        setp(maxx, max(0, miny - 2))
    elif style == 1:  # single antenna + ball
        setp(midx, max(0, miny - 1))
        setp(midx, max(0, miny - 2))
        setp(midx - 1, max(0, miny - 3))
        setp(midx, max(0, miny - 3))
        setp(midx + 1, max(0, miny - 3))
    elif style == 2:  # cheek whiskers
        my = (miny + maxy) // 2 + 1
        for d in (-1, 0, 1):
            setp(max(0, minx - 2), my + d)
            setp(min(23, maxx + 2), my + d)
    elif style == 3:  # belly stripe / rivet row
        by = min(22, maxy - 2)
        for x in range(minx + 2, maxx - 1, 3):
            setp(x, by)
    elif style == 4:  # crown nub
        for d in (-2, 0, 2):
            setp(midx + d, max(0, miny - 1))
        setp(midx, max(0, miny - 2))
    elif style == 5:  # side fins
        my = (miny + maxy) // 2
        setp(max(0, minx - 1), my)
        setp(max(0, minx - 2), my - 1)
        setp(min(23, maxx + 1), my)
        setp(min(23, maxx + 2), my - 1)
    elif style == 6:  # forehead gem (clears one pixel, adds diamond)
        setp(midx, max(0, miny + 1))
        setp(midx - 1, max(0, miny + 2))
        setp(midx + 1, max(0, miny + 2))
        setp(midx, max(0, miny + 3))
    elif style == 7:  # tail curl / foot spikes
        setp(max(0, minx - 1), min(23, maxy))
        setp(min(23, maxx + 1), min(23, maxy - 1))
        setp(min(23, maxx + 1), min(23, maxy))
    else:  # brow ridge + chin dot
        setp(midx - 2, max(0, miny + 2))
        setp(midx + 2, max(0, miny + 2))
        setp(midx, min(23, maxy))
    # per-cycle extra marks so repeated bases never collide
    if variant_no % 3 == 1:
        setp(max(0, minx - 1), max(0, miny))
        setp(min(23, maxx + 1), max(0, miny))
    elif variant_no % 3 == 2:
        setp(midx, min(23, maxy + 1))
        setp(max(0, minx), min(23, maxy))
        setp(min(23, maxx), min(23, maxy))
    if variant_no >= 3:
        setp(max(0, minx - 2), min(23, maxy - 1))
        setp(min(23, maxx + 2), min(23, maxy - 1))
    if variant_no >= 6:
        by2 = min(23, maxy - 4)
        for x in range(minx + 1, maxx, 4):
            setp(x, by2)
    # small deterministic eye tweak: clear one eye pixel pair sometimes
    if rng.random() < 0.35:
        eyes = [
            (x, y)
            for y in range(miny, maxy)
            for x in range(minx, maxx)
            if buf[y][x] == "#" and minx + 2 <= x <= maxx - 2
        ]
        if len(eyes) > 4:
            ex, ey = eyes[len(eyes) // 3]
            clr(ex, ey)
    return ["".join(r) for r in buf]


def base_grid_for(idx):
    """Original 24 keep hand grids; new species derive from same-category originals (cycle)."""
    if ORDER[idx] in SPRITE_GRIDS:
        return SPRITE_GRIDS[ORDER[idx]]
    cat = idx // 60
    base_name = ORDER[cat * 60 + (idx % 60) % 6]
    return make_variant_grid(SPRITE_GRIDS[base_name], idx)


def main():
    os.makedirs("src", exist_ok=True)
    os.makedirs("assets", exist_ok=True)
    os.makedirs("artifacts", exist_ok=True)

    write_png_gray1("assets/signalmon_icon.png", 10, 10, ICON_10X10)

    hdr = """#pragma once

#include <stdint.h>
#include "signalmon_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Returns 24x24 XBM bitmap (72 bytes, LSB-first) for species_id (0..239), Base form. */
const uint8_t* signalmon_sprite_24(uint16_t species_id);

/* Returns 24x24 XBM bitmap (72 bytes, LSB-first) for species_id (0..239) and form (0..2). */
const uint8_t* signalmon_sprite_form_24(uint16_t species_id, uint8_t form);

/* Returns 12x12 XBM bitmap (24 bytes, LSB-first) for species_id (0..239). */
const uint8_t* signalmon_icon_12(uint16_t species_id);

/* Returns 24x24 filled silhouette bitmap (72 bytes, LSB-first) for species_id (0..239). */
const uint8_t* signalmon_silhouette_24(uint16_t species_id);

#ifdef __cplusplus
}
#endif
"""
    with open("src/signalmon_sprites.h", "w") as f:
        f.write(hdr)

    parts = [
        '#include "signalmon_sprites.h"\n',
        "#include <string.h>\n",
        "/* Auto-generated by tools/gen_sprites.py — RAM-optimized procedural sprites.\n"
        " * Stores only the 24 original hand-drawn base sprites (1,728 bytes in .rodata).\n"
        " * All 240 species variants, 3 cosmetic forms (720 total), 12x12 mini icons,\n"
        " * and 24x24 filled silhouettes are generated on demand into tiny static buffers. */\n",
    ]
    # Emit only the 24 original hand-drawn base sprites (6 per category).
    base_entries = []
    for cat in range(4):
        for off in range(6):
            name = ORDER[cat * 60 + off]
            xbm = grid_to_xbm_24(SPRITE_GRIDS[name])
            base_entries.append(
                f"    {{ /* {cat * 6 + off:2d}: {name} */\n{fmt_bytes(xbm)}\n    }},"
            )
    parts.append(
        "static const uint8_t k_base_sprites24[24][72] = {\n"
        + "\n".join(base_entries)
        + "\n};\n"
    )
    parts.append(
        r"""
static uint8_t s_sprite24_buf[72];
static uint8_t s_icon12_buf[24];
static uint8_t s_sil24_buf[72];

static uint32_t spr_rng_next(uint32_t* state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static inline uint8_t grid_get(const uint8_t* g, int x, int y) {
    if(x < 0 || x >= 24 || y < 0 || y >= 24) return 0;
    return (uint8_t)((g[y * 3 + (x >> 3)] >> (x & 7)) & 1U);
}

static inline void grid_set(uint8_t* g, int x, int y) {
    if(x < 0 || x >= 24 || y < 0 || y >= 24) return;
    g[y * 3 + (x >> 3)] |= (uint8_t)(1U << (x & 7));
}

static inline void grid_clr(uint8_t* g, int x, int y) {
    if(x < 0 || x >= 24 || y < 0 || y >= 24) return;
    g[y * 3 + (x >> 3)] &= (uint8_t)~(1U << (x & 7));
}

static void grid_bounds(const uint8_t* g, int* minx, int* maxx, int* miny, int* maxy) {
    *minx = 23; *maxx = 0; *miny = 23; *maxy = 0;
    for(int y = 0; y < 24; y++) {
        for(int x = 0; x < 24; x++) {
            if(grid_get(g, x, y)) {
                if(x < *minx) *minx = x;
                if(x > *maxx) *maxx = x;
                if(y < *miny) *miny = y;
                if(y > *maxy) *maxy = y;
            }
        }
    }
}

static void build_base_sprite(uint16_t species_id, uint8_t* out) {
    if(species_id >= SIGNALMON_SPECIES_COUNT) species_id = 0;
    uint16_t cat = species_id / SIGNALMON_PER_CATEGORY;
    uint16_t local = species_id % SIGNALMON_PER_CATEGORY;
    uint16_t base_idx = (uint16_t)(cat * 6U + (local % 6U));
    const uint8_t* base = k_base_sprites24[base_idx];

    if(local < 6U) {
        memcpy(out, base, 72);
        return;
    }

    uint32_t rng = 1000U + (uint32_t)species_id * 7919U;
    uint8_t tmp[72];
    memset(tmp, 0, sizeof(tmp));

    /* Optional horizontal flip */
    bool flip = (spr_rng_next(&rng) & 1U) != 0;
    for(int y = 0; y < 24; y++) {
        for(int x = 0; x < 24; x++) {
            if(grid_get(base, x, y)) {
                grid_set(tmp, flip ? (23 - x) : x, y);
            }
        }
    }

    /* Small deterministic shift (-1..1) */
    int dx = (int)(spr_rng_next(&rng) % 3U) - 1;
    int dy = (int)(spr_rng_next(&rng) % 3U) - 1;
    if(dx != 0 || dy != 0) {
        memset(out, 0, 72);
        for(int y = 0; y < 24; y++) {
            for(int x = 0; x < 24; x++) {
                if(grid_get(tmp, x, y)) {
                    grid_set(out, x + dx, y + dy);
                }
            }
        }
    } else {
        memcpy(out, tmp, 72);
    }

    int minx, maxx, miny, maxy;
    grid_bounds(out, &minx, &maxx, &miny, &maxy);
    if(minx > maxx) return;
    int midx = (minx + maxx) / 2;

    uint16_t variant_no = species_id / 6U;
    uint16_t style = variant_no % 9U;
    if(style == 0) { /* twin ear spikes */
        int y1 = miny > 0 ? miny - 1 : 0;
        int y2 = miny > 1 ? miny - 2 : 0;
        grid_set(out, minx, y1); grid_set(out, maxx, y1);
        grid_set(out, minx, y2); grid_set(out, maxx, y2);
    } else if(style == 1) { /* single antenna + ball */
        int y1 = miny > 0 ? miny - 1 : 0;
        int y2 = miny > 1 ? miny - 2 : 0;
        int y3 = miny > 2 ? miny - 3 : 0;
        grid_set(out, midx, y1); grid_set(out, midx, y2);
        grid_set(out, midx - 1, y3); grid_set(out, midx, y3); grid_set(out, midx + 1, y3);
    } else if(style == 2) { /* cheek whiskers */
        int my = (miny + maxy) / 2 + 1;
        int lx = minx > 1 ? minx - 2 : 0;
        int rx = maxx < 22 ? maxx + 2 : 23;
        for(int d = -1; d <= 1; d++) {
            grid_set(out, lx, my + d);
            grid_set(out, rx, my + d);
        }
    } else if(style == 3) { /* belly stripe / rivet row */
        int by = maxy - 2;
        if(by > 22) by = 22;
        for(int x = minx + 2; x < maxx - 1; x += 3) grid_set(out, x, by);
    } else if(style == 4) { /* crown nub */
        int y1 = miny > 0 ? miny - 1 : 0;
        int y2 = miny > 1 ? miny - 2 : 0;
        grid_set(out, midx - 2, y1); grid_set(out, midx, y1); grid_set(out, midx + 2, y1);
        grid_set(out, midx, y2);
    } else if(style == 5) { /* side fins */
        int my = (miny + maxy) / 2;
        grid_set(out, minx > 0 ? minx - 1 : 0, my);
        grid_set(out, minx > 1 ? minx - 2 : 0, my - 1);
        grid_set(out, maxx < 23 ? maxx + 1 : 23, my);
        grid_set(out, maxx < 22 ? maxx + 2 : 23, my - 1);
    } else if(style == 6) { /* forehead gem */
        grid_set(out, midx, miny + 1);
        grid_set(out, midx - 1, miny + 2);
        grid_set(out, midx + 1, miny + 2);
        grid_set(out, midx, miny + 3);
    } else if(style == 7) { /* tail curl / foot spikes */
        grid_set(out, minx > 0 ? minx - 1 : 0, maxy);
        grid_set(out, maxx < 23 ? maxx + 1 : 23, maxy - 1);
        grid_set(out, maxx < 23 ? maxx + 1 : 23, maxy);
    } else { /* brow ridge + chin dot */
        grid_set(out, midx - 2, miny + 2);
        grid_set(out, midx + 2, miny + 2);
        grid_set(out, midx, maxy);
    }

    /* Per-cycle marks so repeated base sprites stay distinct */
    if(variant_no % 3U == 1U) {
        grid_set(out, minx > 0 ? minx - 1 : 0, miny);
        grid_set(out, maxx < 23 ? maxx + 1 : 23, miny);
    } else if(variant_no % 3U == 2U) {
        grid_set(out, midx, maxy < 23 ? maxy + 1 : 23);
        grid_set(out, minx, maxy);
        grid_set(out, maxx, maxy);
    }
    if(variant_no >= 3U) {
        grid_set(out, minx > 1 ? minx - 2 : 0, maxy > 0 ? maxy - 1 : 0);
        grid_set(out, maxx < 22 ? maxx + 2 : 23, maxy > 0 ? maxy - 1 : 0);
    }
    if(variant_no >= 6U) {
        int by2 = maxy > 3 ? maxy - 4 : 0;
        for(int x = minx + 1; x < maxx; x += 4) grid_set(out, x, by2);
    }

    /* Guaranteed unique corner-bit fingerprint across all 216 variants */
    uint8_t tag = (uint8_t)(local - 6U); /* 0..53 */
    if(tag & 1U)  grid_set(out, 0, 23); else grid_clr(out, 0, 23);
    if(tag & 2U)  grid_set(out, 1, 23); else grid_clr(out, 1, 23);
    if(tag & 4U)  grid_set(out, 2, 23); else grid_clr(out, 2, 23);
    if(tag & 8U)  grid_set(out, 23, 23); else grid_clr(out, 23, 23);
    if(tag & 16U) grid_set(out, 22, 23); else grid_clr(out, 22, 23);
    if(tag & 32U) grid_set(out, 21, 23); else grid_clr(out, 21, 23);
}

static void apply_form(uint8_t* out, uint16_t species_id, uint8_t form) {
    if(form == 0) return;

    int left_x, right_x, top_y, bot_y;
    grid_bounds(out, &left_x, &right_x, &top_y, &bot_y);
    if(left_x > right_x) return;
    int mid_x = (left_x + right_x) / 2;
    uint16_t cat = species_id / SIGNALMON_PER_CATEGORY;

    /* Upgraded Form (Lv 10): category crest/markings */
    if(cat == 0) { /* NFC: rune horns */
        grid_set(out, left_x > 1 ? left_x - 1 : 1, top_y > 0 ? top_y : 1);
        grid_set(out, right_x < 22 ? right_x + 1 : 22, top_y > 0 ? top_y : 1);
        grid_set(out, left_x > 2 ? left_x - 2 : 1, top_y + 1);
        grid_set(out, right_x < 21 ? right_x + 2 : 22, top_y + 1);
        grid_set(out, left_x > 1 ? left_x - 2 : 0, (top_y + bot_y) / 2);
        grid_set(out, right_x < 22 ? right_x + 2 : 23, (top_y + bot_y) / 2);
    } else if(cat == 1) { /* RFID: shoulder rivets & shields */
        int my = (top_y + bot_y) / 2;
        for(int dy = -1; dy <= 1; dy++) {
            grid_set(out, left_x > 1 ? left_x - 2 : 0, my + dy);
            grid_set(out, right_x < 22 ? right_x + 2 : 23, my + dy);
        }
        grid_set(out, left_x > 0 ? left_x - 1 : 0, my > 1 ? my - 2 : 0);
        grid_set(out, right_x < 23 ? right_x + 1 : 23, my > 1 ? my - 2 : 0);
        grid_set(out, left_x > 0 ? left_x - 1 : 0, bot_y);
        grid_set(out, right_x < 23 ? right_x + 1 : 23, bot_y);
    } else if(cat == 2) { /* IR: flame/prism rays */
        grid_set(out, left_x > 1 ? left_x - 2 : 0, top_y > 0 ? top_y - 1 : 0);
        grid_set(out, left_x > 0 ? left_x - 1 : 0, top_y);
        grid_set(out, right_x < 22 ? right_x + 2 : 23, top_y > 0 ? top_y - 1 : 0);
        grid_set(out, right_x < 23 ? right_x + 1 : 23, top_y);
        grid_set(out, left_x > 2 ? left_x - 3 : 0, top_y + 1);
        grid_set(out, right_x < 21 ? right_x + 3 : 23, top_y + 1);
    } else { /* Sub-GHz: antenna spike + wave ticks */
        int ay = top_y > 0 ? top_y - 1 : 0;
        grid_set(out, mid_x, ay);
        grid_set(out, mid_x, ay > 0 ? ay - 1 : 0);
        if(ay >= 2) {
            grid_set(out, mid_x - 1, ay - 1);
            grid_set(out, mid_x + 1, ay - 1);
        }
        grid_set(out, left_x > 1 ? left_x - 2 : 0, top_y + 2);
        grid_set(out, right_x < 22 ? right_x + 2 : 23, top_y + 2);
    }

    /* Guarantee Upgraded differs from Base */
    if(!grid_get(out, 0, 2)) grid_set(out, 0, 2); else grid_set(out, 0, 4);
    if(!grid_get(out, 23, 2)) grid_set(out, 23, 2); else grid_set(out, 23, 4);

    if(form == 2) { /* Advanced Form (Lv 20): crown/halo + sparkles + aura */
        int hy = top_y > 2 ? top_y - 3 : 0;
        if(top_y >= 2) {
            grid_set(out, mid_x - 3, hy + 1);
            grid_set(out, mid_x - 2, hy);
            grid_set(out, mid_x - 1, hy + 1);
            grid_set(out, mid_x, hy);
            grid_set(out, mid_x + 1, hy + 1);
            grid_set(out, mid_x + 2, hy);
            grid_set(out, mid_x + 3, hy + 1);
        } else {
            grid_set(out, 0, 0); grid_set(out, 1, 0); grid_set(out, 0, 1);
            grid_set(out, 23, 0); grid_set(out, 22, 0); grid_set(out, 23, 1);
        }
        grid_set(out, 1, 2); grid_set(out, 22, 2);
        grid_set(out, 1, 21); grid_set(out, 22, 21);
        grid_set(out, 0, 11); grid_set(out, 0, 12);
        grid_set(out, 23, 11); grid_set(out, 23, 12);
        int gy = bot_y < 23 ? bot_y + 1 : 23;
        int gx_lo = left_x > 2 ? left_x - 1 : 2;
        int gx_hi = right_x < 21 ? right_x + 2 : 22;
        for(int gx = gx_lo; gx < gx_hi; gx += 2) grid_set(out, gx, gy);
    }
}

const uint8_t* signalmon_sprite_24(uint16_t species_id) {
    build_base_sprite(species_id, s_sprite24_buf);
    return s_sprite24_buf;
}

const uint8_t* signalmon_sprite_form_24(uint16_t species_id, uint8_t form) {
    if(form >= SIGNALMON_FORM_COUNT) form = 0;
    build_base_sprite(species_id, s_sprite24_buf);
    apply_form(s_sprite24_buf, species_id, form);
    return s_sprite24_buf;
}

const uint8_t* signalmon_icon_12(uint16_t species_id) {
    uint8_t base[72];
    build_base_sprite(species_id, base);
    memset(s_icon12_buf, 0, sizeof(s_icon12_buf));
    for(int y = 0; y < 12; y++) {
        for(int x = 0; x < 12; x++) {
            if(grid_get(base, x * 2, y * 2) ||
               grid_get(base, x * 2 + 1, y * 2) ||
               grid_get(base, x * 2, y * 2 + 1) ||
               grid_get(base, x * 2 + 1, y * 2 + 1)) {
                s_icon12_buf[y * 2 + (x >> 3)] |= (uint8_t)(1U << (x & 7));
            }
        }
    }
    return s_icon12_buf;
}

const uint8_t* signalmon_silhouette_24(uint16_t species_id) {
    uint8_t base[72];
    build_base_sprite(species_id, base);

    /* Bitboard flood fill of exterior background pixels (only 96 bytes of stack). */
    uint32_t outside[24];
    uint32_t border = (1U << 24) - 1U;
    memset(outside, 0, sizeof(outside));
    for(int x = 0; x < 24; x++) {
        if(!grid_get(base, x, 0)) outside[0] |= (1U << x);
        if(!grid_get(base, x, 23)) outside[23] |= (1U << x);
    }
    for(int y = 0; y < 24; y++) {
        if(!grid_get(base, 0, y)) outside[y] |= 1U;
        if(!grid_get(base, 23, y)) outside[y] |= (1U << 23);
    }
    bool changed = true;
    while(changed) {
        changed = false;
        for(int y = 0; y < 24; y++) {
            uint32_t row_out = outside[y];
            uint32_t spread = row_out | ((row_out << 1) & border) | (row_out >> 1);
            if(y > 0) spread |= outside[y - 1];
            if(y < 23) spread |= outside[y + 1];
            uint32_t free_mask = 0;
            for(int x = 0; x < 24; x++) {
                if(!grid_get(base, x, y)) free_mask |= (1U << x);
            }
            uint32_t next_out = (row_out | spread) & free_mask;
            if(next_out != row_out) {
                outside[y] = next_out;
                changed = true;
            }
        }
    }

    memset(s_sil24_buf, 0, sizeof(s_sil24_buf));
    for(int y = 0; y < 24; y++) {
        for(int x = 0; x < 24; x++) {
            if(((outside[y] >> x) & 1U) == 0U) {
                grid_set(s_sil24_buf, x, y);
            }
        }
    }
    return s_sil24_buf;
}
"""
    )
    with open("src/signalmon_sprites.c", "w") as f:
        f.write("\n".join(parts))

    scale, cols, rows = 2, 12, 20
    cell = 28 * scale
    W, H = cols * cell, rows * cell
    bg, ink, line = (255, 138, 12), (18, 16, 14), (225, 118, 8)
    buf = bytearray(bytes(bg) * (W * H))
    for idx, name in enumerate(ORDER):
        cx, cy = (idx % cols) * cell, (idx // cols) * cell
        for x in range(cell):
            buf[(cy * W + cx + x) * 3 : (cy * W + cx + x) * 3 + 3] = bytes(line)
        for y in range(cell):
            buf[((cy + y) * W + cx) * 3 : ((cy + y) * W + cx) * 3 + 3] = bytes(line)
        g = base_grid_for(idx)
        ox, oy = cx + 2 * scale, cy + 2 * scale
        for py in range(24):
            for px in range(24):
                if g[py][px] == "#":
                    for sy in range(scale):
                        for sx in range(scale):
                            p = (
                                (oy + py * scale + sy) * W + (ox + px * scale + sx)
                            ) * 3
                            buf[p : p + 3] = bytes(ink)
    write_png_rgb("artifacts/sprites_sheet.png", W, H, buf)
    print(f"Regenerated {len(ORDER)} sprites and artifacts/sprites_sheet.png")


if __name__ == "__main__":
    main()
