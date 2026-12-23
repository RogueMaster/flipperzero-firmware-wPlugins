#include "dallas_test_draw.h"
#include "ink/ink.h"

#include <stdio.h>

void dallas_test_draw_result(Canvas* canvas, const DallasTestResult* r) {
    char buf[24];

    snprintf(buf, sizeof(buf), "%u read%s", r->samples_ok, r->samples_ok == 1 ? "" : "s");
    ink_header(canvas, "Dallas Tester", buf);

    snprintf(buf, sizeof(buf), "%u", r->tpdl_us);
    ink_reading(canvas, 31, buf, "us tPDL");

    snprintf(buf, sizeof(buf), "%u-%u", r->tpdl_min_us, r->tpdl_max_us);
    ink_fact(canvas, 2, 41, 72, "Range", buf);
    snprintf(buf, sizeof(buf), "%u", r->tpdl_jitter_us);
    ink_fact(canvas, 80, 41, 46, "Jitter", buf);
    snprintf(buf, sizeof(buf), "%u us", r->tpdh_us);
    ink_fact(canvas, 2, 51, 72, "tPDH", buf);

    if(r->rom_valid) {
        snprintf(buf, sizeof(buf), "Family %02X", r->rom[0]);
        ink_check(canvas, 2, 62, InkGlyphCheck, buf);
        ink_check(canvas, 75, 62, InkGlyphCheck, "CRC ok");
    } else {
        ink_check(canvas, 2, 62, InkGlyphUnknown, "Family --");
        ink_check(canvas, 75, 62, InkGlyphCross, "CRC bad");
    }
}

void dallas_test_draw_bus_fault(Canvas* canvas) {
    ink_header(canvas, "Dallas Tester", NULL);
    ink_verdict(canvas, InkGlyphCross, "Bus low", "Check contacts", NULL);
}
