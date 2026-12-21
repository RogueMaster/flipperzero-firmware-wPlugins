#pragma once

#include <stdbool.h>
#include <stdint.h>

#define LOCLASS_PLUGIN_APP_ID      "plugin_loclass"
#define LOCLASS_PLUGIN_API_VERSION 1

typedef struct {
    void (*diversify_standard)(const uint8_t csn[8], const uint8_t key[8], uint8_t result[8]);
    void (*tag_mac)(uint8_t challenge[12], const uint8_t diversified_key[8], uint8_t mac[4]);
} PluginLoclass;
