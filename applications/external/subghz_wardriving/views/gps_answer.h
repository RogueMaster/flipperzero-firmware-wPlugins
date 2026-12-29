#pragma once

#include "../ink/ink.h"
#include "../helpers/subghz_wardriving_gps.h"

/** Which source is set, for the texts that name its pin or its speed */
typedef struct {
    SubGhzGpsProtocol protocol;
    uint32_t baudrate;
    SubGhzGpsPins pins;
} SubGhzGpsSource;

/** One line, for the start menu */
const char* subghz_gps_answer_title(SubGhzGpsState state);

/** A word or two, for the header of the list. "7 sats" when ready */
void subghz_gps_answer_brief(const SubGhzGpsReport* report, char* out, size_t size);

/** GPS works on it. Not a fault, and nothing for the user to do */
bool subghz_gps_answer_is_waiting(SubGhzGpsState state);

/** What GPS does or what is wrong with it, and what helps. Between header and keys */
void subghz_gps_answer_draw(
    Canvas* canvas,
    const SubGhzGpsReport* report,
    const SubGhzGpsSource* source);
