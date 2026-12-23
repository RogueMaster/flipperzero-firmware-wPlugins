#include "transport_hid.h"

#include <furi_hal_usb_hid.h>

#include "transport_bluetooth.h"
#include "transport_usb.h"

struct Transport {
    FuriMessageQueue* link_queue;

    const TransportLink* link;
    void* instance;
};

static const uint16_t transport_hid_keys[TransportKeyMAX] = {
    [TransportKeyArrowDown] = HID_KEYBOARD_DOWN_ARROW,
    [TransportKeyArrowLeft] = HID_KEYBOARD_LEFT_ARROW,
    [TransportKeyArrowRight] = HID_KEYBOARD_RIGHT_ARROW,
    [TransportKeyArrowUp] = HID_KEYBOARD_UP_ARROW,
    /* The USB tables name Backspace DELETE, and the Delete key DELETE_FORWARD. */
    [TransportKeyBackspace] = HID_KEYBOARD_DELETE,
    [TransportKeyControlA] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_A,
    [TransportKeyControlB] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_B,
    [TransportKeyControlC] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_C,
    [TransportKeyControlD] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_D,
    [TransportKeyControlE] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_E,
    [TransportKeyControlF] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_F,
    [TransportKeyControlG] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_G,
    [TransportKeyControlH] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_H,
    [TransportKeyControlI] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_I,
    [TransportKeyControlJ] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_J,
    [TransportKeyControlK] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_K,
    [TransportKeyControlL] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_L,
    [TransportKeyControlM] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_M,
    [TransportKeyControlN] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_N,
    [TransportKeyControlO] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_O,
    [TransportKeyControlP] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_P,
    [TransportKeyControlQ] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_Q,
    [TransportKeyControlR] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_R,
    [TransportKeyControlS] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_S,
    [TransportKeyControlT] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_T,
    [TransportKeyControlU] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_U,
    [TransportKeyControlV] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_V,
    [TransportKeyControlW] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_W,
    [TransportKeyControlX] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_X,
    [TransportKeyControlY] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_Y,
    [TransportKeyControlZ] = KEY_MOD_LEFT_CTRL | HID_KEYBOARD_Z,
    [TransportKeyDelete] = HID_KEYBOARD_DELETE_FORWARD,
    [TransportKeyEnd] = HID_KEYBOARD_END,
    [TransportKeyEnter] = HID_KEYBOARD_RETURN,
    [TransportKeyEsc] = HID_KEYBOARD_ESCAPE,
    [TransportKeyHome] = HID_KEYBOARD_HOME,
    [TransportKeyPageDown] = HID_KEYBOARD_PAGE_DOWN,
    [TransportKeyPageUp] = HID_KEYBOARD_PAGE_UP,
    [TransportKeySpace] = HID_KEYBOARD_SPACEBAR,
    [TransportKeyTab] = HID_KEYBOARD_TAB,
};

static const TransportLink* const transport_hid_links[LinkMAX] = {
    [LinkBluetooth] = &transport_bluetooth,
    [LinkUsb] = &transport_usb,
};

static void transport_hid_open(Transport* transport, Link link) {
    transport->link = transport_hid_links[link];
    transport->instance = transport->link->alloc(transport->link_queue);
}

static void transport_hid_close(Transport* transport) {
    transport->link->free(transport->instance);
}

Transport* transport_hid_alloc(FuriMessageQueue* link_queue, Link link) {
    Transport* transport = malloc(sizeof(Transport));
    transport->link_queue = link_queue;
    transport_hid_open(transport, link);

    return transport;
}

void transport_hid_free(Transport* transport) {
    transport_hid_close(transport);
    free(transport);
}

/* A report of a link up that one link left queued would read as the other's. */
void transport_hid_set_link(Transport* transport, Link link) {
    if(transport_hid_links[link] == transport->link) {
        return;
    }

    transport_hid_close(transport);
    furi_message_queue_reset(transport->link_queue);
    transport_hid_open(transport, link);
}

void transport_key_down(Transport* transport, TransportKey key) {
    transport->link->key_down(transport->instance, transport_hid_keys[key]);
}

void transport_key_up(Transport* transport, TransportKey key) {
    transport->link->key_up(transport->instance, transport_hid_keys[key]);
}

void transport_offer(Transport* transport) {
    transport->link->offer(transport->instance);
}

void transport_withdraw(Transport* transport) {
    transport->link->withdraw(transport->instance);
}
