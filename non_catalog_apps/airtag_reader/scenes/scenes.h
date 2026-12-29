#pragma once

#include <gui/scene_manager.h>

typedef enum {
    AirtagReaderSceneStart,
    AirtagReaderSceneRead,
    AirtagReaderSceneResult,
    AirtagReaderSceneLink,
    AirtagReaderSceneError,
    AirtagReaderSceneAbout,
    AirtagReaderSceneNum,
} AirtagReaderScene;

extern const SceneManagerHandlers airtag_reader_scene_handlers;

void airtag_reader_scene_start_on_enter(void* context);
bool airtag_reader_scene_start_on_event(void* context, SceneManagerEvent event);
void airtag_reader_scene_start_on_exit(void* context);

void airtag_reader_scene_read_on_enter(void* context);
bool airtag_reader_scene_read_on_event(void* context, SceneManagerEvent event);
void airtag_reader_scene_read_on_exit(void* context);

void airtag_reader_scene_result_on_enter(void* context);
bool airtag_reader_scene_result_on_event(void* context, SceneManagerEvent event);
void airtag_reader_scene_result_on_exit(void* context);

void airtag_reader_scene_link_on_enter(void* context);
bool airtag_reader_scene_link_on_event(void* context, SceneManagerEvent event);
void airtag_reader_scene_link_on_exit(void* context);

void airtag_reader_scene_error_on_enter(void* context);
bool airtag_reader_scene_error_on_event(void* context, SceneManagerEvent event);
void airtag_reader_scene_error_on_exit(void* context);

void airtag_reader_scene_about_on_enter(void* context);
bool airtag_reader_scene_about_on_event(void* context, SceneManagerEvent event);
void airtag_reader_scene_about_on_exit(void* context);
