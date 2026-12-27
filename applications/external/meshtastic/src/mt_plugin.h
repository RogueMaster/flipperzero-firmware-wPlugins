// Plugins: screens used now and then live in their own files (.fal, unpacked from the app
// to apps_data/meshtastic/plugins) and are loaded only while they are on the screen, so
// that their code and buffers cost the Flipper's small heap nothing the rest of the time.
//
// A plugin uses the firmware's API and its own copies of the helpers it needs; what it
// needs of the app comes through MtPluginHost, as data and as functions.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_channels.h"
#include "mt_contact.h"
#include "mt_model.h"
#include "mt_store.h"

#include <flipper_application/flipper_application.h>
#include <gui/icon.h>
#include <gui/view.h>

#define MT_PLUGIN_APP_ID      "meshtastic"
#define MT_PLUGIN_API_VERSION 6

typedef struct {
    MtModel* model;
    const Icon* logo; // the header's Meshtastic logo
    const Icon* chirpy;
    const Icon* const* chirpy_parts; // MtChirpyPartCount of them (mt_icons.h)
    const void* chirpy_mood; // the app's MtChirpyMood, for mt_chirpy_mood_from
    void* app; // the context of the functions below

    // What the screen was opened for (each plugin reads what it needs).
    uint32_t to; // a message's addressee (MT_BROADCAST for a channel)
    uint8_t channel;
    bool channels; // share: the radio's channels, not its contact
    uint8_t morse_wpm;

    // GUI thread.
    void (*send_text)(void* app, uint32_t to, uint8_t channel, const char* text);
    void (*set_position)(void* app, int32_t lat_i, int32_t lon_i, const int32_t* alt_m);
    bool (*apply_channels)(void* app, const MtChannelPlan* plan);
    void (*add_contact)(void* app, const MtContact* contact);
    void (*set_morse_wpm)(void* app, uint8_t wpm);
    // The Sub-GHz radio: the plugin has it (true) or gives it back (false).
    void (*subghz)(void* app, bool taken);
    // The plugin's screen is done: back to where it came from.
    void (*close)(void* app);
    // The channels page's: Left or Right to the next page; the canned messages for a
    // channel; another plugin's screen (Back from it returns here). Done by the app once
    // the plugin's code has returned, as each unloads it.
    void (*page)(void* app, int8_t direction);
    void (*compose)(void* app, uint32_t to, uint8_t channel);
    void (*open)(void* app, const char* appid);
    // Where the channels page's cursor was when it was last unloaded; UINT16_MAX = never.
    uint16_t* channels_cursor;

    // Any thread.
    // A message, sent where the plugin says, the screen staying as it is.
    void (*post_text)(void* app, uint32_t to, uint8_t channel, const char* text);
    // A contact from another badge: to the radio, the screen staying as it is.
    void (*collect_contact)(void* app, const MtContact* contact);
    // Every node on the SD card (fresh: what was heard lately is written first).
    void (*store_scan)(
        void* app,
        void (*callback)(void* context, const MtStoreRecord* record),
        void* context);
    // The radio's canned messages ("Hi|Bye|Yes").
    void (*set_canned)(void* app, const char* list);
} MtPluginHost;

// What a plugin's entry point gives: its screen, made and unmade.
typedef struct {
    void* (*alloc)(const MtPluginHost* host);
    View* (*get_view)(void* context);
    void (*free)(void* context);
    // Chirpy's frame (300 ms): redraw what moves. May be NULL.
    void (*tick)(void* context);
} MtPluginApi;

// In a plugin: its entry point, `name` being what application.fam says.
#define MT_PLUGIN_DEFINE(name, api)                               \
    static const FlipperAppPluginDescriptor name##_descriptor = { \
        .appid = MT_PLUGIN_APP_ID,                                \
        .ep_api_version = MT_PLUGIN_API_VERSION,                  \
        .entry_point = &(api),                                    \
    };                                                            \
    const FlipperAppPluginDescriptor* name(void) {                \
        return &name##_descriptor;                                \
    }
