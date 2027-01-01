#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "../page_rotation.h"
int main(void) {
    NlpPageRotation p;
    nlp_page_init(&p, 100);
    assert(p.page == 0 && p.automatic);
    nlp_page_event(&p, 8099, NlpPageTick);
    assert(p.page == 0);
    nlp_page_event(&p, 8100, NlpPageTick);
    assert(p.page == 1);
    nlp_page_event(&p, 16100, NlpPageTick);
    assert(p.page == 2);
    nlp_page_event(&p, 24100, NlpPageTick);
    assert(p.page == 3);
    nlp_page_event(&p, 32100, NlpPageTick);
    assert(p.page == 0);
    nlp_page_event(&p, 34000, NlpPageNext);
    assert(p.page == 1);
    nlp_page_event(&p, 41999, NlpPageTick);
    assert(p.page == 1);
    nlp_page_event(&p, 42000, NlpPageTick);
    assert(p.page == 2);
    nlp_page_event(&p, 42100, NlpPageToggle);
    assert(!p.automatic && p.page == 2);
    nlp_page_event(&p, 90000, NlpPageTick);
    assert(p.page == 2);
    nlp_page_event(&p, 91000, NlpPageNext);
    assert(p.page == 3 && !p.automatic);
    nlp_page_event(&p, 92000, NlpPageToggle);
    assert(p.page == 3 && p.automatic);
    nlp_page_event(&p, 99999, NlpPageTick);
    assert(p.page == 3);
    nlp_page_event(&p, 100000, NlpPageTick);
    assert(p.page == 0);
    nlp_page_event(&p, 200000, NlpPageTick);
    assert(p.page == 1); // No catch-up burst.
    nlp_page_restart(&p, 200100);
    assert(p.page == 1 && p.automatic);
    nlp_page_event(&p, 208099, NlpPageTick);
    assert(p.page == 1);
    nlp_page_event(&p, 208100, NlpPageTick);
    assert(p.page == 2);
    nlp_page_init(&p, UINT32_MAX - 4000u);
    nlp_page_event(&p, 3998u, NlpPageTick);
    assert(p.page == 0);
    nlp_page_event(&p, 3999u, NlpPageTick);
    assert(p.page == 1);
    puts(
        "PASS: four-page cycle, manual next, timer restart, hold/resume, no catch-up burst, uint32 wrap");
    return 0;
}
