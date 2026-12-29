#pragma once

#include <gui/view.h>
#include "../helpers/subghz_wardriving_types.h"
#include "../helpers/subghz_wardriving_custom_event.h"
#include "../helpers/subghz_wardriving_gps.h"
#include "../subghz_wardriving_history.h"

typedef struct SubGhzViewReceiver SubGhzViewReceiver;

typedef void (*SubGhzViewReceiverCallback)(SubGhzCustomEvent event, void* context);

/** What Read is doing, for the lines around the list */
typedef struct {
    char frequency[12]; // "433.92"
    char preset[24]; // "AM650"
    bool hopping;
    bool bin_raw;
    bool external; // radio module
    SubGhzRepeaterState repeater;
    SubGhzHistoryRoom room;
    SubGhzGpsReport gps;
} SubGhzReceiverStatus;

SubGhzViewReceiver* subghz_view_receiver_alloc(void);

void subghz_view_receiver_free(SubGhzViewReceiver* subghz_receiver);

View* subghz_view_receiver_get_view(SubGhzViewReceiver* subghz_receiver);

void subghz_view_receiver_set_callback(
    SubGhzViewReceiver* subghz_receiver,
    SubGhzViewReceiverCallback callback,
    void* context);

void subghz_view_receiver_set_status(
    SubGhzViewReceiver* subghz_receiver,
    const SubGhzReceiverStatus* status);

/** Signal level, from the next redraw on */
void subghz_receiver_rssi(SubGhzViewReceiver* subghz_receiver, float rssi);

/** The radio sends the signal under the cursor. Call it on every tick meanwhile, it moves a bar */
void subghz_view_receiver_set_sending(SubGhzViewReceiver* subghz_receiver, bool sending);

/** Say something for two seconds, from the next redraw on. Both texts have to stay valid
 *
 * @param failure  something went wrong. It waits until this view is open, and other messages give way
 *                 to it. They give way to a full list too
 */
void subghz_view_receiver_show_message(
    SubGhzViewReceiver* subghz_receiver,
    const char* title,
    const char* info,
    bool failure);

void subghz_view_receiver_drop_message(SubGhzViewReceiver* subghz_receiver);

void subghz_view_receiver_set_lock(SubGhzViewReceiver* subghz_receiver, bool lock);

/** Show the signals of history. Call it after every change there, with history_mutex held or RX
 * stopped */
void subghz_view_receiver_set_rows(SubGhzViewReceiver* subghz_receiver, SubGhzHistory* history);

/** Number of the signal that was under the cursor when OK or Right went down, so that one which
 * arrives meanwhile cannot take its place. See subghz_wardriving_history_get_id() */
uint16_t subghz_view_receiver_get_picked(SubGhzViewReceiver* subghz_receiver);

/** The same as subghz_panel_take_held() */
bool subghz_view_receiver_take_held(SubGhzViewReceiver* subghz_receiver);

void subghz_view_receiver_set_selected(SubGhzViewReceiver* subghz_receiver, uint16_t id);
