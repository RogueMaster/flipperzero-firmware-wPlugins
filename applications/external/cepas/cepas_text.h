#pragma once

#include "cepas.h"

#define CEPAS_INFO_SIZE     512
#define CEPAS_RAW_TEXT_SIZE 2048
#define CEPAS_NAME_SIZE     22 /* longest file name, as in the stock NFC app */

/* "19 Mar 2020" */
void cepas_format_date(uint32_t wallclock, char* out, size_t out_size);
/* "16:41" */
void cepas_format_time(uint32_t wallclock, char* out, size_t out_size);

/* Card Info page, in the markup of the firmware's text scroll element. saved is when the card
 * was saved, or "". */
void cepas_format_info(
    const CepasCard* card,
    bool expired,
    const char* saved,
    char* out,
    size_t out_size);

/* Hex dump, 8 bytes per row. */
void cepas_format_raw(const CepasCard* card, char* out, size_t out_size);

/* "CEPAS_9012", or "CEPAS_9012_<suffix>" when suffix is not 0. */
void cepas_default_name(const CepasCard* card, unsigned suffix, char* out, size_t out_size);
/* What is wrong with a file name, or NULL. */
const char* cepas_name_error(const char* name);
