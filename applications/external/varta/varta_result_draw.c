#include "varta_result_draw.h"

#include <string.h>

void varta_result_draw(Canvas* canvas, const VartaResult* result) {
    char line1[sizeof(result->detail)];
    strlcpy(line1, result->detail, sizeof(line1));

    char* line2 = strchr(line1, '\n');
    if(line2) *line2++ = '\0';

    ink_header(canvas, result->header, result->info);
    ink_verdict(canvas, result->glyph, result->title, line1, line2);
    ink_keys(canvas, result->left.label, result->ok.label, result->right.label);
}
