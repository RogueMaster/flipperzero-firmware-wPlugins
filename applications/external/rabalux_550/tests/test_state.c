// Runs on a computer, see the README
#include "rabalux_proto.h"
#include "rabalux_state.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
#define CHECK(cond)                                        \
    do {                                                   \
        if(!(cond)) {                                      \
            printf("FAIL line %d: %s\n", __LINE__, #cond); \
            failures++;                                    \
        }                                                  \
    } while(0)

static RabaluxState state;

// Finds a button by its name, so the test also checks the indexes in rabalux_state.c
static uint8_t button(const char* name) {
    for(uint8_t i = 0; i < RABALUX_BUTTON_COUNT; i++) {
        if(!strcmp(rabalux_button_name(i), name)) return i;
    }
    printf("FAIL no button %s\n", name);
    failures++;
    return 0;
}

static void press(const char* name, int times) {
    while(times--) {
        rabalux_state_update(&state, button(name));
        CHECK(rabalux_state_is_valid(&state));
    }
}

static bool title_is(const char* name, const char* expected) {
    char text[20];
    rabalux_state_title(&state, button(name), text, sizeof(text));
    if(strcmp(text, expected)) printf("got \"%s\", expected \"%s\"\n", text, expected);
    return !strcmp(text, expected);
}

int main(void) {
    rabalux_state_reset(&state);
    CHECK(rabalux_state_is_valid(&state));
    for(uint8_t i = 0; i < RABALUX_BUTTON_COUNT; i++) {
        const char* name = rabalux_button_name(i);
        CHECK(title_is(name, name)); // Nothing is known yet
    }

    // Brightness is known after reaching an end, wherever it started
    press("Dim -", 3);
    CHECK(title_is("Dim -", "Dim -"));
    press("Dim -", 1);
    CHECK(title_is("Dim -", "Dim - 1/5?"));
    press("Dim -", 1); // Stops there
    press("Dim +", 2);
    CHECK(title_is("Dim +", "Dim + 3/5?"));
    press("Dim +", 9);
    CHECK(title_is("Dim +", "Dim + 5/5?"));
    CHECK(title_is("Speed +", "Speed +"));

    press("Speed +", 5);
    CHECK(title_is("Speed -", "Speed - 6/6?"));
    press("Speed -", 2);
    CHECK(title_is("Speed +", "Speed + 4/6?"));

    // Modes are known after a color, and after Auto followed by Mode + or -
    press("Mode +", 3);
    CHECK(title_is("Mode +", "Mode +"));
    static const char* const colors[] = {
        "Red",
        "Green",
        "Dark blue",
        "Orange",
        "Light green",
        "Blue",
        "White",
        "Yellow",
        "Light blue",
        "Pink",
        "Purple"};
    for(uint8_t i = 0; i < 11; i++) {
        press(colors[i], 1);
        CHECK(state.mode == i + 1);
    }
    press("Mode +", 1);
    CHECK(title_is("Mode +", "Mode + 12?"));
    press("Orange", 1);
    press("Mode -", 1);
    CHECK(title_is("Mode -", "Mode - 3?"));
    press("Auto", 1);
    CHECK(title_is("Mode +", "Mode +"));
    press("Mode +", 1);
    CHECK(title_is("Mode +", "Mode + 1?"));
    press("Orange", 1);
    CHECK(title_is("Mode +", "Mode + 4?"));
    press("Mode -", 4); // 3, 2, 1, 19
    CHECK(title_is("Mode -", "Mode - 19?"));
    press("Mode +", 1);
    CHECK(title_is("Mode +", "Mode + 1?"));
    press("Auto", 1);
    press("Mode -", 1);
    CHECK(title_is("Mode -", "Mode - 19?"));

    // Everything stays the same when the lamp is turned off and on
    press("Off", 1);
    press("On", 1);
    CHECK(title_is("Mode +", "Mode + 19?"));
    CHECK(title_is("Dim +", "Dim + 5/5?"));
    CHECK(title_is("Speed +", "Speed + 4/6?"));

    // A lamp that is off may or may not react
    press("Off", 1);
    press("Dim -", 1);
    press("Mode +", 1);
    press("On", 1);
    CHECK(title_is("Dim -", "Dim -"));
    CHECK(title_is("Mode +", "Mode +"));

    press("Red", 1);
    press("Mode +", 2);
    press("Music", 1);
    press("Mode +", 1);
    CHECK(title_is("Mode +", "Mode +"));

    // Damaged settings
    state.mode = RABALUX_MODES + 1;
    CHECK(!rabalux_state_is_valid(&state));
    rabalux_state_reset(&state);
    state.speed.max = RABALUX_SPEED_LEVELS + 1;
    CHECK(!rabalux_state_is_valid(&state));
    rabalux_state_reset(&state);
    state.brightness.min = 0;
    CHECK(!rabalux_state_is_valid(&state));

    printf(failures ? "%d FAILED\n" : "all tests passed\n", failures);
    return failures != 0;
}
