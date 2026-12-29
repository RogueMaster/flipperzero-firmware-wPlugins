#include "scenes.h"

static void (*const airtag_reader_on_enter_handlers[])(void*) = {
    [AirtagReaderSceneStart] = airtag_reader_scene_start_on_enter,
    [AirtagReaderSceneRead] = airtag_reader_scene_read_on_enter,
    [AirtagReaderSceneResult] = airtag_reader_scene_result_on_enter,
    [AirtagReaderSceneLink] = airtag_reader_scene_link_on_enter,
    [AirtagReaderSceneError] = airtag_reader_scene_error_on_enter,
    [AirtagReaderSceneAbout] = airtag_reader_scene_about_on_enter,
};

static bool (*const airtag_reader_on_event_handlers[])(void*, SceneManagerEvent) = {
    [AirtagReaderSceneStart] = airtag_reader_scene_start_on_event,
    [AirtagReaderSceneRead] = airtag_reader_scene_read_on_event,
    [AirtagReaderSceneResult] = airtag_reader_scene_result_on_event,
    [AirtagReaderSceneLink] = airtag_reader_scene_link_on_event,
    [AirtagReaderSceneError] = airtag_reader_scene_error_on_event,
    [AirtagReaderSceneAbout] = airtag_reader_scene_about_on_event,
};

static void (*const airtag_reader_on_exit_handlers[])(void*) = {
    [AirtagReaderSceneStart] = airtag_reader_scene_start_on_exit,
    [AirtagReaderSceneRead] = airtag_reader_scene_read_on_exit,
    [AirtagReaderSceneResult] = airtag_reader_scene_result_on_exit,
    [AirtagReaderSceneLink] = airtag_reader_scene_link_on_exit,
    [AirtagReaderSceneError] = airtag_reader_scene_error_on_exit,
    [AirtagReaderSceneAbout] = airtag_reader_scene_about_on_exit,
};

const SceneManagerHandlers airtag_reader_scene_handlers = {
    .on_enter_handlers = airtag_reader_on_enter_handlers,
    .on_event_handlers = airtag_reader_on_event_handlers,
    .on_exit_handlers = airtag_reader_on_exit_handlers,
    .scene_num = AirtagReaderSceneNum,
};
