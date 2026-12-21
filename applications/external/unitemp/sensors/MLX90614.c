/*
    Unitemp - Universal temperature reader
    Copyright (C) 2022-2026  Victor Nikitchuk (https://github.com/quen0n)
    Contributed by Leptopt1los (https://github.com/Leptopt1los)

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/
#include "MLX90614.h"
#include "../interfaces/i2c_sensor.h"

#include <bit_lib.h>

// Default slave address (7 bits)
#define MLX90614_I2C_ADDR (0x5A << 1)

// RAM registers
#define MLX90614_REG_TOBJ1 0x07
#define MLX90614_REG_TA    0x06

// Temperature conversion constant: 0.02 K per LSB
#define MLX90614_LSB_KELVIN    0.02f
// Kelvin to Celsius offset
#define MLX90614_KELVIN_OFFSET 273.15f

const SensorModel MLX90614 = {
    .modelname = "MLX90614",
    .interface = &unitemp_i2c,
    .data_type = UT_DATA_TYPE_TEMP,
    .polling_interval = 500,
    .allocator = unitemp_MLX90614_alloc,
    .mem_releaser = unitemp_MLX90614_free,
    .initializer = unitemp_MLX90614_init,
    .deinitializer = unitemp_MLX90614_deinit,
    .updater = unitemp_MLX90614_update};

bool unitemp_MLX90614_alloc(Sensor* sensor, char* args) {
    UNUSED(args);
    I2CSensor* i2c_sensor = (I2CSensor*)sensor->instance;

    // Default slave address 0x5A (7 bits)
    i2c_sensor->min_i2c_adress = MLX90614_I2C_ADDR;
    i2c_sensor->max_i2c_adress = MLX90614_I2C_ADDR;
    return true;
}

bool unitemp_MLX90614_free(Sensor* sensor) {
    UNUSED(sensor);
    return true;
}

bool unitemp_MLX90614_init(Sensor* sensor) {
    UNUSED(sensor);
    return true;
}

bool unitemp_MLX90614_deinit(Sensor* sensor) {
    UNUSED(sensor);
    return true;
}

/**
 * @brief Perform an SMBus Read Word with a repeated START
 *
 * MLX90614 requires the command byte to be followed by a repeated START
 * before reading the data. furi_hal_i2c_read_mem() / furi_hal_i2c_trx()
 * generate a STOP between the write and read, which the sensor ignores.
 *
 * @param i2c_sensor Pointer to sensor instance
 * @param cmd RAM/EEPROM command byte
 * @param data Buffer for received bytes
 * @param len Number of bytes to read
 * @return true if the transaction succeeded
 */
static bool
    unitemp_MLX90614_read_word(I2CSensor* i2c_sensor, uint8_t cmd, uint8_t* data, size_t len) {
    const uint32_t timeout = 10;
    unitemp_i2c_acquire(i2c_sensor->i2c_handle);
    bool status = furi_hal_i2c_tx_ext(
        i2c_sensor->i2c_handle,
        i2c_sensor->current_i2c_adress,
        false,
        &cmd,
        1,
        FuriHalI2cBeginStart,
        FuriHalI2cEndAwaitRestart,
        timeout);
    if(status) {
        status = furi_hal_i2c_rx_ext(
            i2c_sensor->i2c_handle,
            i2c_sensor->current_i2c_adress,
            false,
            data,
            len,
            FuriHalI2cBeginRestart,
            FuriHalI2cEndStop,
            timeout);
    }
    furi_hal_i2c_release(i2c_sensor->i2c_handle);
    return status;
}

SensorStatus unitemp_MLX90614_update(Sensor* sensor) {
    I2CSensor* i2c_sensor = (I2CSensor*)sensor->instance;
    const uint8_t cmd = MLX90614_REG_TOBJ1;
    uint8_t buff[3];

    // SMBus Read Word: LSB, MSB, PEC
    if(!unitemp_MLX90614_read_word(i2c_sensor, cmd, buff, sizeof(buff)))
        return UT_SENSORSTATUS_TIMEOUT;

    // Verify PEC over the whole message:
    // SA+W, command, SA+R, LSByte, MSByte
    const uint8_t pec_data[5] = {
        (uint8_t)(MLX90614_I2C_ADDR | 0x00),
        cmd,
        (uint8_t)(MLX90614_I2C_ADDR | 0x01),
        buff[0],
        buff[1]};
    // SMBus PEC: CRC-8, polynomial X^8 + X^2 + X + 1, init 0x00
    if((uint8_t)bit_lib_crc8(pec_data, sizeof(pec_data), 0x07, 0x00, false, false, 0x00) !=
       buff[2]) {
        return UT_SENSORSTATUS_BADCRC;
    }

    // MSb of the MSByte is an error flag for linearized temperatures
    if(buff[1] & 0x80) {
        return UT_SENSORSTATUS_ERROR;
    }

    // Little-endian raw value: LSByte first, then MSByte
    uint16_t raw = (uint16_t)bit_lib_bytes_to_num_le(buff, 2);
    sensor->temperature = raw * MLX90614_LSB_KELVIN - MLX90614_KELVIN_OFFSET;
    return UT_SENSORSTATUS_OK;
}
