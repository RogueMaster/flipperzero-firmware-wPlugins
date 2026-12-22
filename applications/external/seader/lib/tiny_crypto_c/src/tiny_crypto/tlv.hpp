/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* TLV framing, sibling cursors and incremental decoding for tlv.h.
 * Contracts, statuses and lifetimes follow the C header. Conventions:
 * docs/cpp.md. Library-wide contracts: docs/api.md. */
#ifndef TINY_CRYPTO_TLV_HPP_
#define TINY_CRYPTO_TLV_HPP_

#ifndef __cplusplus
#error Do not include tlv.hpp in a C project, include tlv.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/tlv.h>
#if TC_ENABLE_TLV

namespace tiny_crypto {
namespace tlv {

#if TC_TLV_ENCODE_PROFILES
/** Supply a complete encoded tag. The size includes tag, length and value. */
TC_CPP_NODISCARD inline result encoded_size(bytes tag, size_t value_length,
                                            ::TC_TLV_profile profile, size_t& size) noexcept
{
  return ::TC_TLV_encoded_size(tag, value_length, profile, &size);
}

/** Keep output and written disjoint from each other and both inputs.
 * Both outputs retain their original values on failure. */
TC_CPP_NODISCARD inline result encode(bytes tag, bytes value, ::TC_TLV_profile profile,
                                      buffer output, size_t& written) noexcept
{
  return ::TC_TLV_encode(tag, value, profile, output, &written);
}
#endif

/* The prefix readers leave following siblings unread. Element spans borrow
 * input. Keep those bytes alive and unchanged while inspecting the spans. */
#if TC_TLV_HEADER_PROFILES
/** Read only the tag and length octets at the start of input. */
TC_CPP_NODISCARD inline result read_header(bytes input, ::TC_TLV_profile profile,
                                           const ::TC_TLV_limits& limits,
                                           ::TC_TLV_header& out) noexcept
{
  return ::TC_TLV_header_read(input, profile, &limits, &out);
}
#endif

#if TC_TLV_READ_PROFILES
/** Read one definite-length element without traversing its children. */
TC_CPP_NODISCARD inline result read(bytes input, ::TC_TLV_profile profile,
                                    const ::TC_TLV_limits& limits, ::TC_TLV_element& out) noexcept
{
  return ::TC_TLV_read(input, profile, &limits, &out);
}
#endif

#if TC_TLV_TREE_PROFILES || TC_TLV_WALK_PROFILES || (TC_TLV_ENABLE_STREAM && TC_TLV_STREAM_PROFILES)
/** Borrow one frame per open constructed level. */
template <size_t Depth>
TC_CPP_NODISCARD inline ::TC_TLV_frames make_frames(::TC_TLV_frame (&frames)[Depth]) noexcept
{
  return ::TC_TLV_frames{frames, Depth};
}
#endif

#if TC_TLV_TREE_PROFILES
/** Check one complete tree, including indefinite BER when selected. */
TC_CPP_NODISCARD inline result read_tree(bytes input, ::TC_TLV_profile profile,
                                         const ::TC_TLV_limits& limits, ::TC_TLV_frames frames,
                                         ::TC_TLV_element& out) noexcept
{
  return ::TC_TLV_read_tree(input, profile, &limits, frames, &out);
}
#endif

#if TC_TLV_WALK_PROFILES
/** Validate every root in input. Omit the visitor for a framing check alone. */
TC_CPP_NODISCARD inline result walk(bytes input, ::TC_TLV_profile profile,
                                    const ::TC_TLV_limits& limits, ::TC_TLV_frames frames,
                                    ::TC_TLV_visit visit = nullptr,
                                    void* context = nullptr) noexcept
{
  return ::TC_TLV_walk(input, profile, &limits, frames, visit, context);
}
#endif
} // namespace tlv

#if TC_TLV_CURSOR_PROFILES
/** This wrapper owns the cursor. The caller owns the bytes it reads. Explicit init
 * keeps initialization failures visible without exceptions or allocations. */
class TLVReader {
public:
  TLVReader() noexcept : reader_(), ready_(false)
  {}
  /** Start a root reader with TC_TLV_reader_init. input stays borrowed and
   * unchanged while the reader is used. A failure leaves this reader unusable
   * until the next successful init. */
  TC_CPP_NODISCARD TC_TLV_result init(TC_bytes input, TC_TLV_profile profile,
                                      const TC_TLV_limits& limits) noexcept
  {
    /* A failed init must not leave the previous cursor usable. */
    ready_ = false;
    TC_TLV_result rc = TC_TLV_reader_init(&reader_, input, profile, &limits);
    if (rc == TC_TLV_OK)
      ready_ = true;
    return rc;
  }
  /** Borrow a whole C array. */
  template <size_t Size>
  TC_CPP_NODISCARD TC_TLV_result init(const uint8_t (&input)[Size], TC_TLV_profile profile,
                                      const TC_TLV_limits& limits) noexcept
  {
    return init(TC_bytes{input, Size}, profile, limits);
  }
  /** Read a definite constructed template from the parent's input. Padding
   * and truncation inside the template return TC_TLV_INVALID. parent may be
   * this reader. A failure leaves this reader unusable. */
  TC_CPP_NODISCARD TC_TLV_result init_child(const TLVReader& parent,
                                            const TC_TLV_element& element) noexcept
  {
    const bool parent_ready = parent.ready_;
    ready_ = false;
    if (!parent_ready)
      return TC_TLV_ARGUMENT;
    TC_TLV_result rc = TC_TLV_reader_child(&reader_, &parent.reader_, &element);
    if (rc == TC_TLV_OK)
      ready_ = true;
    return rc;
  }
  /** TC_TLV_next. An unusable reader returns TC_TLV_ARGUMENT. */
  TC_CPP_NODISCARD TC_TLV_result next(TC_TLV_element& element) noexcept
  {
    return ready_ ? TC_TLV_next(&reader_, &element) : TC_TLV_ARGUMENT;
  }

private:
  TC_TLV_reader reader_;
  bool ready_;
};
#endif

#if TC_TLV_ENABLE_STREAM && TC_TLV_STREAM_PROFILES
/** The stream borrows exclusive frame storage through finish. A failed init
 * invalidates the previous state. Treat events as provisional until finish. */
class TLVStream {
  ::TC_TLV_stream stream_{};
  bool ready_ = false;

public:
  TLVStream() noexcept = default;
  TLVStream(const TLVStream&) = delete;
  TLVStream& operator=(const TLVStream&) = delete;

  /** Start an incremental decode of a sequence of root objects. Limits are copied. frames is
   * borrowed until the decode ends. */
  TC_CPP_NODISCARD result init(::TC_TLV_profile profile, const ::TC_TLV_limits& limits,
                               ::TC_TLV_frames frames) noexcept
  {
    const result rc = ::TC_TLV_stream_init(&stream_, profile, &limits, frames);
    ready_ = rc == TC_TLV_OK;
    return rc;
  }

  /** OK and MORE both consume the chunk. Event spans are valid only during
   * the callback, which must neither throw nor reenter the stream. */
  TC_CPP_NODISCARD result feed(bytes chunk, ::TC_TLV_visit visit = nullptr,
                               void* context = nullptr) noexcept
  {
    return ready_ ? ::TC_TLV_stream_feed(&stream_, chunk, visit, context) : TC_TLV_ARGUMENT;
  }

  /** End the message. OK when every object is complete. */
  TC_CPP_NODISCARD result finish() noexcept
  {
    return ready_ ? ::TC_TLV_stream_finish(&stream_) : TC_TLV_ARGUMENT;
  }
};
#endif
} // namespace tiny_crypto
#endif
#endif
