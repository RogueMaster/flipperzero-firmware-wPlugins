// Minimal stand-in for the firmware headers, just enough to build vbe_plan.c on the host.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define furi_check(x)     \
    do {                  \
        if(!(x)) abort(); \
    } while(0)
