#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct NfcTagReader NfcTagReader;

typedef enum {
    NfcTagEventDetected,
    NfcTagEventReadOk,
    NfcTagEventReadFail,
} NfcTagEvent;

typedef void (*NfcTagCallback)(NfcTagEvent event, void* context);

NfcTagReader* nfc_tag_reader_alloc(NfcTagCallback callback, void* context);
void nfc_tag_reader_free(NfcTagReader* reader);
void nfc_tag_reader_start_scan(NfcTagReader* reader);
void nfc_tag_reader_start_read(NfcTagReader* reader);
void nfc_tag_reader_stop(NfcTagReader* reader);
bool nfc_tag_reader_copy_text(NfcTagReader* reader, char* text, size_t text_len);

#ifdef __cplusplus
}
#endif
