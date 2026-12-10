#pragma once

#include "include/app/dwi_app.h"
#include "include/domain/dwi_progress.h"

typedef enum {
    DwiStrGenerate,
    DwiStrSettings,
    DwiStrAbout,
    DwiStrLanguage,
    DwiStrSource,
    DwiStrMash,
    DwiStrPoint,
    DwiStrListening,
    DwiStrAgain,
    DwiStrAboutBody,
    DwiStrCorpusError,
    DwiStrNoCorpus,
    DwiStrLine,
    DwiStrRadioBusy,
    DwiStrBadHeader,
    DwiStrMissingSection,
    DwiStrShortColumn,
    DwiStrTooMany,
    DwiStrBadText,
    DwiStrTooLong,
    DwiStrNotInvariant,
    DwiStrCount
} DwiStr;

_Static_assert(
    DwiStrListening - DwiStrMash == DwiSourceSubGhz &&
        DwiStrPoint - DwiStrMash == DwiSourceInfrared,
    "the prompt strings must follow the DwiSource order");

extern const SceneManagerHandlers dwi_scene_handlers;

/* Looks the string up in the language chosen in the settings. */
const char* dwi_str(const DwiApp* app, DwiStr id);

void dwi_scene_generate_on_enter(void* context);
bool dwi_scene_generate_on_event(void* context, SceneManagerEvent event);
void dwi_scene_generate_on_exit(void* context);
