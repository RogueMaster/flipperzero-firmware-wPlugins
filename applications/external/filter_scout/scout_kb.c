#include "scout_kb.h"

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
                    "On Vizit RF 3.1 keys both are 34 (Micron). A stock UL21 answers 04 (NXP), "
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
};

// No Gen1 backdoor in any: the article's later filters target blanks that got past Gen1
#define SCOUT_PASSES_GEN1 SCOUT_FILTER_BIT(ScoutFilterGen1)

const ScoutBlank scout_kb_blanks[] = {
    {.name = "UL21", .origin = "China", .passes = SCOUT_PASSES_GEN1},
    {.name = "ULtra",
     .origin = "RU",
     .passes = SCOUT_PASSES_GEN1 | SCOUT_FILTER_BIT(ScoutFilterVersion)},
    // Named one by one: a filter added later must not count as passed
    {.name = "UL-5",
     .origin = "",
     .passes = SCOUT_PASSES_GEN1 | SCOUT_FILTER_BIT(ScoutFilterVersion) |
               SCOUT_FILTER_BIT(ScoutFilterOtp)},
};

const size_t scout_kb_blanks_count = sizeof(scout_kb_blanks) / sizeof(scout_kb_blanks[0]);

const char* const scout_kb_other_text =
    "Commands the reader sent the emulated tag outside the usual read, password and version "
    "flow. A filter this app does not know yet would show up here.";

const char* const scout_kb_tags_text =
    "After a scan, Tags lists every tag that passes the filters the reader ran.\n\n"
    "UL21 (China): passes Gen1\n"
    "ULtra (RU): passes Gen1, version\n"
    "UL-5: passes all three";

const char* const scout_kb_about_text =
    "Emulates a key from a .nfc dump and shows which anti-clone filters the reader runs on it, "
    "then the tags that pass them.\n\n"
    "For Vizit RF 3.1 (Ultralight EV1) readers.\n"
    "The dump file is never changed.\n\n"
    "by mishamyte";

bool scout_kb_blank_fits(const ScoutBlank* blank, uint32_t found) {
    return (found & ~blank->passes) == 0;
}
