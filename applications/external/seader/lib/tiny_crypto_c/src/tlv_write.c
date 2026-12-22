/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* BER-TLV header writer shared by encoders (OCSP requests, card commands). */
#include <tiny_crypto/common.h>
#if TC_TLV_ENCODE_PROFILES || TC_ENABLE_PIV_COMMAND || TC_ENABLE_PIV_SM_APDU ||                    \
    TC_ENABLE_X509_OCSP_REQUEST || TC_X509_NEEDS_OCSP_REQUEST_ENCODE || TC_SCP_ENABLE_11
#include "internal.h"
#include "tlv_internal.h"
#include <string.h>

/* The length field holds at most three subsequent octets. */
enum { SHORT_FORM_MAX = 0x7f, MAX_LENGTH_OCTETS = 3 };

size_t tc_tlv_header_size(size_t tag_length, size_t value_length)
{
  if (!tag_length || tag_length > TC_TLV_TAG_BYTES)
    return 0;
  /* X.690 8.1.3.4: the short form covers 0 to 127. DER 10.1 and ISO/IEC
   * 7816-4 6.3 ask for the shortest long form above that. */
  if (value_length <= SHORT_FORM_MAX)
    return tag_length + 1;
  const size_t octets = tc_tlv_long_form_octets(value_length);
  return octets <= MAX_LENGTH_OCTETS ? tag_length + 1 + octets : 0;
}

uint8_t* tc_tlv_header_write(uint8_t* out, const uint8_t* tag, size_t tag_length,
                             size_t value_length)
{
  memcpy(out, tag, tag_length);
  out += tag_length;
  return tc_tlv_length_write(out, value_length);
}

#if TC_TLV_ENCODE_PROFILES
static TC_TLV_result encoded_size(TC_bytes tag, size_t value_length, TC_TLV_profile profile,
                                  size_t* size)
{
  TC_TLV_result result = tc_tlv_public_profile(profile, TC_TLV_ENCODE_PROFILES);
  if (result != TC_TLV_OK)
    return result;
  result = tc_tlv_check_profile(profile);
  if (result != TC_TLV_OK)
    return result;
  result = tc_tlv_check_tag(tag, profile);
  if (result != TC_TLV_OK)
    return result;
  const size_t header = tc_tlv_header_size(tag.length, value_length);
  if (!header || value_length > SIZE_MAX - header)
    return TC_TLV_LIMIT;
  *size = header + value_length;
  return TC_TLV_OK;
}

TC_TLV_result TC_TLV_encoded_size(TC_bytes tag, size_t value_length, TC_TLV_profile profile,
                                  size_t* size)
{
  if (!size || !tc_internal_ranges_disjoint(size, sizeof *size, tag.data, tag.length))
    return TC_TLV_ARGUMENT;
  return encoded_size(tag, value_length, profile, size);
}

TC_TLV_result TC_TLV_encode(TC_bytes tag, TC_bytes value, TC_TLV_profile profile, TC_buffer output,
                            size_t* written)
{
  size_t size;
  const TC_bytes input[] = {tag, value};
  const TC_bytes writable[] = {{output.data, output.capacity},
                               {(const uint8_t*)written, sizeof *written}};
  if (!tc_internal_writes_disjoint(writable, 2, input, 2))
    return TC_TLV_ARGUMENT;
  TC_TLV_result result = encoded_size(tag, value.length, profile, &size);
  if (result != TC_TLV_OK)
    return result;
  if (size > output.capacity)
    return TC_TLV_LIMIT;
  uint8_t* content = tc_tlv_header_write(output.data, tag.data, tag.length, value.length);
  if (value.length)
    memcpy(content, value.data, value.length);
  *written = size;
  return TC_TLV_OK;
}
#endif
#endif
