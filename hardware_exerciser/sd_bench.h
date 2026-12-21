#pragma once

#include "protocol.h"

#include <stddef.h>
#include <stdint.h>

// Two 32 MiB on-device phases: 4 KiB append+sync, then 128 KiB read/write+sync.
// Result: flags u8, free-before u64, then bytes/elapsed/p50/p99/max u32 for each phase.
HxStatus he_sd_benchmark(uint8_t* out, size_t out_cap, size_t* out_len);
