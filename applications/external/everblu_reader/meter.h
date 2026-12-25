/* Zaehler und Ablesungen auf der SD-Karte */
#pragma once
#include <furi.h>
#include <storage/storage.h>
#include "radio.h"

#define METER_NAME_MAX   17
#define METER_LIST_MAX   16
#define METER_SERIAL_MAX 9999999

typedef enum {
    LangDe,
    LangEn
} Lang;

typedef struct {
    char name[METER_NAME_MAX];
    uint8_t year;
    uint32_t serial;
    uint32_t frequency;
} Meter;

void meter_defaults(Meter* m);
void meter_storage_init(Storage* storage);
size_t meter_list(Storage* storage, char names[][METER_NAME_MAX], size_t max);
bool meter_exists(Storage* storage, const char* name);
bool meter_load(Storage* storage, const char* name, Meter* m);
bool meter_save(Storage* storage, const Meter* m);
bool meter_delete(Storage* storage, const char* name);
void meter_rename_history(Storage* storage, const char* from, const char* to);

Lang meter_get_lang(Storage* storage);
void meter_set_lang(Storage* storage, Lang lang);

bool meter_get_selected(Storage* storage, char name[METER_NAME_MAX]);
void meter_set_selected(Storage* storage, const char* name);

bool history_append(Storage* storage, const Meter* m, const RadioReading* r);
/* Neueste Ablesung zuerst, mit Verbrauch seit der vorigen */
void history_format(Storage* storage, const char* name, Lang lang, FuriString* out);
