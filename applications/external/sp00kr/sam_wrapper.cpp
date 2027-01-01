#include "sam_wrapper.h"
#include "stm32_sam.h"

extern "C" void
    sam_speak_word(const char* text, uint8_t pitch, uint8_t speed, uint8_t mouth, uint8_t throat) {
    if(!text || text[0] == '\0') return;

    STM32SAM sam;
    sam.begin();
    sam.setVoice(pitch, speed, mouth, throat);
    sam.say(text);
}
