#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Replace 1024 one-bit discriminator samples with their exact cyclic
 * preamble-correlation scores. The input and output share one float buffer. */
bool lora_edge_correlate(float* samples, const int32_t* template_sum, unsigned template_count);
