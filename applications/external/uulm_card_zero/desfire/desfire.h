#pragma once

#include "desfire_transport.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Outcome of a DESFire command. */
typedef enum {
    DesfireStatusOk,
    DesfireStatusTransportError, /**< Card did not answer, e.g. it left the field. */
    DesfireStatusMalformedResponse, /**< Answer does not match the DESFire protocol. */
    DesfireStatusNotDesfire, /**< Card answered with a plain ISO status, it does not speak DESFire. */
    DesfireStatusApplicationNotFound,
    DesfireStatusFileNotFound,
    DesfireStatusWrongFileType, /**< File exists but is not of the requested type. */
    DesfireStatusPermissionDenied,
    DesfireStatusAuthenticationError,
    DesfireStatusCardError, /**< Any other error status reported by the card. */
} DesfireStatus;

#define DESFIRE_AID_SIZE   (3U)
#define DESFIRE_UID_SIZE   (7U)
#define DESFIRE_BATCH_SIZE (5U)

/** Application identifier, bytes in the order they are sent to the card. */
typedef struct {
    uint8_t bytes[DESFIRE_AID_SIZE];
} DesfireAid;

typedef uint8_t DesfireFileId;

/** Hardware or software part of the GetVersion answer. */
typedef struct {
    uint8_t vendor_id;
    uint8_t type;
    uint8_t subtype;
    uint8_t major_version;
    uint8_t minor_version;
    uint8_t storage_size; /**< Encoded, see desfire_version_get_storage_bytes(). */
    uint8_t protocol;
} DesfireVersionInfo;

/** Answer of the GetVersion command. */
typedef struct {
    DesfireVersionInfo hardware;
    DesfireVersionInfo software;
    uint8_t uid[DESFIRE_UID_SIZE];
    uint8_t batch[DESFIRE_BATCH_SIZE];
    uint8_t production_week;
    uint8_t production_year;
} DesfireVersion;

/** Chip generation, derived from the hardware version. */
typedef enum {
    DesfireGenerationUnknown,
    DesfireGenerationEv0,
    DesfireGenerationEv1,
    DesfireGenerationEv2,
    DesfireGenerationEv3,
} DesfireGeneration;

/** Settings of a value file. */
typedef struct {
    int32_t lower_limit;
    int32_t upper_limit;
    /** Payment systems commonly store the last debited amount here. */
    int32_t limited_credit_value;
    bool limited_credit_enabled;
} DesfireValueFileSettings;

/** Read manufacturing data: chip type, version, storage size and UID. */
DesfireStatus desfire_get_version(const DesfireTransport* transport, DesfireVersion* version);

/** Select an application; following file commands refer to it. */
DesfireStatus desfire_select_application(const DesfireTransport* transport, const DesfireAid* aid);

/** Read length bytes starting at offset from a standard or backup data file. */
DesfireStatus desfire_read_data(
    const DesfireTransport* transport,
    DesfireFileId file_id,
    uint32_t offset,
    uint8_t* data,
    size_t length);

/** Read the current value of a value file. */
DesfireStatus
    desfire_get_value(const DesfireTransport* transport, DesfireFileId file_id, int32_t* value);

/** Read the settings of a value file. Fails with WrongFileType for other files. */
DesfireStatus desfire_get_value_file_settings(
    const DesfireTransport* transport,
    DesfireFileId file_id,
    DesfireValueFileSettings* settings);

DesfireGeneration desfire_version_get_generation(const DesfireVersion* version);

/** Human readable generation, e.g. "EV1". */
const char* desfire_generation_get_name(DesfireGeneration generation);

/**
 * Storage size in bytes. If the card reports a size between two powers of two,
 * the lower bound is returned.
 */
uint32_t desfire_version_get_storage_bytes(const DesfireVersion* version);

#ifdef __cplusplus
}
#endif
