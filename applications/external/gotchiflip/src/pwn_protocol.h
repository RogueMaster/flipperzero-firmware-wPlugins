#pragma once

#include "pwn_state.h"
#include "pwn_pcap.h"

// Parses one line from the ESP32 and updates the shared state.
// If pcap is non-NULL and the line is a FRAME, it's enqueued for writing.
// Unknown verbs are logged and ignored (forward compatibility).
void pwn_protocol_handle_line(PwnState* state, PwnPcap* pcap, const char* line);
