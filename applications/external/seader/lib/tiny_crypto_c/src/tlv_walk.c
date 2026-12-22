/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/common.h>
#if TC_ENABLE_TLV
#include "tlv_internal.h"
#include <string.h>
#if TC_TLV_NEEDS_WALK || TC_TLV_NEEDS_TREE || TC_TLV_HAS_STREAM

static TC_TLV_result fail(TC_TLV_stream* s, TC_TLV_result error)
{
  s->error = error;
  return error;
}

static void emit(TC_TLV_visit visit, void* user, TC_TLV_event_kind kind, size_t offset,
                 size_t depth, const TC_TLV_header* h, const uint8_t* data, size_t length)
{
  TC_TLV_event event;
  if (!visit)
    return;
  memset(&event, 0, sizeof event);
  event.kind = kind;
  event.offset = offset;
  event.depth = depth;
  event.bytes.data = data;
  event.bytes.length = length;
  if (h)
    event.header = *h;
  visit(user, &event);
}

static TC_TLV_result initialize(TC_TLV_stream* s, TC_TLV_profile profile,
                                const TC_TLV_limits* limits, TC_TLV_frames frames)
{
  TC_TLV_result result = tc_tlv_config(profile, limits);
  if (result != TC_TLV_OK)
    return result;
  if (!s || (!frames.data && frames.capacity))
    return TC_TLV_ARGUMENT;
  memset(s, 0, sizeof *s);
  s->profile = profile;
  s->limits = *limits;
  s->frames = frames.data;
  s->capacity = frames.capacity;
  return TC_TLV_OK;
}

static size_t bound(const TC_TLV_stream* s)
{
  /* Each frame inherits its parent's bound. Checking the top frame is enough
   * to prevent a child, including an indefinite child, escaping any ancestor. */
  return s->depth ? s->frames[s->depth - 1].bound : s->limits.max_input;
}

static TC_TLV_result boundary_error(const TC_TLV_stream* s)
{
  return !s->depth || s->frames[s->depth - 1].resource_bound ? TC_TLV_LIMIT : TC_TLV_INVALID;
}

static void close_definite(TC_TLV_stream* s, TC_TLV_visit visit, void* user)
{
  while (s->depth && !s->frames[s->depth - 1].indefinite &&
         s->offset == s->frames[s->depth - 1].end) {
    --s->depth;
    emit(visit, user, TC_TLV_CLOSE, s->offset, s->depth, NULL, NULL, 0);
  }
}

/* Header bytes that ended at chunk position p. A header complete inside the
 * current chunk borrows the caller's input. A header split across chunks
 * uses the stream's accumulator, which lives only for the callback. */
static const uint8_t* header_bytes(const TC_TLV_stream* s, const uint8_t* data, size_t p,
                                   size_t used)
{
  return used <= p ? data + p - used : s->header;
}

/* The caller checked depth, frame capacity and the enclosing bound. */
static void push_frame(TC_TLV_stream* s, const TC_TLV_header* h, size_t ceiling)
{
#if TC_TLV_ENABLE_BER
  const uint8_t resource_bound = (uint8_t)(boundary_error(s) == TC_TLV_LIMIT);
#else
  (void)ceiling;
#endif
  TC_TLV_frame* frame = &s->frames[s->depth++];
  frame->start = s->offset;
  frame->indefinite = h->indefinite;
#if TC_TLV_ENABLE_BER
  if (h->indefinite) {
    /* Include room for EOC while bounding the actual content separately. */
    size_t available = ceiling - s->offset;
    frame->end = 0;
    frame->bound = ceiling;
    frame->resource_bound = resource_bound;
    if (available > 2 && s->limits.max_value < available - 2) {
      frame->bound = s->offset + s->limits.max_value + 2;
      frame->resource_bound = 1;
    }
  } else
#endif
  {
    frame->end = s->offset + h->length;
    frame->bound = frame->end;
    frame->resource_bound = 0;
  }
}

/* Read a contiguous header directly. Retain only split headers and the
 * BER end-of-contents marker. MORE consumes one byte, END closes a frame. */
static TC_TLV_result read_header(TC_TLV_stream* s, const uint8_t* data, size_t length,
                                 size_t* position, size_t ceiling, TC_TLV_header* header)
{
  if (!s->used && data[*position] != 0) {
    const size_t available = length - *position;
    const size_t limit = available < sizeof s->header ? available : sizeof s->header;
    if (tc_tlv_header_parse(data + *position, limit, s->profile, s->limits.max_value, header) ==
            TC_TLV_OK &&
        header->header_length <= ceiling - s->offset) {
      *position += header->header_length;
      s->offset += header->header_length;
      s->used = (uint8_t)header->header_length;
      return TC_TLV_OK;
    }
  }
  if (s->used == sizeof s->header)
    return TC_TLV_LIMIT;
  s->header[s->used++] = data[(*position)++];
  ++s->offset;
#if TC_TLV_ENABLE_BER
  if (s->header[0] == 0) {
    if (s->profile != TC_TLV_BER || !s->depth || !s->frames[s->depth - 1].indefinite)
      return TC_TLV_INVALID;
    if (s->used == 1)
      return TC_TLV_MORE;
    if (s->header[1] != 0)
      return TC_TLV_INVALID;
    if (s->offset - 2 - s->frames[s->depth - 1].start > s->limits.max_value)
      return TC_TLV_LIMIT;
    return TC_TLV_END;
  }
#endif
  return tc_tlv_header_parse(s->header, s->used, s->profile, s->limits.max_value, header);
}

static TC_TLV_result feed(TC_TLV_stream* s, const uint8_t* data, size_t length, TC_TLV_visit visit,
                          void* user)
{
  size_t p = 0;
  if (!s || (!data && length))
    return TC_TLV_ARGUMENT;
  if (s->error != TC_TLV_OK)
    return s->error;
  if (s->finished)
    return TC_TLV_ARGUMENT;
  if (s->offset > s->limits.max_input || length > s->limits.max_input - s->offset)
    return fail(s, TC_TLV_LIMIT);
  while (p < length) {
    TC_TLV_header h;
    TC_TLV_result result;
    size_t ceiling = bound(s), start;
    if (s->offset >= ceiling)
      return fail(s, boundary_error(s));
    if (s->primitive) {
      /* Primitive contents are opaque, so 00 00 here is data and cannot end
       * an enclosing indefinite-length container. */
      size_t n = length - p;
      if (n > s->remaining)
        n = s->remaining;
      if (n > ceiling - s->offset)
        return fail(s, boundary_error(s));
      emit(visit, user, TC_TLV_VALUE, s->offset, s->depth, NULL, data + p, n);
      p += n;
      s->offset += n;
      s->remaining -= n;
      if (!s->remaining) {
        s->primitive = 0;
        emit(visit, user, TC_TLV_CLOSE, s->offset, s->depth, NULL, NULL, 0);
        close_definite(s, visit, user);
      }
      continue;
    }
    if (!s->depth && !s->used && tc_tlv_padding(s->profile, data[p])) {
      ++p;
      ++s->offset;
      continue;
    }
    result = read_header(s, data, length, &p, ceiling, &h);
    if (result == TC_TLV_MORE)
      continue;
#if TC_TLV_ENABLE_BER
    if (result == TC_TLV_END) {
      --s->depth;
      s->used = 0;
      emit(visit, user, TC_TLV_CLOSE, s->offset - 2, s->depth, NULL, header_bytes(s, data, p, 2),
           2);
      close_definite(s, visit, user);
      continue;
    }
#endif
    if (result != TC_TLV_OK)
      return fail(s, result);
    if (s->elements >= s->limits.max_elements)
      return fail(s, TC_TLV_LIMIT);
    if (h.length > ceiling - s->offset)
      return fail(s, boundary_error(s));
    if (h.constructed && (s->depth >= s->limits.max_depth || s->depth >= s->capacity))
      return fail(s, TC_TLV_LIMIT);
    ++s->elements;
    start = s->offset - s->used;
    emit(visit, user, TC_TLV_BEGIN, start, s->depth, &h, header_bytes(s, data, p, s->used),
         s->used);
    s->used = 0;
    if (h.constructed) {
      push_frame(s, &h, ceiling);
      close_definite(s, visit, user);
    } else if (h.length) {
      s->remaining = h.length;
      s->primitive = 1;
    } else {
      emit(visit, user, TC_TLV_CLOSE, s->offset, s->depth, NULL, NULL, 0);
      close_definite(s, visit, user);
    }
  }
  return s->used || s->primitive || s->depth ? TC_TLV_MORE : TC_TLV_OK;
}

#if TC_TLV_NEEDS_WALK || TC_TLV_HAS_STREAM
static TC_TLV_result finish(TC_TLV_stream* s)
{
  if (!s)
    return TC_TLV_ARGUMENT;
  if (s->error != TC_TLV_OK)
    return s->error;
  if (s->used || s->primitive || s->depth)
    return fail(s, TC_TLV_INVALID);
  s->finished = 1;
  return TC_TLV_OK;
}
#endif

#if TC_TLV_HAS_STREAM
TC_TLV_result TC_TLV_stream_init(TC_TLV_stream* s, TC_TLV_profile profile,
                                 const TC_TLV_limits* limits, TC_TLV_frames frames)
{
  TC_TLV_result result = tc_tlv_public_profile(profile, TC_TLV_STREAM_PROFILES);
  return result == TC_TLV_OK ? initialize(s, profile, limits, frames) : result;
}
TC_TLV_result TC_TLV_stream_feed(TC_TLV_stream* s, TC_bytes chunk, TC_TLV_visit visit, void* user)
{
  return feed(s, chunk.data, chunk.length, visit, user);
}
TC_TLV_result TC_TLV_stream_finish(TC_TLV_stream* s)
{
  return finish(s);
}
#endif

#if TC_TLV_NEEDS_WALK
TC_TLV_result tc_tlv_walk(TC_bytes input, TC_TLV_profile profile, const TC_TLV_limits* limits,
                          TC_TLV_frames frames, TC_TLV_visit visit, void* user)
{
  TC_TLV_stream s;
  TC_TLV_result result;
  if (!input.data && input.length)
    return TC_TLV_ARGUMENT;
  result = initialize(&s, profile, limits, frames);
  if (result != TC_TLV_OK)
    return result;
  result = feed(&s, input.data, input.length, visit, user);
  if (result != TC_TLV_OK && result != TC_TLV_MORE)
    return result;
  return finish(&s);
}
#endif

#if TC_TLV_NEEDS_TREE
TC_TLV_result tc_tlv_read_tree(TC_bytes input, TC_TLV_profile profile, const TC_TLV_limits* limits,
                               TC_TLV_frames frames, TC_TLV_element* out)
{
  enum { EOC_BYTES = 2 };
  const uint8_t* data = input.data;
  size_t length = input.length;
  TC_TLV_stream s;
  TC_TLV_element element;
  TC_TLV_result result;
  if (!out)
    return TC_TLV_ARGUMENT;
  result = tc_tlv_read_header(input, profile, limits, &element.header);
  if (result != TC_TLV_OK)
    return result;
  result = initialize(&s, profile, limits, frames);
  if (result != TC_TLV_OK)
    return result;
  result = feed(&s, data, element.header.header_length, NULL, NULL);
  while (result == TC_TLV_MORE) {
    size_t chunk = 1;
    /* Feed complete primitive values and definite subtrees. Read indefinite
     * headers incrementally so a root EOC never consumes its next sibling. */
    if (s.primitive)
      chunk = s.remaining;
    else if (s.depth && !s.frames[s.depth - 1].indefinite)
      chunk = s.frames[s.depth - 1].end - s.offset;
    /* A partial header cannot extend beyond its definite parent. */
    if (!chunk)
      return TC_TLV_INVALID;
    if (s.offset == length)
      return TC_TLV_MORE;
    if (chunk > length - s.offset)
      chunk = length - s.offset;
    result = feed(&s, data + s.offset, chunk, NULL, NULL);
  }
  if (result != TC_TLV_OK)
    return result;
  element.encoded = (TC_bytes){data, s.offset};
  element.value.data = data + element.header.header_length;
  element.value.length =
      s.offset - element.header.header_length - (element.header.indefinite ? EOC_BYTES : 0);
  *out = element;
  return TC_TLV_OK;
}
#endif

#if TC_TLV_WALK_PROFILES
TC_TLV_result TC_TLV_walk(TC_bytes input, TC_TLV_profile profile, const TC_TLV_limits* limits,
                          TC_TLV_frames frames, TC_TLV_visit visit, void* user)
{
  TC_TLV_result result = tc_tlv_public_profile(profile, TC_TLV_WALK_PROFILES);
  return result == TC_TLV_OK ? tc_tlv_walk(input, profile, limits, frames, visit, user) : result;
}
#endif

#if TC_TLV_TREE_PROFILES
TC_TLV_result TC_TLV_read_tree(TC_bytes input, TC_TLV_profile profile, const TC_TLV_limits* limits,
                               TC_TLV_frames frames, TC_TLV_element* out)
{
  TC_TLV_result result = tc_tlv_public_profile(profile, TC_TLV_TREE_PROFILES);
  return result == TC_TLV_OK ? tc_tlv_read_tree(input, profile, limits, frames, out) : result;
}
#endif
#endif
#endif
