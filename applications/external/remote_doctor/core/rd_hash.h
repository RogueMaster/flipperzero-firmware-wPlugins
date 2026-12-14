#pragma once

#include <stddef.h>
#include <stdint.h>

/* FNV-1a: small, fast and stable across builds, so a fingerprint means the same
 * thing every time. Not for security. */
#define RD_HASH_START 2166136261UL

uint32_t rd_hash_byte(uint32_t hash, uint8_t byte);
uint32_t rd_hash_bytes(uint32_t hash, const void* data, size_t size);
