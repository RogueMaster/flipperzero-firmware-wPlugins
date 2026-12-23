#include "display.h"

DisplayLight display_light(Mode mode, bool backlight) {
    switch(mode) {
    case ModeMain:
    case ModeVoice:
    case ModeNoLink:
    case ModeVoiceCut:
        return backlight ? DisplayLightOn : DisplayLightAuto;
    case ModeStopped:
        break;
    }

    return DisplayLightOff;
}
