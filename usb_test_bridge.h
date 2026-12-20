#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef SEADER_USB_TEST_MODE
#include <furi.h>

bool seader_test_bridge_start(void);
void seader_test_bridge_stop(void);
bool seader_test_bridge_virtual_tx(uint8_t port, const uint8_t* data, size_t length);
void seader_test_bridge_bind_sam(FuriStreamBuffer* stream, FuriThread* thread);
void seader_test_bridge_unbind_sam(void);
void seader_test_bridge_bind_uhf(void* context, void (*rx)(void*, const uint8_t*, size_t));
void seader_test_bridge_unbind_uhf(void* context);
bool seader_test_bridge_ready(void);
bool seader_test_bridge_replay_mode(void);
uint8_t seader_test_bridge_replay_board_class(void);
bool seader_test_bridge_open_live_serial(void);
bool seader_test_bridge_faulted(void);
void seader_test_bridge_dump_startup(void);
void seader_test_bridge_bind_app(void* app, void (*control)(void*, uint8_t));
void seader_test_bridge_event(uint8_t code, const uint8_t* data, size_t length);
#endif
