#pragma once

/* User-provided specification for the About page. */
#define LRF_DISTANCE_RANGE_LABEL    "0.03-40m"
#define LRF_DISTANCE_ACCURACY_LABEL "+/-1mm"
/* NDEF URI host emulated on the About page (https:// prefix is added). */
#define LRF_ABOUT_URL               "shop.mtoolstec.com"
#define LRF_ABOUT_URL_LINE1         "shop."
#define LRF_ABOUT_URL_LINE2         "mtoolstec.com"

/* 非默认波特率仅在模组上电后 100ms~3s 收到 0x55 时生效。 */
#define LRF_UART_BAUD              19200u
#define LRF_MEASURE_TIMEOUT_MS     6000u
/* 飞线阶段光学基准位置未实测，不猜测机身长度。实测后填入毫米。 */
#define LRF_REAR_OFFSET_MM         0u
/* SC7A20 的 WHOAMI/寄存器兼容需实物确认，默认只启用 LIS3DH 和 QMI8658C。 */
#define LRF_ALLOW_SC7A20_CANDIDATE false
