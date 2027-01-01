#ifndef NLP_PAGE_ROTATION_H
#define NLP_PAGE_ROTATION_H
#include <stdbool.h>
#include <stdint.h>
#define NLP_PAGE_COUNT     4u
#define NLP_PAGE_PERIOD_MS 8000u

typedef struct {
    volatile uint8_t page;
    volatile bool automatic;
    uint32_t changed_at;
} NlpPageRotation;

typedef enum {
    NlpPageTick,
    NlpPageNext,
    NlpPageToggle
} NlpPageEvent;

static inline void nlp_page_init(NlpPageRotation* p, uint32_t now) {
    p->page = 0;
    p->automatic = true;
    p->changed_at = now;
}

static inline void nlp_page_restart(NlpPageRotation* p, uint32_t now) {
    p->changed_at = now;
}

static inline void nlp_page_event(NlpPageRotation* p, uint32_t now, NlpPageEvent event) {
    if(event == NlpPageToggle) {
        p->automatic = !p->automatic;
        p->changed_at = now;
    } else if(
        event == NlpPageNext || (event == NlpPageTick && p->automatic &&
                                 (uint32_t)(now - p->changed_at) >= NLP_PAGE_PERIOD_MS)) {
        p->page = (p->page + 1u) % NLP_PAGE_COUNT;
        p->changed_at = now;
    }
}
#endif
