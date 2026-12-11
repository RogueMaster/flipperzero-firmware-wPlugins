#include "scout_kb.h"

#define SCOUT_TAGS_INTRO \
    "After a scan, Tags lists every tag that passes the filters the reader ran.\n\n"

// With the page's "* ", 3 lines under the tag's name: still on the first screen
#define SCOUT_IL_UNSURE \
    "May not pass the reader's OTP2 or MF3 filter, which this app can't detect yet."

const ScoutReaderInfo scout_kb_readers[ScoutReaderCount] = {
    [ScoutReaderVizit] =
        {
            .name = "Vizit",
            .tags_text = SCOUT_TAGS_INTRO "UL21 (China): passes Gen1\n"
                                          "ULtra (RU): passes Gen1, version\n"
                                          "UL-5: passes all three",
        },
    [ScoutReaderIronLogic] =
        {
            .name = "Iron Logic",
            .tags_text = SCOUT_TAGS_INTRO "Zero (Gen1)*: fails Gen1\n"
                                          "OTP (FUID)*: fails OTP1\n"
                                          "MF-8 (CUID)*: fails OTP1\n"
                                          "OTP 2.0*: passes all three\n"
                                          "MF-3 (CUID)*: passes all three\n"
                                          "MF-3.2 (CUID static nonce): passes every filter\n"
                                          "MF-4: passes every filter\n"
                                          "Gen4: passes every filter\n\n"
                                          "* " SCOUT_IL_UNSURE,
            .unsure_text = SCOUT_IL_UNSURE,
        },
};

const ScoutFilterInfo scout_kb_filters[ScoutFilterCount] = {
    [ScoutFilterGen1] =
        {
            .chip = "Gen1",
            .name = "Gen1 backdoor",
            .text = "After a HALT the reader sends 40 in 7 bits, the wake-up of the Gen1 "
                    "backdoor, and waits for an answer. A genuine tag never answers it.\n"
                    "It targets the first blanks, UL-0116 and UL-0416, written through the "
                    "backdoor.",
        },
    [ScoutFilterVersion] =
        {
            .chip = "VER",
            .name = "Version check",
            .text = "The reader asks the tag for its version (GET_VERSION, 60) and compares the "
                    "vendor byte of the answer with the first byte of the UID.\n"
                    "On Vizit keys both are 34 (Micron). A stock UL21 answers 04 (NXP), "
                    "so the reader rejects it.",
        },
    [ScoutFilterOtp] =
        {
            .chip = "OTP",
            .name = "OTP write test",
            .text = "The reader writes 00 00 00 00 to page 3 (OTP) and reads it back.\n"
                    "A real Ultralight EV1 refuses the write, so the page keeps its value. If "
                    "the value changed, the tag is a clone: the reader writes the old value back "
                    "and rejects the tag. ULtra fails this test.",
        },
    [ScoutFilterIlEmu] =
        {
            .chip = "EMU",
            .name = "Emulator",
            .text = "Right after the select the reader sends 50 in 7 bits: the first byte of "
                    "HALT, cut short. A genuine card ignores a frame that short.\n"
                    "An emulator that answers what it does not know with a NAK gives itself "
                    "away, and the reader never authenticates. Flipper's Classic emulation did, "
                    "before Unleashed unlshd-096.",
        },
    [ScoutFilterIlGen1] =
        {
            .chip = "Gen1",
            .name = "Gen1",
            .text = "Right after 50 the reader sends 40 in 7 bits, the wake-up of the Gen1 "
                    "backdoor. A genuine card stays silent.\n"
                    "A Gen1 magic tag, like Zero, answers with an ACK, and the reader never "
                    "authenticates.",
        },
    [ScoutFilterIlOtp1] =
        {
            .chip = "OTP1",
            .name = "OTP1",
            .text = "The reader sends REQA to the selected card, then one RF pause with no frame "
                    "around it, then a SELECT with no anticollision before it.\n"
                    "The pause puts a genuine card back to idle, so it ignores the SELECT. Iron "
                    "Logic aims this filter at OTP (FUID) blanks, whose UID is written once. "
                    "MF-8 (CUID) fails it too.\n"
                    "A card that answers gets a fake AUTH and is never accepted.\n"
                    "The pause never reaches the emulation: the app spots it by the time it adds "
                    "before the SELECT. Without it (the reader's OTP2 mode, whose check is not "
                    "known yet) the REQA shows under Other commands.",
        },
};

// No Vizit blank has the Gen1 backdoor: the later filters target blanks that got past it
#define SCOUT_PASSES_GEN1 SCOUT_FILTER_BIT(ScoutFilterGen1)

#define SCOUT_IL_PASSES_EMU_GEN1_OTP1                                           \
    (SCOUT_FILTER_BIT(ScoutFilterIlEmu) | SCOUT_FILTER_BIT(ScoutFilterIlGen1) | \
     SCOUT_FILTER_BIT(ScoutFilterIlOtp1))

// Each blank's filters are named one by one: a filter added later must not count as passed
const ScoutBlank scout_kb_blanks[] = {
    {.name = "UL21", .origin = "China", .reader = ScoutReaderVizit, .passes = SCOUT_PASSES_GEN1},
    {.name = "ULtra",
     .origin = "RU",
     .reader = ScoutReaderVizit,
     .passes = SCOUT_PASSES_GEN1 | SCOUT_FILTER_BIT(ScoutFilterVersion)},
    {.name = "UL-5",
     .origin = "",
     .reader = ScoutReaderVizit,
     .passes = SCOUT_PASSES_GEN1 | SCOUT_FILTER_BIT(ScoutFilterVersion) |
               SCOUT_FILTER_BIT(ScoutFilterOtp)},
    // Magic tags used to get past Iron Logic readers: none fails EMU
    {.name = "Zero",
     .alias = "Gen1",
     .origin = "",
     .reader = ScoutReaderIronLogic,
     .passes = SCOUT_FILTER_BIT(ScoutFilterIlEmu) | SCOUT_FILTER_BIT(ScoutFilterIlOtp1),
     .unsure = true},
    {.name = "OTP",
     .alias = "FUID",
     .origin = "",
     .reader = ScoutReaderIronLogic,
     .passes = SCOUT_FILTER_BIT(ScoutFilterIlEmu) | SCOUT_FILTER_BIT(ScoutFilterIlGen1),
     .unsure = true},
    {.name = "MF-8",
     .alias = "CUID",
     .origin = "",
     .reader = ScoutReaderIronLogic,
     .passes = SCOUT_FILTER_BIT(ScoutFilterIlEmu) | SCOUT_FILTER_BIT(ScoutFilterIlGen1),
     .unsure = true},
    {.name = "OTP 2.0",
     .origin = "",
     .reader = ScoutReaderIronLogic,
     .passes = SCOUT_IL_PASSES_EMU_GEN1_OTP1,
     .unsure = true},
    {.name = "MF-3",
     .alias = "CUID",
     .origin = "",
     .reader = ScoutReaderIronLogic,
     .passes = SCOUT_IL_PASSES_EMU_GEN1_OTP1,
     .unsure = true},
    {.name = "MF-3.2",
     .alias = "CUID static nonce",
     .origin = "",
     .reader = ScoutReaderIronLogic,
     .passes = SCOUT_IL_PASSES_EMU_GEN1_OTP1},
    {.name = "MF-4",
     .origin = "",
     .reader = ScoutReaderIronLogic,
     .passes = SCOUT_IL_PASSES_EMU_GEN1_OTP1},
    {.name = "Gen4",
     .origin = "",
     .reader = ScoutReaderIronLogic,
     .passes = SCOUT_IL_PASSES_EMU_GEN1_OTP1},
};

const size_t scout_kb_blanks_count = sizeof(scout_kb_blanks) / sizeof(scout_kb_blanks[0]);

const char* const scout_kb_other_text =
    "Commands the reader sent the emulated tag outside the usual flow: read, password and "
    "version for Vizit, select, HALT and AUTH for Iron Logic. A filter this app does not know yet "
    "would show up here.";

const char* const scout_kb_about_text =
    "Emulates a key from a .nfc dump and shows which anti-clone filters the reader runs on it, "
    "then the tags that pass them.\n\n"
    "Ultralight dumps: Vizit readers.\n"
    "Classic dumps: Iron Logic readers.\n"
    "The dump file is never changed.\n\n"
    "by mishamyte";

bool scout_kb_blank_fits(const ScoutBlank* blank, ScoutReader reader, uint32_t found) {
    return blank->reader == reader && (found & ~blank->passes) == 0;
}

size_t scout_kb_nth_fitting(ScoutReader reader, uint32_t found, size_t n) {
    for(size_t i = 0; i < scout_kb_blanks_count; i++) {
        if(scout_kb_blank_fits(&scout_kb_blanks[i], reader, found) && !n--) return i;
    }
    return scout_kb_blanks_count;
}
