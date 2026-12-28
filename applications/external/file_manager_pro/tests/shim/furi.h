/* Host-test shim for <furi.h> (not the firmware header). */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UNUSED(x)      ((void)(x))
#define FURI_UNUSED(x) ((void)(x))

typedef int32_t FuriStatus;
#define FuriStatusOk    0
#define FuriStatusError (-1)

#define RECORD_GUI          "gui"
#define RECORD_STORAGE      "storage"
#define RECORD_NOTIFICATION "notification"

void* furi_record_open(const char* name);
void furi_record_close(const char* name);
