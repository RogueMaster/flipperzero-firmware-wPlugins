#include "accel_i2c.h"

#include <furi_hal_i2c.h>
#include <math.h>
#include <string.h>

/* Furi HAL 使用包含读写位位置的地址，七位地址须左移。 */
#define ACCEL_ADDRESS        (0x18U << 1U)
#define QMI_ADDRESS          (0x6AU << 1U)
#define QMI_WHO_AM_I         0x00U
#define QMI_CTRL1            0x02U
#define QMI_CTRL2            0x03U
#define QMI_CTRL3            0x04U
#define QMI_GX_L             0x3BU
#define QMI_GYRO_READY       0x02U
#define QMI_CTRL7            0x08U
#define QMI_STATUS0          0x2EU
#define QMI_AX_L             0x35U
#define QMI_ACCEL_READY      0x01U
#define ACCEL_TIMEOUT_MS     5U
#define ACCEL_REG_WHO_AM_I   0x0FU
#define ACCEL_REG_CTRL1      0x20U
#define ACCEL_REG_CTRL4      0x23U
#define ACCEL_REG_STATUS     0x27U
#define ACCEL_REG_OUT_X_L    0x28U
#define ACCEL_AUTO_INCREMENT 0x80U
#define ACCEL_STATUS_ZYXDA   0x08U
#define ACCEL_RAD_TO_DEG     57.29577951308232f

static const FuriHalI2cBusHandle* const accel_bus = &furi_hal_i2c_handle_external;

bool accel_i2c_has_qmi(void) {
    uint8_t who = 0;
    furi_hal_i2c_acquire(accel_bus);
    bool ok =
        furi_hal_i2c_read_reg_8(accel_bus, QMI_ADDRESS, QMI_WHO_AM_I, &who, ACCEL_TIMEOUT_MS);
    furi_hal_i2c_release(accel_bus);
    return ok && who == ACCEL_QMI8658C_ID;
}

/* 显式符号扩展，避免负数右移及超范围无符号转有符号的实现相关行为。 */
static int16_t accel_decode_raw(const uint8_t* bytes, bool qmi) {
    const uint16_t word = (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8U);
    if(qmi) return (int16_t)((word & 0x8000U) ? (int32_t)word - 65536 : word);
    const int32_t counts = (int32_t)(word >> 4U);
    return (int16_t)((counts & 0x0800) ? counts - 4096 : counts);
}

/* Called with the external bus held. */
static bool lis_init(void) {
    uint8_t ctrl1 = 0, ctrl4 = 0;
    bool ok = furi_hal_i2c_write_reg_8(
        accel_bus, ACCEL_ADDRESS, ACCEL_REG_CTRL1, 0x00U, ACCEL_TIMEOUT_MS);
    if(ok) {
        ok = furi_hal_i2c_write_reg_8(
            accel_bus, ACCEL_ADDRESS, ACCEL_REG_CTRL4, 0x88U, ACCEL_TIMEOUT_MS);
    }
    if(ok) {
        ok = furi_hal_i2c_write_reg_8(
            accel_bus, ACCEL_ADDRESS, ACCEL_REG_CTRL1, 0x47U, ACCEL_TIMEOUT_MS);
    }
    if(ok) {
        ok = furi_hal_i2c_read_reg_8(
            accel_bus, ACCEL_ADDRESS, ACCEL_REG_CTRL1, &ctrl1, ACCEL_TIMEOUT_MS);
    }
    if(ok) {
        ok = furi_hal_i2c_read_reg_8(
            accel_bus, ACCEL_ADDRESS, ACCEL_REG_CTRL4, &ctrl4, ACCEL_TIMEOUT_MS);
    }
    return ok && ctrl1 == 0x47U && ctrl4 == 0x88U;
}

static bool write_checked(uint8_t address, uint8_t reg, uint8_t value) {
    uint8_t actual = 0;
    return furi_hal_i2c_write_reg_8(accel_bus, address, reg, value, ACCEL_TIMEOUT_MS) &&
           furi_hal_i2c_read_reg_8(accel_bus, address, reg, &actual, ACCEL_TIMEOUT_MS) &&
           actual == value;
}

static bool qmi_init(bool gyro) {
    return write_checked(QMI_ADDRESS, QMI_CTRL7, 0) &&
           write_checked(QMI_ADDRESS, QMI_CTRL1, 0x40U) && /* auto-increment, little endian */
           write_checked(QMI_ADDRESS, QMI_CTRL2, gyro ? 0x06U : 0x07U) &&
           (!gyro || write_checked(QMI_ADDRESS, QMI_CTRL3, 0x56U)) && /* 512 dps, 112.1 Hz */
           write_checked(QMI_ADDRESS, QMI_CTRL7, gyro ? 0x03U : 0x01U);
}

static bool init_sensor(AccelI2c* accel, bool allow_sc7a20_candidate, bool gyro) {
    if(!accel) return false;
    /* Do not lose ownership after a failed sleep/re-probe: stop the known
     * device first, retaining identified so callers can retry on bus failure. */
    if(accel->identified && !accel_i2c_deinit(accel)) return false;
    memset(accel, 0, sizeof(*accel));

    uint8_t who = 0;
    furi_hal_i2c_acquire(accel_bus);
    if(!gyro &&
       furi_hal_i2c_read_reg_8(
           accel_bus, ACCEL_ADDRESS, ACCEL_REG_WHO_AM_I, &who, ACCEL_TIMEOUT_MS) &&
       (who == 0x33U || (allow_sc7a20_candidate && who == 0x11U))) {
        accel->identified = true;
        accel->initialized = lis_init();
    } else if(
        furi_hal_i2c_read_reg_8(accel_bus, QMI_ADDRESS, QMI_WHO_AM_I, &who, ACCEL_TIMEOUT_MS) &&
        who == ACCEL_QMI8658C_ID) {
        accel->identified = true;
        accel->initialized = qmi_init(gyro);
        accel->gyro_enabled = gyro && accel->initialized;
    }
    accel->who_am_i = who;
    furi_hal_i2c_release(accel_bus);
    if(!accel->initialized) accel_i2c_deinit(accel);
    return accel->initialized;
}

bool accel_i2c_init(AccelI2c* accel, bool allow_sc7a20_candidate) {
    return init_sensor(accel, allow_sc7a20_candidate, false);
}

bool accel_i2c_init_gyro(AccelI2c* accel) {
    return init_sensor(accel, false, true);
}

bool accel_i2c_read_gyro(AccelI2c* accel, float dps[3]) {
    if(!accel || !accel->gyro_enabled || !dps) return false;
    uint8_t status = 0, data[6];
    furi_hal_i2c_acquire(accel_bus);
    bool ok =
        furi_hal_i2c_read_reg_8(accel_bus, QMI_ADDRESS, QMI_STATUS0, &status, ACCEL_TIMEOUT_MS) &&
        (status & QMI_GYRO_READY) &&
        furi_hal_i2c_read_mem(accel_bus, QMI_ADDRESS, QMI_GX_L, data, 6, ACCEL_TIMEOUT_MS);
    furi_hal_i2c_release(accel_bus);
    if(ok) {
        for(unsigned i = 0; i < 3; ++i)
            dps[i] = accel_decode_raw(data + 2 * i, true) / 64.0f;
    }
    return ok;
}

bool accel_i2c_deinit(AccelI2c* accel) {
    if(!accel) return false;
    accel->gyro_enabled = false;
    accel->initialized = false;
    if(!accel->identified) return true;

    const bool qmi = accel->who_am_i == ACCEL_QMI8658C_ID;
    furi_hal_i2c_acquire(accel_bus);
    bool ok = qmi ? write_checked(QMI_ADDRESS, QMI_CTRL7, 0) :
                    write_checked(ACCEL_ADDRESS, ACCEL_REG_CTRL1, 0);
    furi_hal_i2c_release(accel_bus);
    if(ok) accel->identified = false;
    return ok;
}

bool accel_i2c_read(AccelI2c* accel, AccelI2cSample* sample) {
    if(!accel || !sample || !accel->initialized) return false;

    const bool qmi = accel->who_am_i == ACCEL_QMI8658C_ID;
    const uint8_t address = qmi ? QMI_ADDRESS : ACCEL_ADDRESS;
    const uint8_t output = qmi ? QMI_AX_L : (ACCEL_REG_OUT_X_L | ACCEL_AUTO_INCREMENT);
    uint8_t status = 0;
    uint8_t bytes[6];
    furi_hal_i2c_acquire(accel_bus);
    bool ok = furi_hal_i2c_read_reg_8(
        accel_bus, address, qmi ? QMI_STATUS0 : ACCEL_REG_STATUS, &status, ACCEL_TIMEOUT_MS);
    if(ok && (status & (qmi ? QMI_ACCEL_READY : ACCEL_STATUS_ZYXDA))) {
        ok = furi_hal_i2c_read_mem(
            accel_bus, address, output, bytes, sizeof(bytes), ACCEL_TIMEOUT_MS);
    } else {
        ok = false;
    }
    furi_hal_i2c_release(accel_bus);
    if(!ok) return false;

    const int16_t raw[3] = {
        accel_decode_raw(bytes, qmi),
        accel_decode_raw(bytes + 2, qmi),
        accel_decode_raw(bytes + 4, qmi)};
    if(raw[0] == 0 && raw[1] == 0 && raw[2] == 0) return false;

    /* 先计算候选窗口，零向量时不改变既有窗口及输出。 */
    const uint8_t slot = accel->next_sample;
    const uint8_t count = accel->sample_count < ACCEL_I2C_AVERAGE_SAMPLES ?
                              accel->sample_count + 1U :
                              ACCEL_I2C_AVERAGE_SAMPLES;
    int32_t sums[3];
    for(uint8_t axis = 0; axis < 3U; ++axis) {
        sums[axis] = accel->sums[axis] + raw[axis] - accel->history[slot][axis];
    }
    if(sums[0] == 0 && sums[1] == 0 && sums[2] == 0) return false;

    const float scale = (qmi ? 1.0f / 16384.0f : 0.001f) / (float)count;
    AccelI2cSample result = {
        .raw_x = raw[0],
        .raw_y = raw[1],
        .raw_z = raw[2],
        .x_g = (float)sums[0] * scale,
        .y_g = (float)sums[1] * scale,
        .z_g = (float)sums[2] * scale,
    };
    result.pitch_deg = atan2f(-result.x_g, hypotf(result.y_g, result.z_g)) * ACCEL_RAD_TO_DEG;
    result.roll_deg = atan2f(result.y_g, result.z_g) * ACCEL_RAD_TO_DEG;

    for(uint8_t axis = 0; axis < 3U; ++axis) {
        accel->sums[axis] = sums[axis];
        accel->history[slot][axis] = raw[axis];
    }
    accel->sample_count = count;
    accel->next_sample = (slot + 1U) % ACCEL_I2C_AVERAGE_SAMPLES;
    *sample = result;
    return true;
}
