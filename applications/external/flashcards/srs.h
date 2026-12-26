/* Wiederholungsplan: reine Logik, ohne Flipper-Abhaengigkeiten. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    CardNew = 0,
    CardLearning = 1,
    CardReview = 2,
    CardRelearning = 3,
} CardState;

typedef enum {
    GradeAgain,
    GradeHard,
    GradeGood,
    GradeEasy,
    GradeCount,
} Grade;

/* 8 Byte, wird genau so auf die SD-Karte geschrieben. */
typedef struct {
    uint16_t due; /* Review: Tag seit 1970. Lernphase: Minute (laeuft ueber). */
    uint16_t ivl; /* Intervall in Tagen */
    uint16_t ease; /* Promille, 2500 = Faktor 2,5 */
    uint8_t state; /* CardState */
    uint8_t step; /* Lernschritt */
} Srs;

typedef struct {
    uint16_t today;
    uint16_t minute;
} SrsClock;

#define SRS_EASE_START 2500
#define SRS_EASE_MIN   1300
#define SRS_IVL_MAX    9999

SrsClock srs_clock(uint32_t local_timestamp);
void srs_init(Srs* s);
bool srs_is_learning(const Srs* s);

/* Minuten, bis eine Karte in der Lernphase wieder dran ist (0 = jetzt). */
uint16_t srs_learning_wait(const Srs* s, SrsClock now);
bool srs_review_due(const Srs* s, SrsClock now);

/* random = 0 schaltet die Streuung ab. */
void srs_answer(Srs* s, Grade grade, SrsClock now, uint32_t random);

/* true, wenn "imported" zuletzt spaeter wiederholt wurde als "local". */
bool srs_is_newer(const Srs* imported, const Srs* local);
