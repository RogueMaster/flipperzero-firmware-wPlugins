#include "midi_cache_reader.h"

#include <string.h>

static MidiCacheLine* midi_cache_reader_get_line(MidiCacheReader* cache, uint32_t offset) {
    MidiCacheLine* victim = &cache->lines[0];
    for(size_t i = 0U; i < MIDI_CACHE_LINE_COUNT; i++) {
        MidiCacheLine* line = &cache->lines[i];
        if(line->valid && line->offset == offset) {
            line->last_used = ++cache->use_counter;
            return line;
        }
        if(victim->valid && (!line->valid || line->last_used < victim->last_used)) {
            victim = line;
        }
    }

    victim->valid = false;
    if(!cache->source.seek(cache->source.context, offset)) {
        return NULL;
    }

    const uint32_t available = cache->size - offset;
    const size_t wanted = available < MIDI_CACHE_LINE_SIZE ? available : MIDI_CACHE_LINE_SIZE;
    if(cache->source.read(cache->source.context, victim->data, wanted) != wanted) {
        return NULL;
    }

    victim->valid = true;
    victim->offset = offset;
    victim->length = (uint16_t)wanted;
    victim->last_used = ++cache->use_counter;
    return victim;
}

static size_t midi_cache_reader_read(void* context, uint8_t* data, size_t size) {
    MidiCacheReader* cache = context;
    size_t total = 0U;

    while(total < size && cache->position < cache->size) {
        const uint32_t line_offset = cache->position - (cache->position % MIDI_CACHE_LINE_SIZE);
        const MidiCacheLine* line = midi_cache_reader_get_line(cache, line_offset);
        if(!line) {
            break;
        }

        const size_t start = cache->position - line_offset;
        size_t chunk = line->length - start;
        if(chunk > size - total) {
            chunk = size - total;
        }
        memcpy(data + total, line->data + start, chunk);
        total += chunk;
        cache->position += chunk;
    }

    return total;
}

static bool midi_cache_reader_seek(void* context, uint32_t position) {
    MidiCacheReader* cache = context;
    if(position > cache->size) {
        return false;
    }
    cache->position = position;
    return true;
}

static uint32_t midi_cache_reader_tell(void* context) {
    const MidiCacheReader* cache = context;
    return cache->position;
}

static bool midi_cache_reader_eof(void* context) {
    const MidiCacheReader* cache = context;
    return cache->position >= cache->size;
}

void midi_cache_reader_init(MidiCacheReader* cache, const MidiByteReader* source, uint32_t size) {
    memset(cache, 0, sizeof(*cache));
    cache->source = *source;
    cache->size = size;
}

MidiByteReader midi_cache_reader_get(MidiCacheReader* cache) {
    return (MidiByteReader){
        .read = midi_cache_reader_read,
        .seek = midi_cache_reader_seek,
        .tell = midi_cache_reader_tell,
        .eof = midi_cache_reader_eof,
        .context = cache,
    };
}
