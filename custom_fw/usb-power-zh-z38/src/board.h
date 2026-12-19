#ifndef _BOARD_H_
#define _BOARD_H_

#define LED_ON					1
#define LED_OFF					0
#define PC3_OUTPUT_ENABLE		1
#define PC2_INPUT_ENABLE		1
#define PULL_WAKEUP_SRC_PC2		PM_PIN_PULLUP_10K
#define PB4_OUTPUT_ENABLE		1
#define PB5_OUTPUT_ENABLE		1
#define GPIO_IR_POWER			GPIO_PB5
#define GPIO_IR					GPIO_PD4
#define PD4_FUNC				AS_GPIO
#define PD4_OUTPUT_ENABLE		1
#define PD4_INPUT_ENABLE		1
#define PD4_DATA_OUT			0
#define PC3_DATA_OUT			0
#define PB4_DATA_OUT			0
#define PB5_DATA_OUT			0
#define GPIO_LED				GPIO_PD2
#define PD2_FUNC				AS_GPIO
#define PD2_OUTPUT_ENABLE		1
#define PD2_INPUT_ENABLE		1
#define PD2_DATA_OUT			LED_OFF

#endif
