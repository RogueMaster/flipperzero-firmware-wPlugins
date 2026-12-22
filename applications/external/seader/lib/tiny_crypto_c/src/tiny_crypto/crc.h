/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* CRC-32 and the ISO/IEC 14443-3 CRC-16 family over a caller-owned register.
 * Standards: IEEE 802.3 and RFC 1952 (CRC-32), ISO/IEC 14443-3 clauses 6.2.4
 * and 7.2 (CRC_A and CRC_B), MIFARE DESFire command checksums.
 * Configuration: TC_ENABLE_CRC.
 * Limitations: a CRC detects transmission errors. It offers no protection
 * against deliberate modification. Use a MAC for that.
 * Work: every function charges no work budget.
 * Contracts: docs/api.md. Guide: docs/crc.md. */
#ifndef TINY_CRYPTO_CRC_H_
#define TINY_CRYPTO_CRC_H_
#include <tiny_crypto/common.h>

#if TC_ENABLE_CRC
#ifdef __cplusplus
extern "C" {
#endif

/* Initial register values. CRC-32 and CRC_B complement the final register.
 * CRC_A and the DESFire CRC-32 use the register as it stands. */
#define TC_CRC32_INIT UINT32_C(0xffffffff)
#define TC_CRC16_ISO14443A_INIT UINT16_C(0x6363)
#define TC_CRC16_ISO14443B_INIT UINT16_C(0xffff)

#if TC_CRC_ENABLE_32
/** Fold data into *crc with the reflected CRC-32 polynomial 0xEDB88320.
 * Start from TC_CRC32_INIT and complement the final register for the IEEE
 * 802.3 and RFC 1952 value. MIFARE DESFire transmits the uncomplemented
 * register, least significant byte first. Successive calls continue one
 * checksum. data may be NULL when it is empty and must be disjoint from crc.
 * @return TC_OK, or TC_ERROR with *crc unchanged for a NULL crc, a NULL data
 *         with a nonzero length or an overlap. */
TC_status TC_CRC32_update(uint32_t* crc, TC_bytes data);
#endif

#if TC_CRC_ENABLE_16
/** Fold data into *crc with the reflected polynomial 0x8408 (the CRC-16/CCITT
 * family). TC_CRC16_ISO14443A_INIT with no final XOR gives CRC_A, and
 * TC_CRC16_ISO14443B_INIT with a final complement gives CRC_B. Both go on the
 * wire least significant byte first. MIFARE DESFire legacy commands use
 * CRC_A. Same argument contract and return values as TC_CRC32_update. */
TC_status TC_CRC16_update(uint16_t* crc, TC_bytes data);
#endif

#ifdef __cplusplus
}
#endif
#endif /* TC_ENABLE_CRC */

#endif
