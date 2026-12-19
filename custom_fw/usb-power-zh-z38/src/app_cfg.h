#ifndef _APP_CFG_H_
#define _APP_CFG_H_

#include "version_cfg.h"

#define DEBUG_ENABLE					0
#define UART_PRINTF_MODE				0
#define USB_PRINTF_MODE					0

#define PM_ENABLE						0
#define PA_ENABLE						0

#define CLOCK_SYS_CLOCK_HZ				24000000

#include "board.h"

#define USE_READ_ADC_CALIBRATION		0
#define MODULE_WATCHDOG_ENABLE			0
#define MODULE_UART_ENABLE				0

#define BLE_DEFAULT_TX_POWER_IDX		RF_POWER_P10p46dBm
#define OTA_SLOT_ADDR					0x40000
#define OTA_SLOT_SIZE_K					208
#define OTA_TIMEOUT_US					120000000
#define OTA_KEY_ADDR					0x3f000

typedef enum{
	EV_POLL_IDLE,
	EV_POLL_MAX,
}ev_poll_e;

#endif
