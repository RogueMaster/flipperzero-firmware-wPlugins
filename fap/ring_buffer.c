/**
 * A ring buffer.  This is a circular buffer that can be used to store data until a
 * delimiter is found, at which point the line can be extracted.  The ring buffer is a
 * fixed size and will overwrite old data if the buffer is full.
 * 
 * @author CodeAllNight
*/

#include <furi.h>

/** 
 * The size of the ring buffer.  This is the maximum number of bytes that can be stored in the
 * buffer.  If the buffer is full, the oldest data will be overwritten.
*/
// Longest BW16 V3 protocol line is a 512B HSBEACON (~1035B); 3072B holds nearly
// 3 full-size 512B frames back-to-back during CAPSTOP flush bursts.
static const uint32_t ring_buffer_size = 3072;

/**
 * A ring buffer.  This is used to store data received from the UART.  The data is stored in a
 * ring buffer so that it can be processed in the background while the main loop is doing other
 * things.
*/
typedef struct {
    bool has_delimiter;

    // The delimiter character
    char delimiter;

    // If true, the delimiter will be included in the extracted line
    bool include_delimiter;

    // The ring buffer. This is a circular buffer that can be used to store data until a
    // delimiter is found, at which point the line can be extracted.  The ring buffer is a
    // fixed size and will overwrite old data if the buffer is full.
    uint8_t* ring_buffer;

    // The next index to read from the ring buffer.  An empty buffer will have
    // ring_buffer_read == ring_buffer_write
    size_t ring_buffer_read;

    // The next index to write to the ring buffer
    size_t ring_buffer_write;

    FuriMutex* mutex;
} RingBuffer;

RingBuffer* ring_buffer_alloc() {
    RingBuffer* buffer = malloc(sizeof(RingBuffer));
    if(!buffer) return NULL;
    buffer->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    buffer->ring_buffer = malloc(ring_buffer_size);
    if(!buffer->mutex || !buffer->ring_buffer) {
        free(buffer->ring_buffer);
        if(buffer->mutex) furi_mutex_free(buffer->mutex);
        free(buffer);
        return NULL;
    }
    buffer->ring_buffer_read = 0;
    buffer->ring_buffer_write = 0;
    buffer->has_delimiter = false;
    buffer->include_delimiter = false;
    return buffer;
}

void ring_buffer_free(RingBuffer* buffer) {
    if(!buffer) return;
    free(buffer->ring_buffer);
    furi_mutex_free(buffer->mutex);
    free(buffer);
}

void ring_buffer_set_delimiter(RingBuffer* rb, char delimiter, bool include_delimiter) {
    if(furi_mutex_acquire(rb->mutex, FuriWaitForever) == FuriStatusOk) {
        rb->has_delimiter = true;
        rb->delimiter = delimiter;
        rb->include_delimiter = include_delimiter;
        furi_mutex_release(rb->mutex);
    }
}

size_t ring_buffer_available(RingBuffer* rb) {
    size_t available = 0;
    if(furi_mutex_acquire(rb->mutex, FuriWaitForever) == FuriStatusOk) {
        if(rb->ring_buffer_write == rb->ring_buffer_read) {
            // Empty buffer has size - 1 available bytes
            available = ring_buffer_size - 1;
        } else if(rb->ring_buffer_read > rb->ring_buffer_write) {
            // Write can go up to read - 1 (leave 1 sentinel byte to distinguish full from empty)
            available = (rb->ring_buffer_read - rb->ring_buffer_write) - 1;
        } else {
            // Write can go up to end of buffer, then from start to read - 1
            available = (ring_buffer_size - rb->ring_buffer_write) + rb->ring_buffer_read - 1;
        }

        furi_mutex_release(rb->mutex);
    }
    return available;
}

bool ring_buffer_add(RingBuffer* rb, uint8_t* data, size_t length) {
    bool hasDelim = false;

    if(furi_mutex_acquire(rb->mutex, FuriWaitForever) == FuriStatusOk) {
        for(size_t i = 0; i < length; i++) {
            // Copy the data into the ring buffer
            rb->ring_buffer[rb->ring_buffer_write] = data[i];

            // Check if the data is the delimiter
            if(rb->has_delimiter && data[i] == (uint8_t)rb->delimiter) {
                hasDelim = true;
            }

            // Update the write pointer, wrapping if necessary
            if(++rb->ring_buffer_write >= ring_buffer_size) {
                rb->ring_buffer_write = 0;
            }

            // Check if the buffer is full
            if(rb->ring_buffer_write == rb->ring_buffer_read) {
                // ERROR: buffer is full, discard oldest byte (read index)
                if(++rb->ring_buffer_read >= ring_buffer_size) {
                    rb->ring_buffer_read = 0;
                }
            }
        }

        furi_mutex_release(rb->mutex);
    }

    return hasDelim;
}

size_t ring_buffer_find_delim(RingBuffer* rb) {
    size_t index = FURI_STRING_FAILURE;

    if(furi_mutex_acquire(rb->mutex, FuriWaitForever) == FuriStatusOk) {
        // Search for the delimiter, starting at the read index
        size_t i = rb->ring_buffer_read;

        // While the buffer is not empty and the delimiter has not been found
        while(i != rb->ring_buffer_write) {
            // Check if the current byte is the delimiter
            if(rb->has_delimiter && rb->ring_buffer[i] == (uint8_t)rb->delimiter) {
                // Found the delimiter
                index = i;
                break;
            }

            // Update the index, wrapping if necessary
            if(++i >= ring_buffer_size) {
                i = 0;
            }
        }
        furi_mutex_release(rb->mutex);
    }

    return index;
}

void ring_buffer_extract_line(RingBuffer* rb, size_t delim_index, FuriString* line) {
    if(furi_mutex_acquire(rb->mutex, FuriWaitForever) == FuriStatusOk) {
        if(delim_index >= rb->ring_buffer_read) {
            // line is in one chunk (including empty line when delim_index == ring_buffer_read)
            furi_string_set_strn(
                line,
                (char*)&rb->ring_buffer[rb->ring_buffer_read],
                delim_index - rb->ring_buffer_read + (rb->include_delimiter ? 1 : 0));
        } else {
            // line is split across the buffer wrap, so we need to copy it in two chunks
            // first chunk is from read index to end of buffer
            furi_string_set_strn(
                line,
                (char*)&rb->ring_buffer[rb->ring_buffer_read],
                ring_buffer_size - rb->ring_buffer_read);

            // second chunk is from start of buffer to delimiter
            for(size_t i = 0; i < delim_index; i++) {
                furi_string_push_back(line, (char)rb->ring_buffer[i]);
            }

            // add the delimiter if required
            if(rb->include_delimiter) {
                furi_string_push_back(line, (char)rb->ring_buffer[delim_index]);
            }
        }

        // update the buffer read pointer, wrapping if necessary
        rb->ring_buffer_read = delim_index + 1;
        if(rb->ring_buffer_read >= ring_buffer_size) {
            rb->ring_buffer_read = 0;
        }

        furi_mutex_release(rb->mutex);
    }
}

bool ring_buffer_read(RingBuffer* rb, FuriString* text) {
    bool read = false;
    if(furi_mutex_acquire(rb->mutex, FuriWaitForever) == FuriStatusOk) {
        if(rb->ring_buffer_read < rb->ring_buffer_write) {
            furi_string_set_strn(
                text,
                (char*)&rb->ring_buffer[rb->ring_buffer_read],
                rb->ring_buffer_write - rb->ring_buffer_read);
            rb->ring_buffer_read = rb->ring_buffer_write;
            read = true;
        } else if(rb->ring_buffer_read > rb->ring_buffer_write) {
            furi_string_set_strn(
                text,
                (char*)&rb->ring_buffer[rb->ring_buffer_read],
                ring_buffer_size - rb->ring_buffer_read);
            rb->ring_buffer_read = 0;
            read = true;
        }

        furi_mutex_release(rb->mutex);
    }
    return read;
}

void ring_buffer_clear(RingBuffer* rb) {
    if(furi_mutex_acquire(rb->mutex, FuriWaitForever) == FuriStatusOk) {
        rb->ring_buffer_read = 0;
        rb->ring_buffer_write = 0;
        furi_mutex_release(rb->mutex);
    }
}
