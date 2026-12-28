#pragma once
#define FP_BUILD_PRODUCTION     1
#define FP_VERSION_STRING       "4.6.0"
#define FP_VAULT_PATH           "/ext/apps_data/flipperpass/vault.db"
#define FP_VAULT_TMP_PATH       "/ext/apps_data/flipperpass/vault.tmp"
#define FP_VAULT_BAK_PATH       "/ext/apps_data/flipperpass/vault.db.bak"
#define FP_DATA_DIR             "/ext/apps_data/flipperpass"
#define FP_FVLT2_HEADER_SIZE    512u
#define FP_KEY_SIZE             32u
#define FP_NONCE_SIZE           12u
#define FP_TAG_SIZE             16u
#define FP_VAULT_ID_SIZE        16u
#define FP_DEVICE_IV_SIZE       16u
#define FP_MAX_RECORDS          32u
#define FP_MASTER_MIN           4u
#define FP_AUTH_DELAY_MS        3000u
#define FP_REVEAL_MS            30000u
#define FP_HID_COUNTDOWN_MS     5000u
#define FP_HID_CONNECT_MS       5000u
#define FP_MASTER_MAX           64u
#define FP_PBKDF2_ITERATIONS    120000u
#define FP_PBKDF2_MIN           60000u
#define FP_PBKDF2_MAX           500000u
#define FP_AUTOLOCK_MS          60000u
#define FP_DEVICE_SLOT          11u
#define FP_RECORD_PT_MAX        512u
#define FP_RECORD_CT_MAX        FP_RECORD_PT_MAX
#define FP_RECORD_ENVELOPE_SIZE 80u
#define FP_INDEX_PT_MAX         4096u
#define FP_INDEX_ENVELOPE_SIZE  48u

#define FP_TRANSFER_PATH FP_DATA_DIR "/transfer.fvlt2"
#define FP_CHECKPOINT_A  FP_DATA_DIR "/checkpoint.a"
#define FP_CHECKPOINT_B  FP_DATA_DIR "/checkpoint.b"
#define FP_CODE_LEN      32u

#define FP_RESTORE_ARCHIVE FP_DATA_DIR "/before-restore"
