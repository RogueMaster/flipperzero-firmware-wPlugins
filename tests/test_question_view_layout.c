#include "include/ui/question_view.h"
#include <assert.h>
#include <string.h>

int main(void) {
    char buf[256];
    LineSlices slices;

    qview_wrap("", 21u, buf, sizeof(buf), &slices);
    assert(slices.count == 0u);

    qview_wrap("Hello world", 21u, buf, sizeof(buf), &slices);
    assert(slices.count == 1u);
    assert(strcmp(slices.lines[0], "Hello world") == 0);

    qview_wrap("This is a longer string that needs to wrap across lines", 21u, buf, sizeof(buf),
               &slices);
    for (uint8_t i = 0u; i < slices.count; ++i) {
        assert(strlen(slices.lines[i]) <= 21u);
    }
    char joined[128];
    joined[0] = '\0';
    for (uint8_t i = 0u; i < slices.count; ++i) {
        if (i > 0u)
            strcat(joined, " ");
        strcat(joined, slices.lines[i]);
    }
    assert(strcmp(joined, "This is a longer string that needs to wrap across lines") == 0);

    /* A single word longer than max_cols must be hard-broken at the boundary. */
    qview_wrap("Supercalifragilisticexpialidocious", 10u, buf, sizeof(buf), &slices);
    assert(slices.count == 4u);
    assert(strcmp(slices.lines[0], "Supercalif") == 0);
    assert(strcmp(slices.lines[1], "ragilistic") == 0);
    assert(strcmp(slices.lines[2], "expialidoc") == 0);
    assert(strcmp(slices.lines[3], "ious") == 0);

    /* The buffer must hold every slice plus its terminator, and not one byte less. */
    qview_wrap("Hello world", 21u, buf, 12u, &slices);
    assert(slices.count == 1u);
    qview_wrap("Hello world", 21u, buf, 11u, &slices);
    assert(slices.count == 0u);

    /* Spaces trailing a slice must not produce an empty slice. */
    qview_wrap("ab ", 2u, buf, sizeof(buf), &slices);
    assert(slices.count == 1u);
    assert(strcmp(slices.lines[0], "ab") == 0);

    char many[128];
    many[0] = '\0';
    for (uint8_t i = 0u; i < 40u; ++i) {
        strcat(many, "a ");
    }
    qview_wrap(many, 1u, buf, sizeof(buf), &slices);
    assert(slices.count == QVIEW_MAX_LINES);

    return 0;
}
