/* Decodes a PNG, JPEG or BMP file and scales it to a 24-bit BMP. No Flipper dependency. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    ConvertOk,
    ConvertUnsupported, /* not an image we know, or an unusual variant */
    ConvertInterlaced, /* Adam7 PNG */
    ConvertProgressive, /* progressive JPEG */
    ConvertTooBig,
    ConvertNoMemory,
    ConvertCorrupt,
    ConvertWriteError,
    ConvertCancelled,
} ConvertResult;

typedef struct {
    void* ctx;
    size_t (*read)(void* ctx, void* data, size_t size);
    bool (*seek)(void* ctx, uint32_t position);
    bool (*write)(void* ctx, const void* data, size_t size);
    /* Return false to cancel. */
    bool (*progress)(void* ctx, int percent);
    /* Return NULL when there is not enough memory. Released with free(). */
    void* (*alloc)(size_t size);
} ConvertIo;

/* Reads the headers only, to tell early whether the file can be converted. */
ConvertResult convert_check(const ConvertIo* io);

/* Writes a width x height BMP. The proportions are kept: without crop the whole picture is
   shown with black borders, with crop it fills the BMP and what sticks out is cut. */
ConvertResult convert_image(const ConvertIo* io, int width, int height, bool crop);
