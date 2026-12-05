#pragma once

#include "ss_types.h"

/* Stores a decoded key. The length the firmware reports is not always the width
 * of the key: some protocols pack symbols into more bits, others keep only part
 * of a long code in the key. */
void ss_capture_set_key(SsCapture* capture, uint32_t reported_bits, uint64_t key);
