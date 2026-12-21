#pragma once
#include <stdbool.h>
#include <stdint.h>
#define FURI_LOG_I(...) ((void)0)
uint32_t furi_get_tick(void);
void furi_delay_ms(uint32_t ms);
uint32_t __get_PRIMASK(void);
void __disable_irq(void);
void __enable_irq(void);
