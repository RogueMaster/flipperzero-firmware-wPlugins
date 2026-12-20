#pragma once

#include "seader_bridge.h"
#include "uhf_logic.h"

typedef struct Seader Seader;
typedef struct I2CCommand I2CCommand_t;

#define SEADER_UHF_MODULE_VERSION_MAX_LEN 48U
#define SEADER_UHF_EPC_MAX_LEN            32U
#define SEADER_UHF_TID_MAX_LEN            32U
#define SEADER_UHF_USER_DATA_MAX_LEN      80U

typedef enum {
    SeaderUhfModulePresenceAbsent = 0,
    SeaderUhfModulePresencePresent = 1,
} SeaderUhfModulePresence;

typedef enum {
    SeaderUhfModuleFamilyUnknown = 0,
    SeaderUhfModuleFamilyM100,
    SeaderUhfModuleFamilyQM100,
} SeaderUhfModuleFamily;

typedef enum {
    SeaderUhfHardwareClassUnknown = 0,
    SeaderUhfHardwareClass20dBm,
    SeaderUhfHardwareClass26dBm,
    SeaderUhfHardwareClass30dBm,
} SeaderUhfHardwareClass;

typedef struct {
    SeaderUhfModuleFamily family;
    SeaderUhfHardwareClass hardware_class;
    uint32_t baudrate;
    uint16_t query_word;
    uint8_t inventory_mode;
} SeaderUhfModuleProfile;

typedef struct {
    uint8_t epc[SEADER_UHF_EPC_MAX_LEN];
    size_t epc_len;
    uint8_t public_epc[12];
    size_t public_epc_len;
    bool starting_private;
    uint8_t public_tid[SEADER_UHF_TID_MAX_LEN];
    size_t public_tid_len;
    uint8_t private_tid[SEADER_UHF_TID_MAX_LEN];
    size_t private_tid_len;
    uint8_t sam_csn[SEADER_UHF_NORMALIZED_CSN_LEN];
    size_t sam_csn_len;
    uint8_t user_data[SEADER_UHF_USER_DATA_MAX_LEN];
    size_t user_data_len;
    uint8_t access_password[4];
    size_t access_password_len;
} SeaderUhfTagSnapshot;

typedef enum {
    SeaderUhfReadModeNone,
    SeaderUhfReadModeSio,
    SeaderUhfReadModeEpc,
    SeaderUhfReadModeTid,
    SeaderUhfReadModeRelock,
} SeaderUhfReadMode;

typedef enum {
    SeaderUhfErrorNone,
    SeaderUhfErrorOpen,
    SeaderUhfErrorRadio,
    SeaderUhfErrorSelect,
    SeaderUhfErrorQtRead,
    SeaderUhfErrorQtPeek,
    SeaderUhfErrorPrivateSelect,
    SeaderUhfErrorPrivateTid,
    SeaderUhfErrorPrivateUser,
    SeaderUhfErrorRestore,
    SeaderUhfErrorRfOff,
    SeaderUhfErrorQtControl,
} SeaderUhfError;

typedef struct SeaderUhf SeaderUhf;
typedef void (*SeaderUhfProgressCallback)(void* context, SeaderUhfProgress phase);

SeaderUhf* seader_uhf_alloc(void);
void seader_uhf_free(SeaderUhf* uhf);

bool seader_uhf_begin(SeaderUhf* uhf);
void seader_uhf_end(SeaderUhf* uhf);
void seader_uhf_set_progress_callback(
    SeaderUhf* uhf,
    SeaderUhfProgressCallback callback,
    void* context);
bool seader_uhf_refresh_presence(SeaderUhf* uhf);
bool seader_uhf_is_available(const SeaderUhf* uhf);
// The tag was switched to its private memory map and has not been confirmed back
bool seader_uhf_relock_pending(const SeaderUhf* uhf);
SeaderUhfError seader_uhf_get_last_error(const SeaderUhf* uhf);
uint16_t seader_uhf_get_last_qt_control(const SeaderUhf* uhf);
// Ends the tag search early; never interrupts an unlock, read, relock sequence
void seader_uhf_request_stop(SeaderUhf* uhf, bool stop);
const SeaderUhfModuleProfile* seader_uhf_get_profile(const SeaderUhf* uhf);
const SeaderUhfTagSnapshot* seader_uhf_get_snapshot(const SeaderUhf* uhf);
const char* seader_uhf_get_hw_version(const SeaderUhf* uhf);
const char* seader_uhf_get_sw_version(const SeaderUhf* uhf);
const uint8_t* seader_uhf_get_version_raw(const SeaderUhf* uhf, size_t* version_len);

SeaderUhfScanResult seader_uhf_inventory_tag(SeaderUhf* uhf, uint8_t supported_families);
bool seader_uhf_set_access_password(SeaderUhf* uhf, const uint8_t* key, size_t key_len);
bool seader_uhf_read_private_data(SeaderUhf* uhf);
bool seader_uhf_relock_only(SeaderUhf* uhf);
