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
#ifndef UNITEMP_MLX90614_H_
#define UNITEMP_MLX90614_H_

/**
 * @file MLX90614.h
 * @brief Driver declarations for the MLX90614 IR temperature sensor (I2C/SMBus interface)
 */

#include "../unitemp.h"
#include "../sensors.h"

/**
 * @brief SensorModel instance for the MLX90614 sensor
 */
extern const SensorModel MLX90614;

/**
 * @brief Allocate MLX90614 sensor instance
 *
 * Sets the I2C address range to the factory default 7-bit address 0x5A.
 *
 * @param sensor Pointer to the Sensor object
 * @param args Unused initialization arguments
 * @return true
 */
bool unitemp_MLX90614_alloc(Sensor* sensor, char* args);

/**
 * @brief Release resources for MLX90614 sensor instance
 *
 * @param sensor Pointer to the Sensor object
 * @return true always
 */
bool unitemp_MLX90614_free(Sensor* sensor);

/**
 * @brief Initialize MLX90614 sensor
 *
 * The sensor needs no configuration to report the object temperature.
 *
 * @param sensor Pointer to the Sensor object
 * @return true
 */
bool unitemp_MLX90614_init(Sensor* sensor);

/**
 * @brief Deinitialize MLX90614 sensor
 *
 * @param sensor Pointer to the Sensor object
 * @return true
 */
bool unitemp_MLX90614_deinit(Sensor* sensor);

/**
 * @brief Read object temperature from MLX90614 sensor
 *
 * Reads RAM register TOBJ1 (0x07) using the SMBus Read Word protocol
 * (with repeated START) including PEC verification and converts the
 * 17-bit value to Celsius.
 *
 * @param sensor Pointer to the Sensor object
 * @return UT_SENSORSTATUS_OK on success,
 *         UT_SENSORSTATUS_BADCRC on PEC mismatch,
 *         UT_SENSORSTATUS_ERROR on sensor error flag,
 *         UT_SENSORSTATUS_TIMEOUT on I2C read failure
 */
SensorStatus unitemp_MLX90614_update(Sensor* sensor);

#endif // UNITEMP_MLX90614_H_
