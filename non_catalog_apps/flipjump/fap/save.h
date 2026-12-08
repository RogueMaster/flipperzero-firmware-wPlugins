#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t high;
    uint32_t coins;
    bool sound_on;
    bool vibro_on;
    uint8_t skin;
    uint32_t owned;
} SaveData;

void save_load(SaveData* d);
void save_write(const SaveData* d);
