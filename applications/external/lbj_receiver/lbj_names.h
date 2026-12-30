/**
 * English for route and station names: known names from a list, anything else
 * spelled in pinyin. Both are in a file that is installed with the app
 * (tools/make_names.py).
 */
#pragma once

#include <storage/storage.h>

/** Enough for five characters with an ending like " Loop Line" */
#define LBJ_ENGLISH_SIZE 48

typedef struct LbjNames LbjNames;

LbjNames* lbj_names_alloc(Storage* storage);
void lbj_names_free(LbjNames* names);

/**
 * @param text     GB2312, padded with spaces or zeros
 * @param length   bytes of text
 * @param english  receives ASCII; a character that is not known comes out as '?'
 * @return false if the file is missing or the name is blank, english is then empty
 */
bool lbj_names_get(
    LbjNames* names,
    const uint8_t* text,
    uint8_t length,
    char english[LBJ_ENGLISH_SIZE]);
