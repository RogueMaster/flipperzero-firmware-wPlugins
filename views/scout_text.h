#pragma once

// A titled page of text, wrapped at word boundaries and scrolled with Up and Down.

#include <gui/view.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Buffer size, terminator included: longer info is cut. */
#define SCOUT_TEXT_INFO_MAX (12U)

typedef struct ScoutText ScoutText;

ScoutText* scout_text_alloc(void);
void scout_text_free(ScoutText* text);
View* scout_text_get_view(ScoutText* text);

/** Show body (copied) under title, scrolled to the top. '\n' starts a new line. info goes to the
 *  top right: the page's answer in a word, or "". */
void scout_text_set(ScoutText* text, const char* title, const char* info, const char* body);

#ifdef __cplusplus
}
#endif
