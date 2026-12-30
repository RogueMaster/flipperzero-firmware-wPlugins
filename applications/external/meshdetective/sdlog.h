/* Files on the SD card: the packet log and raw captures. */
#pragma once

#include "lora.h"
#include "mesh.h"

#include <datetime/datetime.h>
#include <storage/storage.h>

/* Append one line to packets.csv. mesh is NULL when there is nothing to show for it. */
bool sdlog_packet(
    Storage* storage,
    const DateTime* now,
    int rssi,
    LoraStatus status,
    const LoraPacket* lora,
    const MeshPacket* mesh);

/* Write a capture as a Flipper RAW .sub file, keeping every pulse. */
bool sdlog_capture(Storage* storage, const DateTime* now, const uint16_t* pulses, size_t count);
