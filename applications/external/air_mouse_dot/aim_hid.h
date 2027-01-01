#pragma once
#include <furi_ble/profile_interface.h>
#include "aim.h"
/* A Bluetooth mouse, keyboard and media remote in one. */
typedef struct {
    char name[17];
    uint8_t id; /* gives this device an address of its own */
    uint8_t type, way;
} AimHidParams;
extern const FuriHalBleProfileTemplate* aim_hid_profile;
bool aim_hid_mouse(FuriHalBleProfileBase* p, const AimMouse* m);
bool aim_hid_media(FuriHalBleProfileBase* p, uint16_t use);
bool aim_hid_keys(FuriHalBleProfileBase* p, const AimKeys* k);
uint8_t aim_hid_link(uint8_t* code);
bool aim_hid_open(void);
uint32_t aim_hid_downs(void); /* how many times a link has really ended */
uint32_t aim_hid_interval_us(void); /* how often the other side listens */

/* what the link went through, for link_log.txt; no addresses, codes or keys */
void aim_log(uint16_t what, uint16_t x, uint32_t y);
int aim_log_line(int i, char* out, size_t n); /* 0: no more */
