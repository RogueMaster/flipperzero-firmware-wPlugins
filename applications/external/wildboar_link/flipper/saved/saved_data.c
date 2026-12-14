#include "saved_data.h"

void saved_settings_default(SavedData* data) {
    data->journal_enabled = 1;
    data->gap = 0;
    data->feedback = 0;
    data->limit = 2;
}

void saved_data_default(SavedData* data) {
    memset(data, 0, sizeof(*data));
    saved_settings_default(data);
    data->next_id = 1;
}

unsigned saved_log_capacity(const SavedData* data) {
    return 8u * (data->limit + 1u);
}

const SavedLog* saved_log_at(const SavedData* data, uint8_t index) {
    return &data->journal[(data->journal_start + index) % SavedJournalMax];
}

void saved_log_add(SavedData* data, SavedLog entry) {
    if(!data->journal_enabled || !entry.kind || entry.kind > SavedLogKindMax) return;
    entry.id = data->next_id++;
    if(!data->next_id) data->next_id = 1;
    const unsigned slot = (data->journal_start + data->journal_count) % SavedJournalMax;
    data->journal[slot] = entry;
    if(data->journal_count == saved_log_capacity(data)) {
        data->journal_start = (data->journal_start + 1u) % SavedJournalMax;
    } else {
        ++data->journal_count;
    }
}

void saved_log_clear(SavedData* data) {
    data->journal_count = data->journal_start = 0;
}

bool saved_log_remove(SavedData* data, uint8_t index) {
    if(index >= data->journal_count) return false;
    for(uint8_t i = index + 1; i < data->journal_count; ++i) {
        data->journal[(data->journal_start + i - 1) % SavedJournalMax] = *saved_log_at(data, i);
    }
    --data->journal_count;
    return true;
}

void saved_log_limit(SavedData* data, uint8_t limit) {
    if(limit > 2) return;
    data->limit = limit;
    const unsigned max = saved_log_capacity(data);
    if(data->journal_count > max) {
        data->journal_start = (data->journal_start + data->journal_count - max) % SavedJournalMax;
        data->journal_count = max;
    }
}

bool saved_favorite_add(SavedData* data, const SavedFavorite* candidate) {
    if((candidate->radio != SavedWifi && candidate->radio != SavedBle) ||
       candidate->length > SavedLabelMax)
        return false;
    for(uint8_t i = 0; i < data->favorite_count; ++i) {
        SavedFavorite* stored = &data->favorites[i];
        if(stored->radio == candidate->radio && stored->address_type == candidate->address_type &&
           !memcmp(stored->address, candidate->address, sizeof(stored->address))) {
            *stored = *candidate;
            return true;
        }
    }
    if(data->favorite_count >= SavedFavoriteMax) return false;
    data->favorites[data->favorite_count++] = *candidate;
    return true;
}

bool saved_favorite_remove(SavedData* data, uint8_t index) {
    if(index >= data->favorite_count) return false;
    --data->favorite_count;
    memmove(
        data->favorites + index,
        data->favorites + index + 1,
        (data->favorite_count - index) * sizeof(data->favorites[0]));
    return true;
}

size_t saved_data_encode(const SavedData* data, uint8_t out[SavedFileMax]) {
    if(!data->next_id || data->limit > 2 || data->gap > 3 || data->feedback > 3 ||
       data->journal_enabled > 1 || data->journal_count > saved_log_capacity(data) ||
       data->favorite_count > SavedFavoriteMax)
        return 0;
    memcpy(out, "WBDA", 4);
    out[4] = SavedFormat;
    out[5] = data->journal_enabled;
    out[6] = data->gap;
    out[7] = data->feedback;
    out[8] = data->limit;
    out[9] = data->journal_count;
    out[10] = data->favorite_count;
    wblp_put32(out + 11, data->generation);
    wblp_put32(out + 15, data->next_id);

    size_t pos = SavedHeader;
    for(uint8_t i = 0; i < data->journal_count; ++i) {
        const SavedLog* e = saved_log_at(data, i);
        if(!e->kind || e->kind > SavedLogKindMax || !e->id) return 0;
        wblp_put32(out + pos, e->id);
        wblp_put32(out + pos + 4, e->timestamp);
        out[pos + 8] = e->kind;
        out[pos + 9] = e->status;
        out[pos + 10] = e->value;
        out[pos + 11] = e->value >> 8;
        out[pos + 12] = e->elapsed;
        out[pos + 13] = e->elapsed >> 8;
        pos += SavedJournalWire;
    }
    for(uint8_t i = 0; i < data->favorite_count; ++i) {
        const SavedFavorite* favorite = &data->favorites[i];
        if(favorite->length > SavedLabelMax ||
           (favorite->radio != SavedWifi && favorite->radio != SavedBle))
            return 0;
        out[pos] = favorite->radio;
        out[pos + 1] = favorite->address_type;
        memcpy(out + pos + 2, favorite->address, 6);
        out[pos + 8] = favorite->length;
        memset(out + pos + 9, 0, SavedLabelMax);
        memcpy(out + pos + 9, favorite->label, favorite->length);
        pos += SavedFavoriteWire;
    }
    const uint16_t check = wblp_crc(out, pos);
    out[pos++] = check;
    out[pos++] = check >> 8;
    return pos;
}

bool saved_data_decode(SavedData* data, const uint8_t* bytes, size_t size) {
    if(size < SavedHeader + 2 || memcmp(bytes, "WBDA", 4) || bytes[4] != SavedFormat ||
       bytes[5] > 1 || bytes[6] > 3 || bytes[7] > 3 || bytes[8] > 2 || !wblp_u32(bytes + 15) ||
       bytes[9] > 8u * (bytes[8] + 1u) || bytes[10] > SavedFavoriteMax ||
       size !=
           (size_t)SavedHeader + bytes[9] * SavedJournalWire + bytes[10] * SavedFavoriteWire + 2 ||
       wblp_crc(bytes, size - 2) != wblp_u16(bytes + size - 2))
        return false;
    size_t pos = SavedHeader;
    for(uint8_t i = 0; i < bytes[9]; ++i, pos += SavedJournalWire) {
        if(!wblp_u32(bytes + pos) || !bytes[pos + 8] || bytes[pos + 8] > SavedLogKindMax)
            return false;
    }
    for(uint8_t i = 0; i < bytes[10]; ++i, pos += SavedFavoriteWire) {
        if((bytes[pos] != SavedWifi && bytes[pos] != SavedBle) || bytes[pos + 8] > SavedLabelMax)
            return false;
    }

    memset(data, 0, sizeof(*data));
    data->journal_enabled = bytes[5];
    data->gap = bytes[6];
    data->feedback = bytes[7];
    data->limit = bytes[8];
    data->journal_count = bytes[9];
    data->favorite_count = bytes[10];
    data->generation = wblp_u32(bytes + 11);
    data->next_id = wblp_u32(bytes + 15);
    pos = SavedHeader;
    for(uint8_t i = 0; i < data->journal_count; ++i, pos += SavedJournalWire) {
        data->journal[i] = (SavedLog){
            .id = wblp_u32(bytes + pos),
            .timestamp = wblp_u32(bytes + pos + 4),
            .kind = bytes[pos + 8],
            .status = bytes[pos + 9],
            .value = wblp_u16(bytes + pos + 10),
            .elapsed = wblp_u16(bytes + pos + 12)};
    }
    for(uint8_t i = 0; i < data->favorite_count; ++i, pos += SavedFavoriteWire) {
        SavedFavorite* favorite = &data->favorites[i];
        favorite->radio = bytes[pos];
        favorite->address_type = bytes[pos + 1];
        memcpy(favorite->address, bytes + pos + 2, 6);
        favorite->length = bytes[pos + 8];
        memcpy(favorite->label, bytes + pos + 9, favorite->length);
    }
    return true;
}
