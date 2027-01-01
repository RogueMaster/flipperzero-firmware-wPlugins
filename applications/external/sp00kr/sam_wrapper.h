#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void sam_speak_word(const char* text, uint8_t pitch, uint8_t speed, uint8_t mouth, uint8_t throat);

#ifdef __cplusplus
}
#endif
