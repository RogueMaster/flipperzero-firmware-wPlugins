#include "tl_common.h"

extern void irq_blt_sdk_handler(void);

_attribute_ram_code_ void irq_handler(void)
{
	irq_blt_sdk_handler();
}
