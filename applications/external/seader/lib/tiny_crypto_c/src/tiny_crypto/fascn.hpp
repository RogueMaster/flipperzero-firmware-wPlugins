/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* FASC-N numeric fields and PACS encoding. Storage and result contracts
 * follow fascn.h and docs/api.md. Guide: docs/fascn.md. */
#ifndef TINY_CRYPTO_FASCN_HPP_
#define TINY_CRYPTO_FASCN_HPP_

#ifndef __cplusplus
#error Do not include fascn.hpp in a C project, include fascn.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/fascn.h>

#if TC_ENABLE_FASCN
namespace tiny_crypto {
namespace fascn {

typedef ::TC_FASCN fields;

#if TC_FORMAT_SELECTED(FASCN_READ)
/** Check encoding, parity and LRC before replacing the output fields. */
TC_CPP_NODISCARD inline result read(bytes encoded, fields& value) noexcept
{
  return ::TC_FASCN_read(encoded, &value);
}
#endif

#if TC_FORMAT_SELECTED(FASCN_WRITE)
/** Write exactly TC_FASCN_BYTES, including the fixed-width leading zeros. */
TC_CPP_NODISCARD inline result write(const fields& value, buffer encoded) noexcept
{
  return ::TC_FASCN_write(&value, encoded);
}

/** Encode the FASC-N fields into the fixed-size array, including parity and the longitudinal
 * check character. */
TC_CPP_NODISCARD inline result write(const fields& value,
                                     uint8_t (&encoded)[TC_FASCN_BYTES]) noexcept
{
  return write(value, buffer{encoded, sizeof encoded});
}
#endif

} // namespace fascn
} // namespace tiny_crypto
#endif
#endif
