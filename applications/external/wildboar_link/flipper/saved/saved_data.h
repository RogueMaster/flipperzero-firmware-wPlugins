#ifndef WILDBOAR_SAVED_DATA_H
#define WILDBOAR_SAVED_DATA_H

#include "../../protocol/shared/wblp.h"

enum {
    SavedFormat = 1,
    SavedHeader = 19,
    SavedJournalMax = 24,
    SavedFavoriteMax = 12,
    SavedLabelMax = 24,
    SavedJournalWire = 14,
    SavedFavoriteWire = 33,
    SavedFileMax = SavedHeader + SavedJournalMax * SavedJournalWire +
                   SavedFavoriteMax * SavedFavoriteWire + 2,
    SavedWifi = 1,
    SavedBle = 2,
    SavedLogWifi = 1,
    SavedLogBle = 2,
    SavedLogMdns = 3,
    SavedLogPing = 4,
    SavedLogDns = 5,
    SavedLogTcp = 6,
    SavedLogHttp = 7,
    SavedLogHttps = 8,
    SavedLogSignal = 9,
    SavedLogJoin = 10,
    SavedLogKindMax = SavedLogJoin
};

typedef struct {
    uint32_t id, timestamp;
    uint8_t kind, status;
    uint16_t value, elapsed;
} SavedLog;

typedef struct {
    uint8_t radio, address_type, address[6], length;
    uint8_t label[SavedLabelMax];
} SavedFavorite;

typedef struct {
    uint32_t generation, next_id;
    uint8_t journal_count, favorite_count, journal_start;
    uint8_t journal_enabled, gap, feedback, limit;
    SavedLog journal[SavedJournalMax];
    SavedFavorite favorites[SavedFavoriteMax];
} SavedData;

void saved_data_default(SavedData* data);
void saved_settings_default(SavedData* data);
void saved_log_add(SavedData* data, SavedLog entry);
void saved_log_clear(SavedData* data);
bool saved_log_remove(SavedData* data, uint8_t index);
void saved_log_limit(SavedData* data, uint8_t limit);
unsigned saved_log_capacity(const SavedData* data);
const SavedLog* saved_log_at(const SavedData* data, uint8_t index);
bool saved_favorite_add(SavedData* data, const SavedFavorite* candidate);
bool saved_favorite_remove(SavedData* data, uint8_t index);
size_t saved_data_encode(const SavedData* data, uint8_t out[SavedFileMax]);
bool saved_data_decode(SavedData* data, const uint8_t* bytes, size_t size);

#endif
