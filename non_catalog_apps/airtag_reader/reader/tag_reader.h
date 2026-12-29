#pragma once

/**
 * Finds an NFC-A tag, reads its NDEF message and extracts the link.
 *
 * The callback runs on an NFC thread. It must not call back into the reader, only pass the event
 * on to the thread that owns the reader. That thread answers TagReaderEventDetected with
 * tag_reader_read(), and any other event with tag_reader_stop() or tag_reader_start().
 */
typedef struct TagReader TagReader;

typedef enum {
    TagReaderEventDetected, /**< A tag is in the field. */
    TagReaderEventSuccess, /**< The link is available from tag_reader_get_url(). */
    TagReaderEventLost, /**< The tag was moved away before it was read. */
    TagReaderEventNoLink, /**< The tag has no readable link. */
} TagReaderEvent;

typedef void (*TagReaderCallback)(TagReaderEvent event, void* context);

TagReader* tag_reader_alloc(void);

void tag_reader_free(TagReader* instance);

void tag_reader_set_callback(TagReader* instance, TagReaderCallback callback, void* context);

/** Start to look for a tag. Restarts the search if the reader is already running. */
void tag_reader_start(TagReader* instance);

/** Read the detected tag. Does nothing if no tag was detected since tag_reader_start(). */
void tag_reader_read(TagReader* instance);

/** Stop all activity and turn the field off. Does nothing if the reader is not running. */
void tag_reader_stop(TagReader* instance);

/** Get the link from the last successful read. */
const char* tag_reader_get_url(const TagReader* instance);
