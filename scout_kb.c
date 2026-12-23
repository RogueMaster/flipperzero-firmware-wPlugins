#include "scout_kb.h"

#include <stdio.h>
#include <string.h>

#define SCOUT_TAGS_INTRO \
    "After a scan, Tags lists every tag that passes the filters the reader ran.\n\n"

// With the page's "* ", at most 3 lines under the tag's name: still on the first screen
#define SCOUT_IL_UNSURE "Counted as passing MF3, which some batches fail."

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
            .tags_text = SCOUT_TAGS_INTRO "Zero (Gen1): fails Gen1\n"
                                          "OTP (FUID)*: fails OTP1\n"
                                          "MF-8 (CUID): fails OTP1\n"
                                          "OTP 2.0: fails OTP2\n"
                                          "MF-3 (CUID): fails MF3\n"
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
            .test_text = "The app selects the tag, sends HALT, then 40 in 7 bits, as the reader "
                         "does. A genuine tag stays silent. A Gen1 tag answers with an ACK, and "
                         "the reader rejects it.",
        },
    [ScoutFilterVersion] =
        {
            .chip = "VER",
            .name = "Version check",
            .text = "The reader asks the tag for its version (GET_VERSION, 60) and compares the "
                    "vendor byte of the answer with the first byte of the UID. It also takes "
                    "34 from a UID that starts with 04 (NXP).\n"
                    "On Vizit keys both are 34 (Mikron). A stock UL21 answers 04 (NXP), "
                    "so with a key's UID the reader rejects it.",
            .test_text = "The app sends GET_VERSION (60), as the reader does, and checks the "
                         "vendor byte against the tag's UID as it is now: the same byte, or 34 "
                         "from a UID that starts with 04. A copy carries the key's UID, which "
                         "starts with 34, so it must answer 34. No version at all, and the "
                         "reader rejects the tag.",
        },
    [ScoutFilterOtp] =
        {
            .chip = "OTP",
            .name = "OTP write test",
            .text = "The reader writes 00 00 00 00 to page 3 (OTP) and reads it back.\n"
                    "A genuine EV1 never clears OTP bits: it ORs the write in, or sends a NAK "
                    "once page 3 is locked. If the value changed, the tag is a clone: the reader "
                    "writes the old value back and rejects the tag. ULtra fails this test.",
            .test_text = "The app reads page 3 and writes 00 00 00 00 to it, as the reader does, "
                         "then reads it again on a fresh field, where a tag that sent a NAK "
                         "answers again. A genuine key refuses the write. If the page changed, "
                         "the tag is caught. If it changed, or may have, the app writes the old "
                         "value back and checks it, for up to about 5 s.",
        },
    [ScoutFilterIlGen1] =
        {
            .chip = "Gen1",
            .name = "Gen1",
            .text = "Right after the select the reader sends 50, then 40, each in 7 bits: "
                    "HALT's first byte cut short, then the wake-up of the Gen1 backdoor. A "
                    "genuine tag ignores both.\n"
                    "A Gen1 magic tag, like Zero, answers the 40 with an ACK. An emulator "
                    "that NAKs what it does not know answers the 50, as Flipper's Classic "
                    "emulation did before Unleashed unlshd-096. Either way the reader never "
                    "authenticates.\n"
                    "The reader sends both or neither, so they count as one check.",
            .test_text = "The app selects the tag and sends 50, then 40, in 7 bits, as the "
                         "reader does. A genuine tag stays silent. Any answer, like Zero's "
                         "ACK to the 40 or an emulator's NAK to the 50, and the reader never "
                         "authenticates. A tag that answers the 50 gets no 40.",
        },
    [ScoutFilterIlOtp1] =
        {
            .chip = "OTP1",
            .name = "OTP 1",
            .text = "The reader sends REQA to the selected tag, then one RF pause with no frame "
                    "around it, then a SELECT with no anticollision before it.\n"
                    "The pause puts a genuine tag back to idle, so it ignores the SELECT. Iron "
                    "Logic aims this filter at OTP (FUID) blanks, whose UID is written once. "
                    "MF-8 (CUID) fails it too.\n"
                    "A tag that answers gets a fake AUTH and is never accepted.\n"
                    "The pause never reaches the emulation: the app watches the field for it. "
                    "Pause or not, the emulation then ignores the SELECT, so the reader polls "
                    "again. After a SELECT with no pause, the REQA shows under Other "
                    "commands, as 26(7).",
            .test_text = "The app runs the reader's flow with OTP 1 alone: select, REQA, REQA "
                         "again, one RF pause, then a SELECT with no anticollision. A genuine "
                         "tag ignores the first REQA, answers the second, goes back to idle at "
                         "the pause and ignores that SELECT, then answers the reader's next "
                         "REQA and SELECT. OTP (FUID) and MF-8 (CUID) answer the SELECT.\n"
                         "With Gen1 on, the reader sends 50 and 40 in place of the first REQA: "
                         "a tag that goes quiet after the 50 gets through there, but not here.\n"
                         "Pause alone: REQA, the pause and the SELECT on a fresh field, with no "
                         "select first. For information: a tag that passes OTP 1 but answers "
                         "here keys on what comes before the pause.",
        },
    [ScoutFilterIlOtp2] =
        {
            .chip = "OTP2",
            .name = "OTP 2",
            .text = "A tag answers the reader's first AUTH with its nonce in one of a set of "
                    "time slots. The reader rejects a nonce in the earliest slot: a genuine tag "
                    "is never that quick, an OTP 2.0 blank is.\n"
                    "OTP 2 alone spoils that AUTH on purpose, then tries block 1 the same way, "
                    "and never reads the tag. Readers usually have OTP 2+ on with it: then the "
                    "reader reads the tag, authenticates to sector 2 and writes a new value to "
                    "block 8 before it rejects the tag. It never touches sector 2 on a tag it "
                    "accepts.\n"
                    "The app answers in the earliest slot and spots the AUTH to sector 2, so it "
                    "sees OTP 2 only with OTP 2+. \"no\" takes a whole pass on the dump's keys: "
                    "use Advanced scan with your tag's dump.",
            .test_text = "A tag answers AUTH with its nonce, nT, in one of a set of time slots, "
                         "9.4 us apart. The reader rejects an nT in the earliest one ISO "
                         "14443-A allows, +0, or sooner.\n"
                         "After each AUTH, on a fresh field each time, the app keeps its "
                         "receiver deaf a little longer, until the nT comes out cut: the last "
                         "step that still hears it whole dates it. Then it listens from +1 on, "
                         "20 times: the nT must come whole every time, as the reader marks a tag "
                         "the first time its nT comes early. The SAK, which ISO sets at +0 for "
                         "every tag, is timed the same way, for information.",
        },
    [ScoutFilterIlMf3] =
        {
            .chip = "MF3",
            .name = "MF3",
            .text = "To a tag with SAK 08, right after the first SAK, the reader sends RATS, "
                    "then selects the tag again. Later it times the tag's answers: it rejects "
                    "a tag whose nT comes in slot +6 and whose READ data comes in slot +1, if "
                    "the tag also NAKed the RATS. MF-3 (CUID) and some OTP (FUID) blanks "
                    "answer so; the others differ in at least one.\n"
                    "The app spots the RATS. Its emulation sends the nT at +0, so MF3 lets it by.",
            .test_text = "The app takes the nT's slot from OTP 2, sends RATS 3 times, then READ "
                         "with no AUTH, so no key is needed: the clones MF3 rejects NAK it in "
                         "slot +1, where their READ data comes. Caught when the nT is within a "
                         "slot of +6, the NAK 4 in +1, and a RATS got a NAK. MF3 sends no RATS "
                         "to a tag whose SAK isn't 08: unknown.\n"
                         "From Proxmark3 timings of 14 tags; a tag with its NAK and READ data "
                         "in different slots is misjudged.",
        },
    [ScoutFilterIlTp] =
        {
            .chip = "TP",
            .name = "TP",
            .text = "Beta: worked out from one reader's traces.\n"
                    "The reader keeps a counter for each tag. Each time it lets the tag in, it "
                    "writes a new value to the tag, encrypted, and next time reads it back: a "
                    "tag with an old value is rejected.\n"
                    "With TP on, the reader runs no other filter: its first frame after the "
                    "select is an AUTH to sector 14, 3.9 ms after the SAK, where every other "
                    "setting sends a REQA at least. The app spots TP by that, with a SAK 08 "
                    "dump. A reader that goes straight to AUTH elsewhere or at another time "
                    "leaves TP at ?: it may have no filters.\n"
                    "The app lets no AUTH through until a select starts with a probe (right "
                    "after the SAK, once it held an AUTH), and none once TP shows: the reader "
                    "can't write to the emulation, so Advanced scan on your tag's dump leaves "
                    "the tag as it was. With a dump of another SAK the app can't hold the "
                    "reader off.\n"
                    "No tag fails TP: a copy of the tag's current dump passes. But only the "
                    "tag used last keeps working: the reader rejects the other one.",
        },
};

// No Vizit blank has the Gen1 backdoor: the later filters target blanks that got past it
#define SCOUT_PASSES_GEN1 SCOUT_FILTER_BIT(ScoutFilterGen1)

#define SCOUT_IL_PASSES_GEN1_OTP1 \
    (SCOUT_FILTER_BIT(ScoutFilterIlGen1) | SCOUT_FILTER_BIT(ScoutFilterIlOtp1))
#define SCOUT_IL_PASSES_ALL                                            \
    (SCOUT_IL_PASSES_GEN1_OTP1 | SCOUT_FILTER_BIT(ScoutFilterIlOtp2) | \
     SCOUT_FILTER_BIT(ScoutFilterIlMf3) | SCOUT_FILTERS_DATA)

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
    // Magic tags used to get past Iron Logic readers: only OTP 2.0 fails OTP2.
    // MF3 from Proxmark3 timings and reader taps; an older FUID failed it, so OTP is starred
    {.name = "Zero",
     .alias = "Gen1",
     .origin = "",
     .reader = ScoutReaderIronLogic,
     .passes = SCOUT_FILTER_BIT(ScoutFilterIlOtp1) | SCOUT_FILTER_BIT(ScoutFilterIlOtp2) |
               SCOUT_FILTER_BIT(ScoutFilterIlMf3) | SCOUT_FILTERS_DATA},
    {.name = "OTP",
     .alias = "FUID",
     .origin = "",
     .reader = ScoutReaderIronLogic,
     .passes = SCOUT_FILTER_BIT(ScoutFilterIlGen1) | SCOUT_FILTER_BIT(ScoutFilterIlOtp2) |
               SCOUT_FILTER_BIT(ScoutFilterIlMf3) | SCOUT_FILTERS_DATA,
     .unsure = true},
    {.name = "MF-8",
     .alias = "CUID",
     .origin = "",
     .reader = ScoutReaderIronLogic,
     .passes = SCOUT_FILTER_BIT(ScoutFilterIlGen1) | SCOUT_FILTER_BIT(ScoutFilterIlOtp2) |
               SCOUT_FILTER_BIT(ScoutFilterIlMf3) | SCOUT_FILTERS_DATA},
    {.name = "OTP 2.0",
     .origin = "",
     .reader = ScoutReaderIronLogic,
     .passes = SCOUT_IL_PASSES_GEN1_OTP1 | SCOUT_FILTER_BIT(ScoutFilterIlMf3) |
               SCOUT_FILTERS_DATA},
    {.name = "MF-3",
     .alias = "CUID",
     .origin = "",
     .reader = ScoutReaderIronLogic,
     .passes = SCOUT_IL_PASSES_GEN1_OTP1 | SCOUT_FILTER_BIT(ScoutFilterIlOtp2) |
               SCOUT_FILTERS_DATA},
    {.name = "MF-3.2",
     .alias = "CUID static nonce",
     .origin = "",
     .reader = ScoutReaderIronLogic,
     .passes = SCOUT_IL_PASSES_ALL},
    {.name = "MF-4", .origin = "", .reader = ScoutReaderIronLogic, .passes = SCOUT_IL_PASSES_ALL},
    {.name = "Gen4", .origin = "", .reader = ScoutReaderIronLogic, .passes = SCOUT_IL_PASSES_ALL},
};

const size_t scout_kb_blanks_count = sizeof(scout_kb_blanks) / sizeof(scout_kb_blanks[0]);

const char* const scout_kb_other_text =
    "Commands the reader sent the emulated tag outside the usual flow: read, password and "
    "version for Vizit, select, HALT and AUTH for Iron Logic. A filter this app does not know yet "
    "would show up here.";

const char* const scout_kb_like_text =
    "Tags that pass and fail the same filters as this one. Only the filters it passed or "
    "failed in every run count: a ? or a 2/3 leaves the filter out.";

const char* const scout_kb_uid_text =
    "Beta: worked out from two traces.\n"
    "The reader took the tag's UID and asked for nothing more in 10 s: no password, no key, no "
    "filter.\n"
    "Door opened? The UID is enough: any blank of the same card type that "
    "takes it should work.\n"
    "Didn't open? The UID isn't enrolled, or the reader wants another card type. It may still run "
    "filters on a tag it wants.\n"
    "Scan reader's sample is enrolled nowhere, so it opens nothing: use Advanced scan with your "
    "tag's dump.\n"
    "A Flipper taken away right after the select looks the same: hold it there until DONE.";

const char* const scout_kb_about_text =
    "Emulates a key from a .nfc dump and shows which anti-clone filters the reader runs on it, "
    "then the tags that pass them.\n\n"
    "Ultralight dumps: Vizit readers.\n"
    "Classic dumps: Iron Logic readers.\n"
    "The dump file is never changed.\n\n"
    "Test tag runs a reader's filters on a tag and shows which ones catch it. Like the reader, "
    "Vizit's OTP write test writes zeros to page 3 and puts the old value back if it changed, or "
    "may have; nothing else is written. "
    "Iron Logic's OTP 2 and MF3 send AUTH, RATS and READ only to see how the tag answers.\n\n"
    "by mishamyte";

bool scout_kb_blank_fits(const ScoutBlank* blank, ScoutReader reader, uint32_t found) {
    return blank->reader == reader && (found & ~blank->passes) == 0;
}

bool scout_kb_blank_behaves(
    const ScoutBlank* blank,
    ScoutReader reader,
    uint32_t passed,
    uint32_t caught) {
    return scout_kb_blank_fits(blank, reader, passed) && (caught & blank->passes) == 0;
}

size_t scout_kb_count_behaving(ScoutReader reader, uint32_t passed, uint32_t caught) {
    size_t count = 0;
    for(size_t i = 0; i < scout_kb_blanks_count; i++) {
        count += scout_kb_blank_behaves(&scout_kb_blanks[i], reader, passed, caught);
    }
    return count;
}

void scout_kb_chips_cat(char* out, size_t size, uint32_t filters, uint32_t marked) {
    size_t len = strlen(out);
    const char* separator = "";
    for(size_t i = 0; i < ScoutFilterCount && len < size; i++) {
        if(!(filters & SCOUT_FILTER_BIT(i))) continue;
        len += snprintf(
            out + len,
            size - len,
            "%s%s%s",
            separator,
            scout_kb_filters[i].chip,
            marked & SCOUT_FILTER_BIT(i) ? "?" : "");
        separator = " ";
    }
}

size_t scout_kb_nth_fitting(ScoutReader reader, uint32_t found, size_t n) {
    for(size_t i = 0; i < scout_kb_blanks_count; i++) {
        if(scout_kb_blank_fits(&scout_kb_blanks[i], reader, found) && !n--) return i;
    }
    return scout_kb_blanks_count;
}

size_t scout_kb_count_fitting(ScoutReader reader, uint32_t found) {
    return scout_kb_count_behaving(reader, found, 0);
}
