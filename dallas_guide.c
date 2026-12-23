#include "dallas_guide.h"

// Lines are broken by hand: the scroll element would split words. Keep them under 124 px.
const DallasGuidePage dallas_guide[DALLAS_GUIDE_PAGES] = {
    {"tPDL",
     "How long the key holds the\n"
     "line low to say \"I am here\", in\n"
     "us. The big number is the\n"
     "median of the reads.\n"
     "100-160: healthy.\n"
     "80-90: strict intercoms\n"
     "such as Vizit may reject it."},
    {"Range",
     "The lowest and highest tPDL\n"
     "of the last reads, in us.\n"
     "Close together: steady.\n"
     "Far apart: press the key\n"
     "firmly and look again."},
    {"Jitter",
     "How much tPDL changes\n"
     "from read to read, in us\n"
     "(standard deviation).\n"
     "0-2: steady.\n"
     "Higher: press the key firmly\n"
     "and look again.\n"
     "With 1 read it is always 0."},
    {"tPDH",
     "How long the key waits\n"
     "before it answers, in us.\n"
     "Median of the reads.\n"
     "The DS1990A datasheet\n"
     "allows 15-60."},
    {"Family",
     "The first byte of the key's\n"
     "number. It tells the chip type.\n"
     "01: DS1990, the common\n"
     "intercom key.\n"
     "--: no valid number, see\n"
     "CRC."},
    {"CRC",
     "A check that the key's\n"
     "number is valid.\n"
     "ok: the number is right.\n"
     "bad: hold the key still and\n"
     "look again. Always bad: the\n"
     "number on the key is wrong."},
    {"Reads",
     "How many of 24 tries the\n"
     "key answered.\n"
     "24: good contact.\n"
     "Fewer: press the key firmly."},
    {"Bus low",
     "The line is stuck low, so no\n"
     "key can answer.\n"
     "Check the contacts for\n"
     "metal or dirt.\n"
     "If they are clean, unplug USB\n"
     "and try again: 5V may be off\n"
     "while charging."},
};
