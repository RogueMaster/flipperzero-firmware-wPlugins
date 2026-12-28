#pragma once
#include <stddef.h>
#include <stdbool.h>
void fp_secure_zero(void* ptr, size_t len);
bool fp_ct_equal(const void* a, const void* b, size_t len);
