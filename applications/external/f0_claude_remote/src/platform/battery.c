#include "battery.h"

#include <furi_hal_power.h>
#include <power/power_service/power.h>

#include "../core/charging.h"

struct Battery {
    BatteryCallback callback;
    void* context;

    FuriEventLoop* event_loop;
    FuriMessageQueue* queue;

    Power* power;
    FuriPubSubSubscription* subscription;

    uint8_t charge;
    bool charging;
};

/* Runs on the power service's 1 KiB thread under its pubsub's lock (power.c:162-169,
 * pubsub.c:84-98), and event_loop.h binds its functions to the loop's own thread. */
static void battery_event_callback(const void* message, void* context) {
    Battery* battery = context;
    furi_message_queue_put(battery->queue, message, 0);
}

static void battery_queue_callback(FuriEventLoopObject* object, void* context) {
    Battery* battery = context;
    PowerEvent event;
    furi_check(furi_message_queue_get(object, &event, 0) == FuriStatusOk);

    switch(event.type) {
    case PowerEventTypeBatteryLevelChanged:
        battery->charge = event.data.battery_level;
        break;
    case PowerEventTypeStartCharging:
        battery->charging = true;
        break;
    case PowerEventTypeStopCharging:
    case PowerEventTypeFullyCharged:
        battery->charging = false;
        break;
    }

    battery->callback(battery->charge, battery->charging, battery->context);
}

/* Subscribes before reading: a change published between the two would otherwise be lost.
 * An event queued before the read is older than it, and every change since follows it. */
Battery* battery_alloc(FuriEventLoop* event_loop, BatteryCallback callback, void* context) {
    Battery* battery = malloc(sizeof(Battery));
    battery->callback = callback;
    battery->context = context;
    battery->event_loop = event_loop;
    battery->queue = furi_message_queue_alloc(8, sizeof(PowerEvent));
    furi_event_loop_subscribe_message_queue(
        event_loop, battery->queue, FuriEventLoopEventIn, battery_queue_callback, battery);
    battery->power = furi_record_open(RECORD_POWER);
    battery->subscription =
        furi_pubsub_subscribe(power_get_pubsub(battery->power), battery_event_callback, battery);

    PowerInfo info;
    power_get_info(battery->power, &info);
    battery->charge = info.charge;
    battery->charging =
        charging_now(info.is_charging, info.charge, furi_hal_power_is_charging_done());
    battery->callback(battery->charge, battery->charging, battery->context);

    return battery;
}

void battery_free(Battery* battery) {
    furi_pubsub_unsubscribe(power_get_pubsub(battery->power), battery->subscription);
    furi_record_close(RECORD_POWER);
    furi_event_loop_unsubscribe(battery->event_loop, battery->queue);
    furi_message_queue_free(battery->queue);
    free(battery);
}
