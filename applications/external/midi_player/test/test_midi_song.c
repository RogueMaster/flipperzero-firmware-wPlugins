#include "midi_cache_reader.h"
#include "midi_song.h"
#include "midi_voices.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned failures = 0U;

#define CHECK(condition)                                                \
    do {                                                                \
        if(!(condition)) {                                              \
            printf("FAIL %s:%d: %s\n", __func__, __LINE__, #condition); \
            failures++;                                                 \
        }                                                               \
    } while(0)

typedef struct {
    const uint8_t* data;
    uint32_t size;
    uint32_t position;
    unsigned read_calls;
} MemoryFile;

static size_t memory_read(void* context, uint8_t* data, size_t size) {
    MemoryFile* file = context;
    const size_t remaining = file->size - file->position;
    size = size < remaining ? size : remaining;
    memcpy(data, file->data + file->position, size);
    file->position += (uint32_t)size;
    file->read_calls++;
    return size;
}

static bool memory_seek(void* context, uint32_t position) {
    MemoryFile* file = context;
    file->position = position;
    return position <= file->size;
}

static MidiByteReader memory_reader(MemoryFile* file) {
    return (MidiByteReader){.read = memory_read, .seek = memory_seek, .context = file};
}

static void test_cache_reader(void) {
    static uint8_t data[10000];
    for(size_t i = 0U; i < sizeof(data); i++) {
        data[i] = (uint8_t)(i * 7U + i / 256U);
    }
    MemoryFile file = {.data = data, .size = sizeof(data)};
    const MidiByteReader source = memory_reader(&file);
    static MidiCacheReader cache;
    midi_cache_reader_init(&cache, &source, sizeof(data));
    const MidiByteReader reader = midi_cache_reader_get(&cache);

    uint8_t output[300];
    uint32_t position = 0U;
    for(unsigned i = 0U; i < 2000U; i++) {
        position = (position * 31U + 4099U) % sizeof(data);
        const size_t wanted = i % sizeof(output);
        const size_t remaining = sizeof(data) - position;
        const size_t expected = wanted < remaining ? wanted : remaining;
        CHECK(reader.seek(reader.context, position));
        CHECK(reader.read(reader.context, output, wanted) == expected);
        CHECK(memcmp(output, data + position, expected) == 0);
        CHECK(reader.tell(reader.context) == position + expected);
    }

    CHECK(reader.seek(reader.context, sizeof(data)));
    CHECK(reader.eof(reader.context));
    CHECK(reader.read(reader.context, output, 1U) == 0U);
    CHECK(!reader.seek(reader.context, sizeof(data) + 1U));

    // Small reads that alternate between tracks have to stay in the cache
    file.read_calls = 0U;
    midi_cache_reader_init(&cache, &source, sizeof(data));
    for(uint32_t i = 0U; i < 100U; i++) {
        for(uint32_t track = 0U; track < 16U; track++) {
            reader.seek(reader.context, track * 512U + i);
            reader.read(reader.context, output, 1U);
        }
    }
    CHECK(file.read_calls == 16U);
}

static void test_clock(void) {
    MidiHeader header = {.timing_mode = MidiTimingModePpq, .ticks_per_quarter = 96U};
    MidiSongClock clock;
    midi_song_clock_init(&clock, &header);
    CHECK(midi_song_clock_advance(&clock, 96U) == 500000U);
    midi_song_clock_set_tempo(&clock, 1000000U);
    CHECK(midi_song_clock_advance(&clock, 192U) == 1500000U);
    midi_song_clock_set_tempo(&clock, 0U);
    CHECK(midi_song_clock_advance(&clock, 288U) == 2500000U);

    // Rounding must not add up: 7 does not divide the tempo
    header.ticks_per_quarter = 7U;
    midi_song_clock_init(&clock, &header);
    for(uint32_t tick = 1U; tick <= 7000U; tick++) {
        midi_song_clock_advance(&clock, tick);
    }
    CHECK(clock.time_us == 500000000U);

    const MidiHeader smpte = {.timing_mode = MidiTimingModeSmpte, .ticks_per_second = 2400U};
    midi_song_clock_init(&clock, &smpte);
    CHECK(midi_song_clock_advance(&clock, 4800U) == 2000000U);
}

static void test_voices(void) {
    MidiVoices voices;
    MidiVoice selected;
    midi_voices_clear(&voices);
    CHECK(!midi_voices_select_melody(&voices, true, 0U, &selected));
    CHECK(!midi_voices_select_next(&voices, 0U, &selected));

    const MidiVoice notes[] = {
        {.channel = 0U, .note = 72U, .velocity = 100U, .start_tick = 1U},
        {.channel = 1U, .note = 48U, .velocity = 80U, .start_tick = 2U},
        {.channel = 1U, .note = 55U, .velocity = 80U, .start_tick = 2U},
    };
    for(size_t i = 0U; i < 3U; i++) {
        midi_voices_note_on(&voices, &notes[i]);
    }

    CHECK(midi_voices_select_melody(&voices, true, 0U, &selected) && selected.note == 72U);
    CHECK(midi_voices_select_melody(&voices, false, 0U, &selected) && selected.note == 55U);
    CHECK(midi_voices_select_next(&voices, 48U, &selected) && selected.note == 55U);
    CHECK(midi_voices_select_next(&voices, 72U, &selected) && selected.note == 48U);

    midi_voices_note_off(&voices, 0U, 72U);
    CHECK(!midi_voices_has_note(&voices, 72U));
    CHECK(midi_voices_select_melody(&voices, true, 0U, &selected) && selected.note == 55U);
    midi_voices_channel_off(&voices, 1U);
    CHECK(!midi_voices_select_melody(&voices, false, 0U, &selected));

    // When the table is full the oldest voice is replaced
    for(uint8_t i = 0U; i <= MIDI_VOICES_MAX; i++) {
        const MidiVoice voice = {.note = i, .velocity = 1U, .start_tick = i};
        midi_voices_note_on(&voices, &voice);
    }
    CHECK(!midi_voices_has_note(&voices, 0U));
    CHECK(midi_voices_has_note(&voices, 1U));
    CHECK(midi_voices_has_note(&voices, MIDI_VOICES_MAX));
}

static bool stop_analysis(void* context) {
    (*(unsigned*)context)++;
    return false;
}

static MidiParserStatus analyze(
    const uint8_t* data,
    uint32_t size,
    MidiSongInfo* info,
    MidiSongContinueCallback callback,
    void* context) {
    MemoryFile file = {.data = data, .size = size};
    const MidiByteReader source = memory_reader(&file);
    static MidiCacheReader cache;
    static MidiParser parser;
    midi_cache_reader_init(&cache, &source, size);
    const MidiByteReader reader = midi_cache_reader_get(&cache);
    MidiParserStatus status = midi_parser_open(&parser, &reader);
    if(status == MidiParserStatusOk) {
        status = midi_parser_read_header(&parser);
    }
    return status == MidiParserStatusOk ? midi_song_analyze(&parser, info, callback, context) :
                                          status;
}

static void test_demo_song(const char* path) {
    static uint8_t data[8192];
    FILE* file = fopen(path, "rb");
    CHECK(file != NULL);
    if(!file) {
        return;
    }
    const uint32_t size = (uint32_t)fread(data, 1U, sizeof(data), file);
    fclose(file);

    MidiSongInfo info = {0};
    CHECK(analyze(data, size, &info, NULL, NULL) == MidiParserStatusOk);
    CHECK(info.has_lead_channel && info.lead_channel == 0U);
    // 64 quarter notes at 132 BPM, less the gap after the last note
    CHECK(info.duration_us > 28500000U && info.duration_us < 29100000U);

    unsigned calls = 0U;
    analyze(data, size, &info, stop_analysis, &calls);
    CHECK(calls == 1U);

    // Damaged files must never crash or hang
    static uint8_t damaged[8192];
    uint32_t random = 1U;
    for(unsigned round = 0U; round < 20000U; round++) {
        memcpy(damaged, data, size);
        for(unsigned i = 0U; i < 4U; i++) {
            random = random * 1664525U + 1013904223U;
            damaged[(random >> 8) % size] = (uint8_t)(random >> 24);
        }
        analyze(damaged, (random >> 4) % 4U == 0U ? size / 2U : size, &info, NULL, NULL);
    }
}

int main(int argc, char** argv) {
    test_cache_reader();
    test_clock();
    test_voices();
    test_demo_song(argc > 1 ? argv[1] : "resources/songs/ode_to_joy.mid");

    if(failures != 0U) {
        printf("%u song test(s) failed\n", failures);
        return 1;
    }
    printf("All song tests passed\n");
    return 0;
}
