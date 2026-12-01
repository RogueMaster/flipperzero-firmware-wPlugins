// The MMDVM serial port. Two layouts (the USB setting):
//  - PC: the second interface of a dual-CDC setup, so the Flipper's CLI keeps the first
//    (as the USB-UART bridge app does). On a computer, MMDVMHost's [Modem] UARTPort is
//    the Flipper's by-id ...-if02 path (see run-flipper.sh).
//  - Pi-Star: the only interface, with the CLI switched off while the app runs, because
//    Pi-Star and WPSD always open /dev/ttyACM0 for a USB modem.
#pragma once

#include <furi.h>

typedef struct UsbLink UsbLink;

// `notify` is set as a thread flag on `thread` whenever bytes arrive.
UsbLink* usb_link_start(FuriThreadId thread, uint32_t notify_flag, bool single);
void usb_link_stop(UsbLink* link);
size_t usb_link_read(UsbLink* link, uint8_t* buf, size_t max);
void usb_link_write(UsbLink* link, const uint8_t* data, size_t len);
bool usb_link_connected(const UsbLink* link); // the host has the port open (DTR)
