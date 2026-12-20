#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SeaderUhfRoutedCommandNone = 0,
    SeaderUhfRoutedCommandGetVersion,
    SeaderUhfRoutedCommandGetProperties,
    SeaderUhfRoutedCommandSetAccessPassword,
    SeaderUhfRoutedCommandGetPrivateData,
} SeaderUhfRoutedCommand;

typedef struct {
    // All spans borrow the input APDU until the synchronous handler returns.
    const uint8_t* route_header;
    const uint8_t* i2c_header;
    uint32_t bus_address;
    SeaderUhfRoutedCommand command;
    const uint8_t* command_value;
    size_t command_value_len;
} SeaderUhfRoutedFrame;

bool seader_uhf_routed_try_parse_apdu(
    const uint8_t* apdu,
    size_t apdu_len,
    SeaderUhfRoutedFrame* frame_out);
