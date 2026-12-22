#ifndef FLIPPER_HAL_H
#define FLIPPER_HAL_H

#include "libghost/ghost_nrf24.h"
#include <stdbool.h>

typedef struct {
    bool otg_enabled_by_us;
} flipper_nrf24_ctx_t;

/* Enables Flipper 5V GPIO rail (for Rabbit Labs 5V MiniBoard) and configures B2 (CE) */
void flipper_hal_init(flipper_nrf24_ctx_t* ctx, ghost_nrf24_hal_t* out_hal);

/* Safely disables 5V OTG (if we enabled it) and resets CE pin */
void flipper_hal_deinit(flipper_nrf24_ctx_t* ctx);

#endif /* FLIPPER_HAL_H */
