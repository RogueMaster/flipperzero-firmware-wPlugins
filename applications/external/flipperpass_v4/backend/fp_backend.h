#pragma once
#include "../core/fp_types.h"
typedef struct FpBackend FpBackend;
FpBackend* fp_backend_alloc(void);
void fp_backend_free(FpBackend* b);
bool fp_backend_is_unlocked(const FpBackend* b);
FpSecurityMode fp_backend_mode(const FpBackend* b);
FpStatus fp_backend_unlock(FpBackend* b, const uint8_t* master, size_t master_len);
void fp_backend_lock(FpBackend* b);
size_t fp_backend_record_count(FpBackend* b);
FpStatus fp_backend_get_summary(FpBackend* b, size_t index, FpRecordSummary* out);
FpStatus fp_backend_open_record(FpBackend* b, uint32_t id, FpRecordView* out);
void fp_backend_close_record(FpRecordView* view);
FpStatus fp_backend_save_record(FpBackend* b, const FpRecordView* view);
FpStatus fp_backend_delete_record(FpBackend* b, uint32_t id);
FpStatus fp_backend_add_record(FpBackend* b, const FpRecordView* view);
FpStatus fp_backend_generate_password(FpBackend* b, char* out, size_t cap, size_t len);
FpStatus fp_backend_hid_start(FpBackend* b, uint32_t id);
bool fp_backend_hid_poll(FpBackend* b, FpStatus* status);
void fp_backend_hid_cancel(FpBackend* b);
void fp_backend_hid_request_cancel(void);
uint32_t fp_backend_hid_seconds(const FpBackend* b);

FpStatus fp_backend_setup_status(FpBackend* b);
FpStatus fp_backend_reset_vault(FpBackend* b);
FpStatus fp_backend_create(FpBackend* b, const uint8_t* master, size_t length);
FpStatus fp_backend_set_mode(FpBackend* b, FpSecurityMode mode, const uint8_t* master,
                             size_t length);
FpStatus fp_backend_make_recovery_code(char code[FP_CODE_LEN + 1]);
FpStatus fp_backend_enroll_recovery(FpBackend* b, const char* code, const uint8_t* master,
                                    size_t length);
FpStatus fp_backend_transfer(FpBackend* b, const char* recovery, const char* check,
                             const uint8_t* master, size_t length);
bool fp_backend_has_recovery(const FpBackend* b);
FpStatus fp_backend_check_code(FpBackend* b, char code[FP_CODE_LEN + 1]);
FpStatus fp_backend_unlock_checked(FpBackend* b, const uint8_t* master, size_t length,
                                   const char* code);

FpStatus fp_backend_record_details(FpBackend* b, uint32_t id, FpRecordDetails* details);
FpStatus fp_backend_reveal(FpBackend* b, uint32_t id, char output[FP_PASSWORD_MAX + 1]);
FpStatus fp_backend_save_record_confirmed(FpBackend* b, const FpRecordView* record,
                                          const uint8_t* master, size_t length);
FpStatus fp_backend_change_master(FpBackend* b, const uint8_t* old_master, size_t old_length,
                                  const uint8_t* new_master, size_t new_length);
FpStatus fp_backend_inspect_backup(FpBackend* b, const uint8_t* master, size_t length,
                                   FpBackupView* backup);
FpStatus fp_backend_restore_backup(FpBackend* b, const uint8_t* master, size_t length,
                                   const FpBackupView* expected);
