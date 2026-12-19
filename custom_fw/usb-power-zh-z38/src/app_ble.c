#include "tl_common.h"
#include "stack/ble/ble.h"
#include "stack/ble/ble_config.h"
#include "stack/ble/ble_common.h"
#include "ble_ota.h"
#include "ports.h"

extern void tn_aes_cmac(u8 *key, u8 *input, int length, u8 *mac);

u8 blt_rxfifo_b[64 * 8], blt_txfifo_b[40 * 8];
my_fifo_t blt_rxfifo = {64, 8, 0, 0, blt_rxfifo_b};
my_fifo_t blt_txfifo = {40, 8, 0, 0, blt_txfifo_b};
u8 mac_public[6];
u8 g_ble_txPowerSet = BLE_DEFAULT_TX_POWER_IDX;

static u8 adv[] = {2, 1, 6, 11, 9, 'Z','H','Z','3','8','_', '0','0','0','0'};
static u8 rev[] = "v00.00 @0x00000";
static u8 challenge[17], key[16], proof[16];
static u8 provisioned, attempted;
static u8 ir_accepted;
static u32 unlocked_at;

static void reset_auth(void)
{
	generateRandomNum(16, challenge);
	challenge[16] = 0;
	attempted = 0;
}

static int authenticate(void *p)
{
	rf_packet_att_data_t *req = p;
	if(!provisioned || attempted || req->rf_len != 7 + 16 || ota_busy){
		return 0;
	}
	attempted = 1;
	u8 expected[16], diff = 0;
	tn_aes_cmac(key, challenge, 16, expected);
	for(int i = 0; i < 16; i++){
		diff |= expected[i] ^ req->dat[i];
	}
	if(!diff){
		unlocked_at = clock_time();
		challenge[16] = 1;
	}
	return 0;
}

static int port_write(void *p)
{
	rf_packet_att_data_t *req = p;
	if(!ota_busy && req->rf_len == 9 && req->dat[0] < sizeof(port_modes) && req->dat[1] <= PORT_ON){
		set_port(req->dat[0], req->dat[1]);
	}
	return 0;
}

static int ir_write(void *p)
{
	rf_packet_att_data_t *req = p;
	if(ota_busy || ir_pending){
		return 0;
	}
	if(req->rf_len == 11){
		if(req->dat[0] != req->dat[1] || (req->dat[2] ^ req->dat[3]) != 0xff){
			return 0;
		}
	}else if(req->rf_len == 25 && !memcmp(req->dat, "\x23\xcb\x26\x01\x00", 5)){
		u8 sum = 0;
		for(int i = 0; i < 17; i++){
			sum += req->dat[i];
		}
		if(sum != req->dat[17]){
			return 0;
		}
	}else{
		return 0;
	}
	ir_size = req->rf_len - 7;
	memcpy(ir_frame, req->dat, ir_size);
	ir_accepted = 1;
	ir_pending = 1;
	return 0;
}

static int ota_write(void *p)
{
	rf_packet_att_data_t *req = p;
	if(ir_pending || !challenge[16] || req->rf_len < 9){
		return 0;
	}
	u16 index = req->dat[0] | (req->dat[1] << 8);
	if(!ota_busy){
		if(clock_time_exceed(unlocked_at, 10000000) || index != 0xff01 || req->rf_len != 9){
			return 0;
		}
	}else if(index == 0xff02 && req->rf_len == 13){
		challenge[16] = 0;
	}else if(index >= OTA_SLOT_SIZE_K * 64 || req->rf_len != 27){
		return 0;
	}
	return otaWrite(p);
}

static u16 primary = GATT_UUID_PRIMARY_SERVICE, characteristic = GATT_UUID_CHARACTER;
static u16 gap = SERVICE_UUID_GENERIC_ACCESS, gatt = SERVICE_UUID_GENERIC_ATTRIBUTE;
static u16 info = SERVICE_UUID_DEVICE_INFORMATION, name_id = GATT_UUID_DEVICE_NAME;
static u16 appearance_id = GATT_UUID_APPEARANCE, appearance = GAP_APPEARE_UNKNOWN;
static u16 changed_id = GATT_UUID_SERVICE_CHANGE, changed[2], ccc_id = GATT_UUID_CLIENT_CHAR_CFG, ccc;
static u16 rev_id = CHARACTERISTIC_UUID_FW_REVISION_STRING;
static u8 read_prop = CHAR_PROP_READ, indicate = CHAR_PROP_INDICATE;
static u8 write_prop = CHAR_PROP_WRITE, ota_prop = CHAR_PROP_READ | CHAR_PROP_WRITE_WITHOUT_RSP;
#define UUID(n) {0x12,n,13,12,11,10,9,8,7,6,5,4,3,2,1,0}
static u8 service[] = UUID(0x19), ota_id[] = UUID(0x2b);
static u8 challenge_id[] = UUID(0x2c), proof_id[] = UUID(0x2d), ota_data;
static u8 port_id[] = UUID(0x2e), status_id[] = UUID(0x2f), port_cmd[2];
static u8 ir_id[] = UUID(0x30), ir_prop = CHAR_PROP_WRITE | CHAR_PROP_READ;

#define READ(count, id, val) {count, ATT_PERMISSIONS_READ, 2, sizeof(val), (u8*)&id, (u8*)&val, NULL, NULL}
#define PROP(val) READ(0, characteristic, val)
static const attribute_t attrs[] = {
	{25, 0, 0, 0, 0, 0, NULL, NULL},
	READ(5, primary, gap),
	PROP(read_prop),
	{0, ATT_PERMISSIONS_READ, 2, sizeof(adv)-5, (u8*)&name_id, adv+5, NULL, NULL},
	PROP(read_prop),
	READ(0, appearance_id, appearance),
	READ(4, primary, gatt),
	PROP(indicate),
	READ(0, changed_id, changed),
	{0, ATT_PERMISSIONS_RDWR, 2, 2, (u8*)&ccc_id, (u8*)&ccc, NULL, NULL},
	READ(3, primary, info),
	PROP(read_prop),
	{0, ATT_PERMISSIONS_READ, 2, sizeof(rev)-1, (u8*)&rev_id, rev, NULL, NULL},
	READ(13, primary, service),
	PROP(ota_prop),
	{0, ATT_PERMISSIONS_RDWR, 16, 1, ota_id, &ota_data, ota_write, otaRead},
	PROP(read_prop),
	{0, ATT_PERMISSIONS_READ, 16, sizeof(challenge), challenge_id, challenge, NULL, NULL},
	PROP(write_prop),
	{0, ATT_PERMISSIONS_WRITE, 16, sizeof(proof), proof_id, proof, authenticate, NULL},
	PROP(write_prop),
	{0, ATT_PERMISSIONS_WRITE, 16, sizeof(port_cmd), port_id, port_cmd, port_write, NULL},
	PROP(read_prop),
	{0, ATT_PERMISSIONS_READ, 16, sizeof(port_modes), status_id, port_modes, NULL, NULL},
	PROP(ir_prop),
	{0, ATT_PERMISSIONS_RDWR, 16, 1, ir_id, &ir_accepted, ir_write, NULL},
};

void resume_advertising(void)
{
	reset_auth();
	ccc = 0;
	ir_accepted = 0;
	bls_ll_setAdvParam(32, 40, ADV_TYPE_CONNECTABLE_UNDIRECTED, OWN_ADDRESS_PUBLIC,
		0, NULL, BLT_ENABLE_ADV_ALL, ADV_FP_NONE);
	bls_ll_setAdvEnable(BLC_ADV_ENABLE);
}

static void disconnected(u8 e, u8 *p, int n)
{
	if(!ir_pending){
		resume_advertising();
	}
}

static void hex(u8 *dst, u32 value, int len)
{
	while(len){
		dst[--len] = "0123456789ABCDEF"[value & 15];
		value >>= 4;
	}
}

void user_ble_init(void)
{
	u8 record[20], rsp[18] = {17, 7};
	flash_read_page(OTA_KEY_ADDR, sizeof(record), record);
	provisioned = !memcmp(record+16, "ZH38", 4);
	memcpy(key, record, 16);
	flash_read_page(CFG_MAC_ADDRESS, 6, mac_public);
	hex(adv+11, mac_public[0] | (mac_public[1] << 8), 4);
	hex(rev+1, APP_RELEASE, 2);
	hex(rev+4, APP_BUILD, 2);
	hex(rev+10, ota_runningAddr, 5);
	memcpy(rsp+2, service, 16);

	bls_smp_configParingSecurityInfoStorageAddr(CFG_NV_START_FOR_BLE);
	blc_ll_initBasicMCU();
	blc_ll_initStandby_module(mac_public);
	blc_ll_initAdvertising_module(mac_public);
	blc_ll_initSlaveRole_module();
	blc_ll_initPowerManagement_module();
	blc_gap_peripheral_init();
	bls_att_setAttributeTable((u8 *)attrs);
	blc_l2cap_register_handler(blc_l2cap_packet_receive);
	blc_att_setRxMtuSize(23);
	blc_smp_setSecurityLevel(No_Security);
	bls_ll_setAdvData(adv, sizeof(adv));
	bls_ll_setScanRspData(rsp, sizeof(rsp));
	bls_app_registerEventCallback(BLT_EV_FLAG_TERMINATE, disconnected);
	bls_pm_setSuspendMask(SUSPEND_DISABLE);
	resume_advertising();
}
