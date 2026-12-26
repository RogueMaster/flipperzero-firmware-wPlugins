#include "srs.h"

#define ROLLOVER_SECONDS (4 * 3600) /* Ein neuer Lerntag beginnt um 4 Uhr. */

static const uint8_t learn_minutes[] = {1, 10};
static const uint8_t relearn_minutes[] = {10};

SrsClock srs_clock(uint32_t ts) {
    SrsClock c;
    c.today = (uint16_t)((ts - ROLLOVER_SECONDS) / 86400);
    c.minute = (uint16_t)(ts / 60);
    return c;
}

void srs_init(Srs* s) {
    s->due = 0;
    s->ivl = 0;
    s->ease = SRS_EASE_START;
    s->state = CardNew;
    s->step = 0;
}

bool srs_is_learning(const Srs* s) {
    return s->state == CardLearning || s->state == CardRelearning;
}

uint16_t srs_learning_wait(const Srs* s, SrsClock now) {
    /* Lernschritte dauern hoechstens 10 Minuten. Alles, was weiter entfernt
       aussieht, ist ein Ueberlauf des Minutenzaehlers und damit faellig. */
    uint16_t wait = (uint16_t)(s->due - now.minute);
    return wait <= 15 ? wait : 0;
}

bool srs_review_due(const Srs* s, SrsClock now) {
    return s->state == CardReview && s->due <= now.today;
}

static uint32_t max_u32(uint32_t a, uint32_t b) {
    return a > b ? a : b;
}

static void schedule_review(Srs* s, uint32_t ivl, SrsClock now, uint32_t random) {
    if(random && ivl >= 3) {
        uint32_t span = max_u32(1, ivl / 20);
        ivl = ivl - span + random % (2 * span + 1);
    }
    if(ivl < 1) ivl = 1;
    if(ivl > SRS_IVL_MAX) ivl = SRS_IVL_MAX;
    s->ivl = (uint16_t)ivl;
    s->due = (uint16_t)(now.today + ivl);
    s->state = CardReview;
    s->step = 0;
}

static void answer_learning(Srs* s, Grade grade, SrsClock now, uint32_t random) {
    const bool relearning = s->state == CardRelearning;
    const uint8_t* steps = relearning ? relearn_minutes : learn_minutes;
    const uint8_t count = relearning ? sizeof(relearn_minutes) : sizeof(learn_minutes);
    if(s->step >= count) s->step = count - 1;

    uint8_t wait = steps[s->step];
    switch(grade) {
    case GradeAgain:
        s->step = 0;
        wait = steps[0];
        break;
    case GradeHard:
        if(!relearning && s->step == 0) wait = 5;
        break;
    case GradeGood:
        s->step++;
        if(s->step >= count) {
            schedule_review(s, relearning ? max_u32(1, s->ivl) : 1, now, random);
            return;
        }
        wait = steps[s->step];
        break;
    default:
        schedule_review(s, relearning ? (uint32_t)s->ivl + 1 : 4, now, random);
        return;
    }
    if(!relearning) s->state = CardLearning;
    s->due = (uint16_t)(now.minute + wait);
}

static void answer_review(Srs* s, Grade grade, SrsClock now, uint32_t random) {
    const uint32_t ivl = max_u32(1, s->ivl);
    const uint32_t late = now.today > s->due ? now.today - s->due : 0;
    const uint32_t ease = max_u32(SRS_EASE_MIN, s->ease);

    if(grade == GradeAgain) {
        s->ease = (uint16_t)max_u32(SRS_EASE_MIN, ease - 200);
        s->ivl = (uint16_t)max_u32(1, ivl / 4);
        s->state = CardRelearning;
        s->step = 0;
        s->due = (uint16_t)(now.minute + relearn_minutes[0]);
        return;
    }

    const uint32_t hard = max_u32(ivl + 1, ivl * 12 / 10);
    const uint32_t good = max_u32(hard + 1, (ivl + late / 2) * ease / 1000);
    const uint32_t easy = max_u32(good + 1, (ivl + late) * ease / 1000 * 13 / 10);
    uint32_t next = good;
    uint32_t new_ease = ease;
    if(grade == GradeHard) {
        next = hard;
        new_ease = max_u32(SRS_EASE_MIN, ease - 150);
    } else if(grade == GradeEasy) {
        next = easy;
        new_ease = ease + 150;
    }
    s->ease = (uint16_t)(new_ease > 9000 ? 9000 : new_ease);
    schedule_review(s, next, now, random);
}

void srs_answer(Srs* s, Grade grade, SrsClock now, uint32_t random) {
    if(s->state == CardReview) {
        answer_review(s, grade, now, random);
    } else {
        answer_learning(s, grade, now, random);
    }
}

bool srs_is_newer(const Srs* imported, const Srs* local) {
    if(imported->state == CardNew) return false;
    if(local->state == CardNew) return true;
    if(imported->state != CardReview || local->state != CardReview) return false;
    return (int32_t)imported->due - imported->ivl > (int32_t)local->due - local->ivl;
}
