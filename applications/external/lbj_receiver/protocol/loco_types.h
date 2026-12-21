/** Locomotive type codes as sent in the LBJ extended message. */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Type name in Latin letters for a 3 digit type code, NULL if not known. */
const char* lbj_loco_type_name(uint16_t code);

/**
 * "23900931" -> "HXD3C-0931". An unknown type is written as "#239-0931".
 * @param loco  8 digits: type code and road number
 */
void lbj_loco_format(const char* loco, char* text, size_t size);

#ifdef __cplusplus
}
#endif
