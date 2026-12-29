#include "gps_answer.h"

#include <furi.h>

// All places that show GPS read this one table, so they cannot contradict each other
typedef struct {
    InkGlyph glyph;
    bool waiting; // a moving bar in place of the glyph
    const char* brief;
    const char* title;
    const char* line1;
    const char* line2;
} SubGhzGpsAnswer;

static const SubGhzGpsAnswer answers[SubGhzGpsStateCount] = {
    [SubGhzGpsStateOff] =
        {InkGlyphNone, false, "GPS off", "GPS is off", "Signals are stored", "without a position"},
    [SubGhzGpsStateFailed] =
        {InkGlyphCross,
         false,
         "GPS failed",
         "GPS did not start",
         "Restart the app. If that",
         "fails, reinstall it"},
    // %u is the pin the module sends to
    [SubGhzGpsStateWaiting] =
        {InkGlyphNone, true, "Waiting", "Waiting for data", "Module TX goes to pin %u", NULL},
    [SubGhzGpsStateNoData] =
        {InkGlyphCross,
         false,
         "No data",
         "No data",
         "Check power and wires:",
         "module TX to pin %u"},
    [SubGhzGpsStateUnreadable] =
        {InkGlyphUnknown,
         false,
         "Bad data",
         "Can't read the data",
         "The module may use",
         "another baud or Ubox"},
    [SubGhzGpsStateSearching] =
        {InkGlyphNone, true, "Searching", "Looking for satellites", "Best outside, open sky", NULL},
    [SubGhzGpsStateNoPhone] =
        {InkGlyphCross,
         false,
         "No phone",
         "No phone",
         "Connect the Flipper",
         "in the qUnleashed app"},
    [SubGhzGpsStatePhoneQuiet] =
        {InkGlyphNone, true, "Waiting", "Waiting for the phone", "Open the qUnleashed app", NULL},
    [SubGhzGpsStatePhoneDenied] =
        {InkGlyphCross,
         false,
         "Not allowed",
         "Not allowed",
         "Let qUnleashed use",
         "the phone's location"},
    [SubGhzGpsStatePhoneDisabled] =
        {InkGlyphCross,
         false,
         "Location off",
         "Location is off",
         "Turn it on in the",
         "phone's settings"},
    [SubGhzGpsStatePhoneUnsupported] =
        {InkGlyphCross,
         false,
         "No location",
         "No location",
         "This phone gives none.",
         "Try a GPS module"},
    [SubGhzGpsStateReady] = {InkGlyphCheck, false, "GPS on", "Position found", NULL, NULL},
};

const char* subghz_gps_answer_title(SubGhzGpsState state) {
    return answers[state].title;
}

void subghz_gps_answer_brief(const SubGhzGpsReport* report, char* out, size_t size) {
    if((report->state == SubGhzGpsStateReady) && (report->satellites > 0)) {
        snprintf(out, size, "%d sats", report->satellites);
    } else {
        strlcpy(out, answers[report->state].brief, size);
    }
}

bool subghz_gps_answer_is_waiting(SubGhzGpsState state) {
    return answers[state].waiting;
}

void subghz_gps_answer_draw(
    Canvas* canvas,
    const SubGhzGpsReport* report,
    const SubGhzGpsSource* source) {
    const SubGhzGpsAnswer* answer = &answers[report->state];
    const char* title = answer->title;
    const char* line1 = answer->line1;
    const char* line2 = answer->line2;
    char text1[32];
    char text2[32];
    const bool ubox = source->protocol == SubGhzGpsProtocolUbox;
    const unsigned pin = (source->pins == SubGhzGpsPinsLpuart) ? 16 : 14;

    switch(report->state) {
    case SubGhzGpsStateReady:
        snprintf(
            text2,
            sizeof(text2),
            "%.4f, %.4f",
            (double)report->here.latitude,
            (double)report->here.longitude);
        line1 = text2;
        if(report->satellites > 0) {
            snprintf(text1, sizeof(text1), "%d satellites", report->satellites);
            line1 = text1;
            line2 = text2;
        }
        break;
    case SubGhzGpsStateWaiting:
        snprintf(text1, sizeof(text1), line1, pin);
        line1 = text1;
        break;
    case SubGhzGpsStateNoData:
        snprintf(text2, sizeof(text2), line2, pin);
        line2 = text2;
        break;
    case SubGhzGpsStateUnreadable:
        if(ubox) line2 = "another baud or NMEA";
        break;
    case SubGhzGpsStateSearching:
        if(ubox && (report->satellites < 0)) {
            title = "No NAV-PVT yet";
            line1 = "Turn it on in the module";
        }
        break;
    default:
        break;
    }

    if(answer->waiting) {
        ink_verdict_text(canvas, 2, 124, title, NULL, line1);
        ink_busy(canvas, 2, 30, 124, furi_get_tick() / 100);
    } else {
        ink_verdict(canvas, answer->glyph, title, line1, line2);
    }
}
