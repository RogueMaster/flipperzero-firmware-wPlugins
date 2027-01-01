/* The list of received devices. */
#include "app.h"

#include <notification/notification_messages.h>

/* The same limit everywhere, except for CO2: old values, the screensaver */
bool is_recent(uint32_t tick) {
    return furi_get_tick() - tick <= RECENT_MS;
}

bool co2_is_recent(const Sensor* sensor) {
    return furi_get_tick() - sensor->last_co2 <= CO2_RECENT_MS;
}

/* Modules check in every few seconds even when their readings are not received,
 * so a module with readings is judged by the age of those. */
uint32_t sensor_age(const Sensor* sensor) {
    bool has_reading = sensor->data.fields & NETATMO_FIELDS_READING;
    return furi_get_tick() - (has_reading ? sensor->last_reading : sensor->last_seen);
}

/* NULL if it is not in the list.  Call with app->mutex held, unless this is the thread
 * of the app, the only one that changes the list. */
Sensor* sensor_find(App* app, uint32_t id) {
    for(uint8_t i = 0; i < app->sensor_count; ++i) {
        if(app->sensors[i]->data.id == id) return app->sensors[i];
    }
    return NULL;
}

/* --- The nearest device: the one with the strongest signal --- */

/* Still received now.  Weather modules send every 6 s, heating ones every 11 s.  A
 * SensorFilter, so the app is passed as well. */
bool in_reach(const App* app, const Sensor* sensor) {
    UNUSED(app);
    return furi_get_tick() - sensor->last_seen <= IN_REACH_MS;
}

/* The nearest one of those that pass the filter, NULL if there is none.  Devices not heard
 * lately come last.  The preferred one, if there is one, only loses to one that is clearly
 * nearer.  The caller holds the mutex. */
const Sensor* nearest_sensor(const App* app, SensorFilter filter, uint32_t preferred) {
    const Sensor* best = NULL;
    int best_score = 0;
    for(uint8_t i = 0; i < app->sensor_count; ++i) {
        const Sensor* sensor = app->sensors[i];
        if(!filter(app, sensor)) continue;
        int score = sensor->rssi;
        if(!in_reach(app, sensor)) score -= 1000;
        if(sensor->data.id == preferred) score += NEARER_DB;
        if(!best || score > best_score) {
            best = sensor;
            best_score = score;
        }
    }
    return best;
}

/* False if another device is about as near, or nearer.  The caller holds the mutex. */
bool nearest_is_clear(const App* app, const Sensor* nearest) {
    for(uint8_t i = 0; i < app->sensor_count; ++i) {
        const Sensor* sensor = app->sensors[i];
        if(sensor == nearest || !in_reach(app, sensor)) continue;
        if(nearest->rssi - sensor->rssi < NEARER_DB) return false;
    }
    return true;
}

bool co2_is_high(const App* app, const Sensor* sensor) {
    return sensor->co2_ppm && sensor->co2_ppm >= app->co2_alert;
}

/* Too dry or too humid for a room: outside of the range usually recommended */
bool humidity_is_bad(const NetatmoReading* data) {
    return data->kind == NetatmoKindIndoor && (data->fields & NetatmoFieldHumidity) &&
           (data->humidity < 30 || data->humidity > 60);
}

/* Call with app->mutex held. */
void update_co2(App* app, Sensor* sensor) {
    sensor->co2_ppm = 0;
    if(!(sensor->data.fields & NetatmoFieldCo2)) return;
    const NetatmoCo2Cal* cal = calibration_find(app, sensor->data.id);
    if(cal) sensor->co2_ppm = netatmo_co2_ppm(cal, sensor->data.co2_raw);
}

/* After a change of the calibrations.  Call with app->mutex held. */
void update_all_co2(App* app) {
    for(uint8_t i = 0; i < app->sensor_count; ++i)
        update_co2(app, app->sensors[i]);
}

/* The caller holds the mutex.  The same device stays selected, unless it is the
 * one removed. */
static void remove_sensor_at(App* app, uint8_t index) {
    free(app->sensors[index]);
    for(uint8_t i = index; i + 1 < app->sensor_count; ++i) {
        app->sensors[i] = app->sensors[i + 1];
    }
    app->sensor_count--;
    if(app->selected > index) app->selected--;
    if(app->selected >= app->sensor_count) {
        app->selected = app->sensor_count ? app->sensor_count - 1 : 0;
    }
}

/* In the list, a cursor at the top stays there, so that active devices stay in sight.
 * A device that the user picked further down stays selected. */
static bool cursor_at_top(const App* app) {
    return app->list_shown && app->selected == 0 && !app->picked;
}

/* Put the list in order, see netatmo_list_order().  The same device stays selected, also on
 * its open detail page, unless the cursor shall stay at the top.  The caller holds the
 * mutex. */
static void sort_sensors(App* app) {
    NetatmoListItem items[SENSOR_MAX];
    uint8_t order[SENSOR_MAX];
    uint32_t now = furi_get_tick();
    for(uint8_t i = 0; i < app->sensor_count; ++i) {
        const Sensor* sensor = app->sensors[i];
        items[i] = (NetatmoListItem){
            .id = sensor->data.id,
            .first = sensor->first,
            .sync = sensor->data.sync,
            .place = sensor->place,
            .base = sensor->data.kind == NetatmoKindBase,
            .active = now - sensor->last_seen <= IN_REACH_MS,
        };
    }
    netatmo_list_order(items, app->sensor_count, order);

    uint8_t selected = app->selected;
    if(!cursor_at_top(app)) {
        for(uint8_t i = 0; i < app->sensor_count; ++i) {
            if(order[i] == app->selected) selected = i;
        }
    }
    app->selected = selected;
    Sensor* sorted[SENSOR_MAX];
    for(uint8_t i = 0; i < app->sensor_count; ++i)
        sorted[i] = app->sensors[order[i]];
    memcpy(app->sensors, sorted, app->sensor_count * sizeof(sorted[0]));
}

/* Called regularly, as stations fall silent. */
void arrange_sensors(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    sort_sensors(app);
    furi_mutex_release(app->mutex);
}

/* The device not heard for longest, except the selected one, whose detail page
 * may be open. */
static uint8_t oldest_sensor(const App* app) {
    uint32_t now = furi_get_tick();
    uint32_t oldest_age = 0;
    uint8_t oldest = app->selected ? 0 : 1;
    for(uint8_t i = 0; i < app->sensor_count; ++i) {
        uint32_t age = now - app->sensors[i]->last_seen;
        if(i != app->selected && age > oldest_age) {
            oldest = i;
            oldest_age = age;
        }
    }
    return oldest;
}

/* True if the ID was received before; otherwise it is remembered.  There is
 * room for as many IDs as devices, since they take turns on the air. */
static bool confirm_id(App* app, uint32_t id) {
    if(!id) return false; /* marks a free entry, and no device has it */
    for(uint8_t i = 0; i < SENSOR_MAX; ++i) {
        if(app->unconfirmed[i] == id) {
            app->unconfirmed[i] = 0;
            return true;
        }
    }
    app->unconfirmed[app->unconfirmed_next] = id;
    app->unconfirmed_next = (uint8_t)((app->unconfirmed_next + 1) % SENSOR_MAX);
    return false;
}

/* The base only sends the last byte of the IDs of its modules. */
bool is_linked(const NetatmoReading* base, const NetatmoReading* data, uint8_t link) {
    return data->kind != NetatmoKindBase && data->sync == base->sync &&
           (data->id & 0xFF) == base->links[link].module;
}

/* The module that a base station polls at this place, NULL if it was not received.  The
 * caller holds the mutex. */
const Sensor* linked_sensor(const App* app, const NetatmoReading* base, uint8_t link) {
    for(uint8_t i = 0; i < app->sensor_count; ++i) {
        if(is_linked(base, &app->sensors[i]->data, link)) return app->sensors[i];
    }
    return NULL;
}

/* Keep what a base says about its modules, and in which order, also if bases are hidden. */
void note_answers(App* app, const NetatmoReading* base) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    uint32_t now = furi_get_tick();
    for(uint8_t i = 0; i < app->sensor_count; ++i) {
        Sensor* sensor = app->sensors[i];
        for(uint8_t link = 0; link < base->link_count; ++link) {
            if(!is_linked(base, &sensor->data, link)) continue;
            sensor->place = link + 1;
            /* What was before a long break says nothing about now. */
            if(!is_recent(sensor->last_answer)) sensor->answers = (NetatmoAnswers){0};
            netatmo_answer_add(&sensor->answers, base->links[link].value);
            sensor->last_answer = now;
        }
    }
    furi_mutex_release(app->mutex);
}

bool base_hears_known(const Sensor* sensor) {
    return is_recent(sensor->last_answer) && sensor->answers.polls >= NETATMO_ANSWERS_MIN;
}

/* How many of the last answers of a module its base missed, 0 if not known */
uint8_t missed_percent(const Sensor* sensor) {
    return is_recent(sensor->last_answer) ? netatmo_missed_percent(&sensor->answers) : 0;
}

/* The other direction: the module did not hear its base, now or in its last frames */
bool module_missed_polls(const Sensor* sensor) {
    if(!(sensor->data.fields & NetatmoFieldLink) || !is_recent(sensor->last_seen)) return false;
    return sensor->data.link_db <= NETATMO_NO_SIGNAL || netatmo_missed_percent(&sensor->polls);
}

/* How well a module hears its base, 0 to NETATMO_LINK_FULL, or one of the two above */
uint8_t link_state(const Sensor* sensor) {
    if(base_hears_known(sensor) && missed_percent(sensor) == 100) return LINK_OFF;
    if(!(sensor->data.fields & NetatmoFieldLink)) return LINK_UNKNOWN;
    return netatmo_link_level(sensor->data.link_db);
}

/* Tell weather stations from heating systems.  Modules are the best proof, then what the
 * base itself sends, and how often.  The caller holds the mutex. */
static void update_system(App* app, Sensor* changed) {
    const bool base = changed->data.kind == NetatmoKindBase;
    NetatmoSystem system = base ? NetatmoSystemUnknown : netatmo_reading_system(&changed->data);
    if(!base && !system) return;
    for(uint8_t i = 0; i < app->sensor_count; ++i) {
        Sensor* other = app->sensors[i];
        if(other->data.sync != changed->data.sync) continue;
        if(!base && other->data.kind == NetatmoKindBase) other->system = system;
        if(base && other->data.kind != NetatmoKindBase && !system) {
            system = netatmo_reading_system(&other->data);
        }
    }
    if(!base) return;
    if(!system) system = netatmo_reading_system(&changed->data);
    if(!system && !changed->system) {
        system = netatmo_cycle_system(netatmo_cycle_ms(&changed->cycle));
    }
    if(system) changed->system = system;
}

bool apply_frame(App* app, const RxFrame* frame) {
    const NetatmoReading* in = &frame->reading;
    furi_mutex_acquire(app->mutex, FuriWaitForever);

    Sensor* sensor = sensor_find(app, in->id);
    bool is_new = (sensor == NULL);
    if(is_new) {
        /* Now and then, noise passes the 16-bit CRC by chance.  A full reading
         * has had its values checked; any other frame only gets its device
         * listed when the same ID is received a second time. */
        if(!(in->fields & NETATMO_FIELDS_READING) && !confirm_id(app, in->id)) {
            furi_mutex_release(app->mutex);
            return false;
        }
        const bool no_memory = memmgr_heap_get_max_free_block() < sizeof(Sensor) + 1024;
        if(app->sensor_count >= SENSOR_MAX || (app->sensor_count > 1 && no_memory)) {
            remove_sensor_at(app, oldest_sensor(app));
        }
        sensor = malloc(sizeof(Sensor)); /* zeroed by the firmware */
        app->sensors[app->sensor_count++] = sensor; /* sorted below */
        sensor->data = *in;
        sensor->first = app->sensors_added++;
    } else if(
        in->kind == NetatmoKindModule ||
        (in->kind == NetatmoKindOther && sensor->data.kind != NetatmoKindModule &&
         sensor->data.kind != NetatmoKindOther)) {
        /* Status or undocumented frame: keep the readings already decoded. */
        if(in->fields & NetatmoFieldLink) {
            sensor->data.link_db = in->link_db;
            sensor->data.fields |= NetatmoFieldLink;
        }
        sensor->data.sync = in->sync;
    } else {
        uint32_t co2_raw = sensor->data.co2_raw;
        uint8_t had_co2 = sensor->data.fields & NetatmoFieldCo2;
        const NetatmoReading previous = sensor->data;
        sensor->data = *in;
        netatmo_valve_merge(&sensor->data, &previous);
        if(had_co2 && !(in->fields & NetatmoFieldCo2)) {
            /* CO2 is only part of a rare frame: keep the last value. */
            sensor->data.co2_raw = co2_raw;
            sensor->data.fields |= NetatmoFieldCo2;
        }
    }

    if(in->fields & NetatmoFieldLink) {
        if(!is_recent(sensor->last_seen)) sensor->polls = (NetatmoAnswers){0};
        netatmo_answer_add(
            &sensor->polls,
            in->link_db <= NETATMO_NO_SIGNAL ? NETATMO_POLL_MISSED : NETATMO_POLL_HEARD);
    }
    update_co2(app, sensor);
    if((in->fields & NetatmoFieldWind) && in->wind_kmh > sensor->wind_max_kmh) {
        sensor->wind_max_kmh = in->wind_kmh;
    }
    /* A short burst lasts about 1 ms and can fall between two RSSI samples, so
     * every third value or so is far too low.  The best of the last ones counts, but
     * not from before it was out of reach. */
    if(is_new || !in_reach(app, sensor)) {
        for(uint8_t i = 0; i < RSSI_FRAMES; ++i)
            sensor->rssi_frames[i] = frame->rssi;
    }
    sensor->rssi_frames[sensor->frames % RSSI_FRAMES] = frame->rssi;
    sensor->rssi = frame->rssi;
    for(uint8_t i = 0; i < RSSI_FRAMES; ++i) {
        if(sensor->rssi_frames[i] > sensor->rssi) sensor->rssi = sensor->rssi_frames[i];
    }
    if(in->clock) {
        /* the Flipper's time when the frame came in */
        const uint32_t delay = (furi_get_tick() - frame->tick) / 1000;
        const uint32_t now = furi_hal_rtc_get_timestamp() - 946684800u - delay;
        sensor->clock_offset = (int32_t)(in->clock - now);
    }
    sensor->last_seen = furi_get_tick();
    if(in->fields & NETATMO_FIELDS_READING) sensor->last_reading = sensor->last_seen;
    if(in->fields & NetatmoFieldCo2) {
        sensor->last_co2 = sensor->last_seen;
        sensor->co2_samples[sensor->co2_next] =
            (NetatmoCo2Sample){.time = sensor->last_seen, .raw = in->co2_raw};
        sensor->co2_next = (sensor->co2_next + 1) % CO2_SAMPLES;
    }
    if(in->kind == NetatmoKindBase) {
        netatmo_cycle_add(&sensor->cycle, frame->tick);
        netatmo_poll_count(&sensor->poll_counts, in);
    } else {
        for(uint8_t i = 0; i < app->sensor_count; ++i) {
            Sensor* base = app->sensors[i];
            if(base->data.kind != NetatmoKindBase || base->data.sync != in->sync) continue;
            netatmo_frame_count(&base->poll_counts, in);
            if((in->fields & NetatmoFieldLink) && in->link_db <= NETATMO_NO_SIGNAL)
                base->unheard++;
        }
    }
    update_system(app, sensor);
    sensor->frames++;
    app->frames_total++;

    sort_sensors(app);
    furi_mutex_release(app->mutex);
    return is_new;
}

/* Polls that the modules missed are saved like other changes: the first five, then at most
 * one row per minute, later one per 5 minutes.
 *
 * True every 10 minutes for a base station that is in the list, so not for noise, and once
 * more when its cycle is known.  Changed data in a poll has its own rule; data that was
 * saved in the last 5 minutes is taken out of the poll.  The counts since the last row start again. */
bool base_row_due(App* app, NetatmoReading* base, uint32_t* cycle_ms, NetatmoPollCounts* counts) {
    bool due = false;
    uint32_t now = furi_get_tick();
    uint32_t data = netatmo_poll_hash(base);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    Sensor* sensor = sensor_find(app, base->id);
    if(sensor) {
        *cycle_ms = netatmo_cycle_ms(&sensor->cycle);
        if(app->poll_saved == base->id) {
            sensor->poll_rows.count = 1;
            sensor->poll_rows.data = app->poll_saved_data;
            sensor->poll_rows.last = now;
            app->poll_saved = 0;
        }
        if(data && data == sensor->poll_rows.data) {
            if(netatmo_poll_repeat_due(&sensor->poll_rows, now)) {
                sensor->poll_rows.data = ~data; /* counts as a change */
            } else {
                data = base->poll_data = 0;
            }
        }
    }
    if(data && !sensor) {
        due = true; /* might be the only one that is ever received */
        app->poll_saved = base->id;
        app->poll_saved_data = data;
    } else if(data) {
        due = netatmo_poll_row_due(&sensor->poll_rows, data, now);
    } else if(sensor) {
        due = !sensor->last_row || now - sensor->last_row >= BASE_ROW_MS ||
              (*cycle_ms && !sensor->cycle_saved);
    }
    if(due && sensor) {
        sensor->unheard_rows.data = sensor->unheard; /* in this row */
    } else if(sensor && netatmo_poll_row_due(&sensor->unheard_rows, sensor->unheard, now)) {
        due = true;
        base->poll_data = 0; /* not its turn */
    }
    if(due && sensor) {
        sensor->last_row = now ? now : 1;
        if(*cycle_ms) sensor->cycle_saved = true;
        *counts = sensor->poll_counts;
        memset(&sensor->poll_counts, 0, sizeof(sensor->poll_counts));
    }
    furi_mutex_release(app->mutex);
    return due;
}

/* Heating modules send all their values every 11 s, so not each frame is saved: see
 * netatmo_heating_row_due().  Adds the values that only came in earlier frames. */
bool heating_row_due(App* app, NetatmoReading* reading) {
    bool due = false;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    Sensor* sensor = sensor_find(app, reading->id);
    if(sensor) {
        netatmo_valve_merge(reading, &sensor->data);
        due = netatmo_heating_row_due(&sensor->poll_rows, reading, furi_get_tick());
    }
    furi_mutex_release(app->mutex);
    return due;
}

/* Frames of the experimental frequencies, see netatmo_raw_row_due(); also of a device that is
 * not listed yet, as it might be the only one that is ever received */
bool raw_row_due(App* app, const NetatmoReading* reading) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    Sensor* sensor = sensor_find(app, reading->id);
    bool due = !sensor || netatmo_raw_row_due(&sensor->poll_rows, reading, furi_get_tick());
    furi_mutex_release(app->mutex);
    return due;
}

/* Heartbeats, see netatmo_status_row_due(); not of a device that is not listed yet, as it may be
 * noise */
bool status_row_due(App* app, const NetatmoReading* reading) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    Sensor* sensor = sensor_find(app, reading->id);
    const bool due = sensor && netatmo_status_row_due(
                                   &sensor->status_rows,
                                   &sensor->poll_rows,
                                   reading,
                                   sensor->data.kind != NetatmoKindModule,
                                   furi_get_tick());
    furi_mutex_release(app->mutex);
    return due;
}

/* The system volume applies. */
static const NotificationSequence sequence_co2_beep = {
    &message_note_c7,
    &message_delay_100,
    &message_sound_off,
    NULL,
};

/* Called for each CO2 frame: beeps if the level is high. */
void co2_alarm(App* app, uint32_t id) {
    uint16_t ppm = 0;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const Sensor* sensor = sensor_find(app, id);
    if(sensor && co2_is_high(app, sensor)) ppm = sensor->co2_ppm;
    furi_mutex_release(app->mutex);
    if(!ppm || !app->co2_beep) return;
    FURI_LOG_I(TAG, "%08lX high CO2: %u ppm, beep", (unsigned long)id, ppm);
    notification_message(app->notifications, &sequence_co2_beep);
}

/* A reading that looks like one of an outdoor module can come from an indoor one with
 * nearly empty batteries.  That one was seen as an indoor module before. */
void correct_kind(App* app, NetatmoReading* reading) {
    const Sensor* known = sensor_find(app, reading->id);
    bool indoor = known && known->data.kind == NetatmoKindIndoor;
    if(indoor || calibration_find(app, reading->id)) netatmo_as_indoor(reading);
}

void clear_sensors(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    while(app->sensor_count)
        free(app->sensors[--app->sensor_count]);
    app->selected = 0;
    app->picked = false;
    memset(app->unconfirmed, 0, sizeof(app->unconfirmed));
    furi_mutex_release(app->mutex);
}

void remove_device(App* app, uint32_t id) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    for(uint8_t i = 0; i < app->sensor_count; ++i) {
        if(app->sensors[i]->data.id != id) continue;
        remove_sensor_at(app, i);
        app->picked = app->selected > 0;
        break;
    }
    furi_mutex_release(app->mutex);
}

void select_previous(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->sensor_count > 0) {
        app->selected = (app->selected + app->sensor_count - 1) % app->sensor_count;
        app->picked = app->selected > 0;
    }
    furi_mutex_release(app->mutex);
}

void select_next(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->sensor_count > 0) {
        app->selected = (app->selected + 1) % app->sensor_count;
        app->picked = app->selected > 0;
    }
    furi_mutex_release(app->mutex);
}

void cycle_list_reading(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->list_reading = (app->list_reading + 1) % ListReadingCount;
    furi_mutex_release(app->mutex);
}

/* One step back towards the first reading.  False if the list already shows it, or
 * if it is empty and looks the same for all of them. */
bool previous_list_reading(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    bool moved = app->list_reading > 0 && app->sensor_count > 0;
    if(moved) app->list_reading--;
    furi_mutex_release(app->mutex);
    return moved;
}
