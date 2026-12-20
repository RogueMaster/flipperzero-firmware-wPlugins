#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t* buffer;
    size_t capacity;
    size_t offset;
} SeaderDerWriter;

SeaderDerWriter seader_der_writer(uint8_t* buffer, size_t capacity);
bool seader_der_bytes(SeaderDerWriter* writer, uint16_t tag, const uint8_t* bytes, size_t len);
bool seader_der_wrap(SeaderDerWriter* writer, uint16_t tag, size_t from);
