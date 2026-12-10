#pragma once

// A titled page of text, wrapped at word boundaries and scrolled with Up and Down.

#include <gui/view.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ScoutText ScoutText;

ScoutText* scout_text_alloc(void);
void scout_text_free(ScoutText* text);
View* scout_text_get_view(ScoutText* text);

/** Show body (copied) under title, scrolled to the top. '\n' starts a new line. */
void scout_text_set(ScoutText* text, const char* title, const char* body);

#ifdef __cplusplus
}
#endif
