#include "tl_common.h"
#include "stack/ble/ble.h"
#include "ble_ota.h"
#include "ports.h"

void user_ble_init(void);

u32 g_u32MacFlashAddr = FLASH_ADDR_OF_MAC_ADDR_512K;
u32 g_u32CfgFlashAddr = FLASH_ADDR_OF_F_CFG_INFO_512K;

static const u32 pins[] = {GPIO_PC3, GPIO_PB4};
u8 port_modes[2];
u8 ir_frame[18];
u8 ir_size;
volatile u8 ir_pending;
static u32 camera_tick;
static u8 camera_led;

static void camera_led_task(void)
{
	if(port_modes[1] == PORT_ON && clock_time_exceed(camera_tick, 500000)){
		camera_tick += 500000 * 16;
		camera_led ^= 1;
		gpio_write(GPIO_LED, camera_led ? LED_ON : LED_OFF);
	}
}

void set_port(u8 index, u8 mode)
{
	if(index == 1 && mode != port_modes[index]){
		camera_tick = clock_time();
		camera_led = mode == PORT_ON;
		gpio_write(GPIO_LED, camera_led ? LED_ON : LED_OFF);
	}
	port_modes[index] = mode;
	gpio_write(pins[index], mode == PORT_ON);
}

_attribute_ram_code_ static void ir_mark(u32 us)
{
	const u32 period = 16000000 / 38000;
	const u32 pulse = period / 3;
	u32 start = clock_time();
	for(u32 edge = 0; edge < us * 16; edge += period){
		if(clock_time() - start < edge + pulse){
			gpio_write(GPIO_IR, 1);
			while(clock_time() - start < edge + pulse){}
			gpio_write(GPIO_IR, 0);
		}
		u32 end = edge + period < us * 16 ? edge + period : us * 16;
		while(clock_time() - start < end){}
	}
}

static void send_ir(void)
{
	const u8 samsung = ir_size == 4;
	const u16 mark = samsung ? 550 : 430;
	const u16 one = samsung ? 1650 : 1250;
	const u16 zero = samsung ? 550 : 390;
	gpio_write(GPIO_IR_POWER, 1);
	sleep_us(10000);
	gpio_write(GPIO_LED, LED_ON);
	for(int repeat = 0; repeat < (samsung ? 1 : 2); repeat++){
		if(repeat){
			sleep_us(17500);
		}
		ir_mark(samsung ? 4500 : 3500);
		sleep_us(samsung ? 4500 : 1700);
		for(int i = 0; i < (samsung ? 4 : 18); i++){
			for(int bit = 0; bit < 8; bit++){
				ir_mark(mark);
				sleep_us(ir_frame[i] & BIT(bit) ? one : zero);
			}
		}
		ir_mark(mark);
	}
	gpio_write(GPIO_IR_POWER, 0);
	gpio_write(GPIO_LED, LED_OFF);
	camera_led = 0;
	camera_tick = clock_time();
}

int main(void)
{
	drv_platform_init();
	gpio_write(GPIO_LED, LED_ON);
	sleep_us(1000000);
	gpio_write(GPIO_LED, LED_OFF);
	app_ota_init();
	user_ble_init();
	ble_radio_init();
	rf_set_power_level_index(BLE_DEFAULT_TX_POWER_IDX);
	drv_enable_irq();

	while(1){
		blt_sdk_main_loop();
		app_ota_task();
		if(ota_busy){
			continue;
		}
		camera_led_task();
		if(ir_pending){
			send_ir();
			ir_pending = 0;
			if(!bls_ll_isConnectState()){
				resume_advertising();
			}
		}
	}

	return 0;
}
