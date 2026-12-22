/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Bounded command-response exchange: command chaining (ISO/IEC 7816-4:2020
 * 5.3.3), response chaining with GET RESPONSE (5.3.4, 5.6), 6CXX correction
 * (5.6) and card size limits (12.8.1). */
#include <tiny_crypto/apdu.h>
#include "apdu_internal.h"
#if TC_APDU_NEEDS_CHANNEL
#include "internal.h"

enum {
  KNOWN_FLAGS = TC_APDU_GET_RESPONSE_PLAIN_CLA,
  GET_RESPONSE = 0xc0,
  MORE_DATA = 0x61,
  WRONG_LENGTH = 0x6c,
  SUCCESS = 0x9000,
  /* The smallest card limits that hold a header, or SW1 SW2 and one byte. */
  MIN_COMMAND_BYTES = TC_APDU_HEADER_BYTES,
  MIN_RESPONSE_BYTES = TC_APDU_STATUS_BYTES + 1
};

typedef TC_APDU_exchange_state exchange_state;
typedef TC_APDU_exchange_sequence exchange_sequence;

static int limits_valid(size_t max_command_bytes, size_t max_response_bytes)
{
  return (!max_command_bytes || max_command_bytes >= MIN_COMMAND_BYTES) &&
         (!max_response_bytes || max_response_bytes >= MIN_RESPONSE_BYTES);
}

static TC_APDU_result channel_init(TC_APDU_channel* channel, TC_APDU_transport transport,
                                   const TC_APDU_channel_options* options, TC_buffer scratch)
{
  if (!channel || !options || !scratch.data || scratch.capacity < TC_APDU_HEADER_BYTES ||
      !tc_internal_ranges_disjoint(scratch.data, scratch.capacity, channel, sizeof *channel) ||
      !tc_internal_ranges_disjoint(scratch.data, scratch.capacity, options, sizeof *options) ||
      (options->format != TC_APDU_SHORT && options->format != TC_APDU_EXTENDED) ||
      (options->flags & ~(unsigned)KNOWN_FLAGS) || !options->exchanges ||
      !limits_valid(options->max_command_bytes, options->max_response_bytes))
    return TC_APDU_ARGUMENT;
  channel->transport = transport;
  channel->scratch = scratch.data;
  channel->scratch_capacity = scratch.capacity;
  channel->exchanges_left = options->exchanges;
  channel->max_command_bytes = options->max_command_bytes;
  channel->max_response_bytes = options->max_response_bytes;
  channel->flags = options->flags;
  channel->format = (uint8_t)options->format;
  channel->stopped = 0;
  channel->busy = 0;
  return TC_APDU_OK;
}

TC_APDU_result tc_apdu_channel_init(TC_APDU_channel* channel, TC_APDU_transport transport,
                                    const TC_APDU_channel_options* options, TC_buffer scratch)
{
  if (!transport.transmit)
    return TC_APDU_ARGUMENT;
  return channel_init(channel, transport, options, scratch);
}

/* A nonzero limit replaces the current one only when it is tighter. */
static size_t tighter(size_t current, size_t requested)
{
  return requested && (!current || requested < current) ? requested : current;
}

TC_APDU_result tc_apdu_channel_restrict(TC_APDU_channel* channel, size_t max_command_bytes,
                                        size_t max_response_bytes, unsigned flags)
{
  if (!channel || !channel->scratch || (flags & ~(unsigned)KNOWN_FLAGS) ||
      !limits_valid(max_command_bytes, max_response_bytes))
    return TC_APDU_ARGUMENT;
  if (channel->stopped || channel->busy)
    return TC_APDU_ERROR;
  channel->max_command_bytes = tighter(channel->max_command_bytes, max_command_bytes);
  channel->max_response_bytes = tighter(channel->max_response_bytes, max_response_bytes);
  channel->flags = flags;
  return TC_APDU_OK;
}

/* Encode one transmission into scratch and reserve its exchange budget. */
static TC_APDU_result prepare_step(TC_APDU_channel* channel, const TC_APDU_command* step,
                                   const exchange_state* state, TC_bytes* command,
                                   TC_buffer* response)
{
  tc_apdu_form form = {0, 0};
  TC_APDU_result result =
      tc_apdu_form_get(step->data.length, step->ne, (TC_APDU_length_format)state->format, &form);
  if (result != TC_APDU_OK)
    return result;
  const size_t offered = state->response.capacity - state->used;
  if (form.size > channel->scratch_capacity ||
      (channel->max_command_bytes && form.size > channel->max_command_bytes) ||
      offered < TC_APDU_STATUS_BYTES || !channel->exchanges_left)
    return TC_APDU_LIMIT;
  tc_apdu_write(step, &form, channel->scratch);
  --channel->exchanges_left;
  *command = (TC_bytes){channel->scratch, form.size};
  *response = (TC_buffer){state->response.data + state->used, offered};
  return TC_APDU_OK;
}

/* Finish the transmission before inspecting its response. */
static TC_APDU_result finish_step(TC_APDU_channel* channel, exchange_state* state, TC_bytes command,
                                  TC_buffer response, TC_status status, size_t length)
{
  /* Command fragments may carry PIN digits. */
  TC_secure_zero(channel->scratch, command.length);
  if (status != TC_OK || length < TC_APDU_STATUS_BYTES || length > response.capacity) {
    channel->stopped = 1;
    return TC_APDU_ERROR;
  }
  if (state->used + length > state->high_water)
    state->high_water = state->used + length;
  return TC_APDU_OK;
}

static TC_APDU_result transmit_step(TC_APDU_channel* channel, const TC_APDU_command* step,
                                    exchange_state* state, size_t* received)
{
  TC_bytes command;
  TC_buffer response;
  TC_APDU_result result = prepare_step(channel, step, state, &command, &response);
  if (result != TC_APDU_OK)
    return result;
  size_t length = 0;
  const TC_status status =
      channel->transport.transmit(channel->transport.context, command, response, &length);
  result = finish_step(channel, state, command, response, status, length);
  if (result == TC_APDU_OK)
    *received = length;
  return result;
}

/* Read the answer at response + used, received bytes long. */
static TC_APDU_result answer_read(const exchange_state* state, size_t received,
                                  TC_APDU_response* answer)
{
  const TC_bytes bytes = {state->response.data + state->used, received};
  return tc_apdu_read_response(bytes, answer) == TC_APDU_OK ? TC_APDU_OK : TC_APDU_INVALID;
}

/* Lower ne to the card's response buffer less SW1 SW2 (12.8.1). */
static uint32_t response_ne(const TC_APDU_channel* channel, uint32_t ne)
{
  if (channel->max_response_bytes && ne > channel->max_response_bytes - TC_APDU_STATUS_BYTES)
    return (uint32_t)(channel->max_response_bytes - TC_APDU_STATUS_BYTES);
  return ne;
}

/* GET RESPONSE after 61XX (5.3.4, 5.6). SW2 00 announces 256 or more bytes.
 * Each step stays within the card's response buffer. */
static TC_APDU_command get_response(const TC_APDU_channel* channel, uint8_t cla, uint8_t sw2)
{
  TC_APDU_command step = {{NULL, 0}, sw2, cla, GET_RESPONSE, 0, 0};
  if (channel->flags & TC_APDU_GET_RESPONSE_PLAIN_CLA)
    step.cla = (uint8_t)(cla & TC_APDU_CLA_CHANNEL_MASK);
  step.ne = response_ne(channel, sw2 ? sw2 : TC_APDU_SHORT_MAX_NE);
  return step;
}

/* Check a SHORT chain of nc data bytes before its first transmit, so the
 * scratch, the card limit or the budget cannot interrupt it (5.3.3). */
static TC_APDU_result chain_check(const TC_APDU_channel* channel, size_t nc, uint32_t ne)
{
  const size_t fragments = nc / TC_APDU_SHORT_MAX_NC + (nc % TC_APDU_SHORT_MAX_NC != 0);
  const size_t last = nc - (fragments - 1) * TC_APDU_SHORT_MAX_NC;
  /* Intermediate fragments carry 255 bytes and no Le. The last adds Le. */
  size_t largest = TC_APDU_HEADER_BYTES + 1 + TC_APDU_SHORT_MAX_NC;
  const size_t final_size = TC_APDU_HEADER_BYTES + 1 + last + (ne ? 1 : 0);
  if (final_size > largest)
    largest = final_size;
  if (largest > channel->scratch_capacity ||
      (channel->max_command_bytes && largest > channel->max_command_bytes) ||
      channel->exchanges_left < fragments)
    return TC_APDU_LIMIT;
  return TC_APDU_OK;
}

TC_APDU_result tc_apdu_channel_fits(const TC_APDU_channel* channel, TC_APDU_length_format format,
                                    size_t nc, uint32_t ne)
{
  if (format == TC_APDU_SHORT && nc > TC_APDU_SHORT_MAX_NC && nc <= TC_APDU_MAX_NC)
    return chain_check(channel, nc, ne);
  tc_apdu_form form = {0, 0};
  const TC_APDU_result result = tc_apdu_form_get(nc, ne, format, &form);
  if (result != TC_APDU_OK)
    return result;
  if (form.size > channel->scratch_capacity ||
      (channel->max_command_bytes && form.size > channel->max_command_bytes) ||
      !channel->exchanges_left)
    return TC_APDU_LIMIT;
  return TC_APDU_OK;
}

static void sequence_next_fragment(const TC_APDU_channel* channel, exchange_sequence* sequence)
{
  sequence->step = sequence->command;
  size_t remaining = sequence->command.data.length - sequence->offset;
  sequence->step.data.length = remaining;
  if (sequence->offset)
    sequence->step.data.data += sequence->offset;
  if (remaining > TC_APDU_SHORT_MAX_NC) {
    sequence->step.cla |= TC_APDU_CLA_CHAINING;
    sequence->step.ne = 0;
    sequence->step.data.length = TC_APDU_SHORT_MAX_NC;
  } else {
    sequence->fragment = 0;
    sequence->step.ne = response_ne(channel, sequence->step.ne);
  }
}

static TC_APDU_result sequence_init(const TC_APDU_channel* channel, const TC_APDU_command* command,
                                    const exchange_state* state, exchange_sequence* sequence)
{
  *sequence = (exchange_sequence){0};
  sequence->command = *command;
  sequence->step = *command;
  sequence->secure = (command->cla & TC_APDU_CLA_SM_MASK) != 0;
  if (state->format == TC_APDU_SHORT && command->data.length > TC_APDU_SHORT_MAX_NC) {
    const TC_APDU_result result = chain_check(channel, command->data.length, command->ne);
    if (result != TC_APDU_OK)
      return result;
    sequence->fragment = 1;
    sequence_next_fragment(channel, sequence);
  } else {
    sequence->step.ne = response_ne(channel, command->ne);
    sequence->correctable = !sequence->secure && sequence->step.ne != 0;
  }
  return TC_APDU_OK;
}

static TC_APDU_result sequence_accept(const TC_APDU_channel* channel, exchange_state* state,
                                      exchange_sequence* sequence, size_t received, int* done)
{
  TC_APDU_response answer = {0};
  if (answer_read(state, received, &answer) != TC_APDU_OK || answer.data.length > sequence->step.ne)
    return TC_APDU_INVALID;

  state->sw = answer.sw;
  *done = 1;
  if (sequence->fragment) {
    /* Intermediate chain fragments accept only a status and no warnings. */
    if (tc_apdu_classify_status(answer.sw) == TC_APDU_SW_WARNING)
      return TC_APDU_INVALID;
    if (answer.sw == SUCCESS) {
      sequence->offset += TC_APDU_SHORT_MAX_NC;
      sequence_next_fragment(channel, sequence);
      *done = 0;
    }
    return TC_APDU_OK;
  }

  const uint8_t sw1 = (uint8_t)(answer.sw >> 8), sw2 = (uint8_t)answer.sw;
  if (sw1 == WRONG_LENGTH) {
    /* Never replay a protected, chained or no-Le command. */
    if (sequence->correctable && !sequence->corrected) {
      sequence->step.ne = sw2 ? sw2 : TC_APDU_SHORT_MAX_NE;
      sequence->corrected = 1;
      sequence->card_stated = 1;
      *done = 0;
    }
    return TC_APDU_OK;
  }
  /* The next chunk overwrites these status bytes. */
  state->used += answer.data.length;
  if (sw1 == MORE_DATA) {
    sequence->step = get_response(channel, sequence->command.cla, sw2);
    sequence->correctable = !sequence->secure;
    sequence->corrected = 0;
    sequence->card_stated = 1;
    *done = 0;
  }
  return TC_APDU_OK;
}

static TC_APDU_result transceive_run(TC_APDU_channel* channel, const TC_APDU_command* command,
                                     exchange_state* state)
{
  exchange_sequence sequence;
  TC_APDU_result result = sequence_init(channel, command, state, &sequence);
  int done = 0;
  while (result == TC_APDU_OK && !done) {
    if (sequence.card_stated &&
        state->response.capacity - state->used < TC_APDU_RESPONSE_BYTES(sequence.step.ne))
      return TC_APDU_LIMIT;
    size_t received = 0;
    result = transmit_step(channel, &sequence.step, state, &received);
    if (result == TC_APDU_OK)
      result = sequence_accept(channel, state, &sequence, received, &done);
  }
  return result;
}

/* Argument checks at the public entry. */
static TC_APDU_result transceive_check(const TC_APDU_channel* channel, TC_APDU_length_format format,
                                       const TC_APDU_command* command, TC_buffer response,
                                       const TC_APDU_response* out, int proprietary)
{
  if (!channel || !channel->scratch || !command || !out || !response.data ||
      response.capacity < TC_APDU_STATUS_BYTES ||
      !tc_internal_span_valid(command->data.data, command->data.length))
    return TC_APDU_ARGUMENT;
  tc_apdu_form form = {0, 0};
  /* SHORT sends data above 255 bytes as a chain, so only its Le bound
   * applies to the whole command. */
  size_t nc = command->data.length;
  if (!proprietary && format == TC_APDU_SHORT && nc > TC_APDU_SHORT_MAX_NC && nc <= TC_APDU_MAX_NC)
    nc = TC_APDU_SHORT_MAX_NC;
  TC_APDU_result result = tc_apdu_form_get(nc, command->ne, format, &form);
  if (result == TC_APDU_OK)
    result = proprietary ? (command->cla & 0x80u ? TC_APDU_OK : TC_APDU_UNSUPPORTED)
                         : tc_apdu_class_check(command->cla);
  if (result != TC_APDU_OK)
    return result;
  const TC_bytes data = command->data;
  const uint8_t* scratch = channel->scratch;
  const size_t scratch_capacity = channel->scratch_capacity;
  if (!tc_internal_ranges_disjoint(response.data, response.capacity, scratch, scratch_capacity) ||
      !tc_internal_ranges_disjoint(response.data, response.capacity, data.data, data.length) ||
      !tc_internal_ranges_disjoint(response.data, response.capacity, channel, sizeof *channel) ||
      !tc_internal_ranges_disjoint(response.data, response.capacity, command, sizeof *command) ||
      !tc_internal_ranges_disjoint(response.data, response.capacity, out, sizeof *out) ||
      !tc_internal_ranges_disjoint(scratch, scratch_capacity, data.data, data.length) ||
      !tc_internal_ranges_disjoint(scratch, scratch_capacity, command, sizeof *command) ||
      !tc_internal_ranges_disjoint(scratch, scratch_capacity, out, sizeof *out))
    return TC_APDU_ARGUMENT;
  return TC_APDU_OK;
}

static TC_APDU_result accept_proprietary(TC_APDU_channel* channel, exchange_state* state,
                                         uint32_t ne, size_t received)
{
  TC_APDU_response answer = {0};
  if (answer_read(state, received, &answer) != TC_APDU_OK || answer.data.length > ne) {
    channel->stopped = 1;
    return TC_APDU_INVALID;
  }
  state->used = answer.data.length;
  state->sw = answer.sw;
  return TC_APDU_OK;
}

static void publish_answer(const exchange_state* state, TC_APDU_response* out)
{
  /* Wipe the last status bytes and any 6CXX answers after the data. */
  if (state->high_water > state->used)
    TC_secure_zero(state->response.data + state->used, state->high_water - state->used);
  *out = (TC_APDU_response){{state->response.data, state->used}, state->sw};
}

static TC_APDU_result transceive(TC_APDU_channel* channel, TC_APDU_length_format format,
                                 const TC_APDU_command* command, TC_buffer response,
                                 TC_APDU_response* out, int proprietary)
{
  if (!channel || !channel->transport.transmit)
    return TC_APDU_ARGUMENT;
  const TC_APDU_result checked =
      transceive_check(channel, format, command, response, out, proprietary);
  if (checked != TC_APDU_OK)
    return checked;
  if (channel->stopped || channel->busy)
    return TC_APDU_ERROR;
  exchange_state state = {response, 0, 0, 0, (uint8_t)format};
  TC_APDU_result result;
  if (proprietary) {
    if (channel->max_response_bytes && state.response.capacity > channel->max_response_bytes)
      state.response.capacity = channel->max_response_bytes;
    size_t received;
    result = transmit_step(channel, command, &state, &received);
    if (result == TC_APDU_OK)
      result = accept_proprietary(channel, &state, command->ne, received);
  } else {
    result = transceive_run(channel, command, &state);
  }
  if (result != TC_APDU_OK) {
    /* The buffer may hold a partial, unauthenticated or secret answer. */
    TC_secure_zero(response.data, response.capacity);
    return result;
  }
  publish_answer(&state, out);
  return TC_APDU_OK;
}

TC_APDU_result tc_apdu_transceive_format(TC_APDU_channel* channel, TC_APDU_length_format format,
                                         const TC_APDU_command* command, TC_buffer response,
                                         TC_APDU_response* out)
{
  return transceive(channel, format, command, response, out, 0);
}

TC_APDU_result tc_apdu_transceive(TC_APDU_channel* channel, const TC_APDU_command* command,
                                  TC_buffer response, TC_APDU_response* out)
{
  if (!channel)
    return TC_APDU_ARGUMENT;
  return tc_apdu_transceive_format(channel, (TC_APDU_length_format)channel->format, command,
                                   response, out);
}

size_t tc_apdu_channel_exchanges_left(const TC_APDU_channel* channel)
{
  return channel ? channel->exchanges_left : 0;
}

void tc_apdu_channel_clear(TC_APDU_channel* channel)
{
  if (!channel)
    return;
  if (channel->scratch)
    TC_secure_zero(channel->scratch, channel->scratch_capacity);
  TC_secure_zero(channel, sizeof *channel);
}

#if TC_APDU_ENABLE_CHANNEL
TC_APDU_result TC_APDU_channel_init_manual(TC_APDU_channel* channel,
                                           const TC_APDU_channel_options* options,
                                           TC_buffer scratch)
{
  return channel_init(channel, (TC_APDU_transport){0}, options, scratch);
}

static TC_APDU_result prepare_exchange(TC_APDU_exchange* exchange, TC_APDU_transmission* send)
{
  const exchange_state* state = &exchange->state;
  const exchange_sequence* sequence = &exchange->sequence;
  if (sequence->card_stated &&
      state->response.capacity - state->used < TC_APDU_RESPONSE_BYTES(sequence->step.ne))
    return TC_APDU_LIMIT;
  TC_APDU_result result = prepare_step(exchange->channel, &sequence->step, state,
                                       &exchange->pending.command, &exchange->pending.response);
  if (result == TC_APDU_OK)
    *send = exchange->pending;
  return result;
}

static int exchange_storage_disjoint(const TC_APDU_exchange* exchange, TC_bytes output)
{
  const TC_APDU_channel* channel = exchange->channel;
  return tc_internal_ranges_disjoint(output.data, output.length, exchange, sizeof *exchange) &&
         tc_internal_ranges_disjoint(output.data, output.length, channel, sizeof *channel) &&
         tc_internal_ranges_disjoint(output.data, output.length, channel->scratch,
                                     channel->scratch_capacity) &&
         tc_internal_ranges_disjoint(output.data, output.length, exchange->state.response.data,
                                     exchange->response_capacity) &&
         tc_internal_ranges_disjoint(output.data, output.length,
                                     exchange->sequence.command.data.data,
                                     exchange->sequence.command.data.length);
}

TC_APDU_result tc_apdu_exchange_begin_format(TC_APDU_channel* channel, TC_APDU_length_format format,
                                             TC_APDU_exchange* exchange,
                                             const TC_APDU_command* command, TC_buffer response,
                                             int proprietary, TC_APDU_transmission* send)
{
  if (!channel || !exchange || exchange->channel || !command || !send ||
      (proprietary != 0 && proprietary != 1) ||
      !tc_internal_span_valid(response.data, response.capacity))
    return TC_APDU_ARGUMENT;
  /* The common validator only tests the descriptor range, never its contents. */
  TC_APDU_response descriptor = {0};
  const TC_APDU_result checked =
      transceive_check(channel, format, command, response, &descriptor, proprietary);
  if (checked != TC_APDU_OK)
    return checked;
  if (channel->stopped || channel->busy)
    return TC_APDU_ERROR;
  TC_APDU_exchange next = {0};
  next.channel = channel;
  next.state = (exchange_state){response, 0, 0, 0, (uint8_t)format};
  next.response_capacity = response.capacity;
  next.sequence.command = *command;
  next.proprietary = (uint8_t)proprietary;
  const TC_bytes writable[] = {{(const uint8_t*)exchange, sizeof *exchange},
                               {(const uint8_t*)send, sizeof *send}};
  const TC_bytes source = {(const uint8_t*)command, sizeof *command};
  if (!tc_internal_writes_disjoint(writable, 2, &source, 1) ||
      !exchange_storage_disjoint(&next, writable[0]) ||
      !exchange_storage_disjoint(&next, writable[1]))
    return TC_APDU_ARGUMENT;
  TC_APDU_result result = TC_APDU_OK;
  if (proprietary) {
    if (channel->max_response_bytes && response.capacity > channel->max_response_bytes)
      next.state.response.capacity = channel->max_response_bytes;
    next.sequence.step = *command;
  } else {
    result = sequence_init(channel, command, &next.state, &next.sequence);
  }
  if (result == TC_APDU_OK)
    result = prepare_exchange(&next, send);
  if (result != TC_APDU_OK) {
    TC_secure_zero(response.data, response.capacity);
    return result;
  }
  *exchange = next;
  channel->busy = 1;
  return TC_APDU_OK;
}

TC_APDU_result TC_APDU_exchange_begin(TC_APDU_channel* channel, TC_APDU_exchange* exchange,
                                      const TC_APDU_command* command, TC_buffer response,
                                      int proprietary, TC_APDU_transmission* send)
{
  if (!channel)
    return TC_APDU_ARGUMENT;
  return tc_apdu_exchange_begin_format(channel, (TC_APDU_length_format)channel->format, exchange,
                                       command, response, proprietary, send);
}

static void exchange_fail(TC_APDU_exchange* exchange)
{
  exchange->channel->busy = 0;
  TC_secure_zero(exchange->state.response.data, exchange->response_capacity);
  TC_secure_zero(exchange, sizeof *exchange);
}

void TC_APDU_exchange_abort(TC_APDU_exchange* exchange)
{
  if (exchange && exchange->channel) {
    exchange->channel->stopped = 1;
    TC_secure_zero(exchange->channel->scratch, exchange->pending.command.length);
    exchange_fail(exchange);
  }
}

TC_APDU_result TC_APDU_exchange_resume(TC_APDU_exchange* exchange, size_t received,
                                       TC_APDU_transmission* send, TC_APDU_response* out)
{
  if (!exchange || !exchange->channel || !send || !out)
    return TC_APDU_ARGUMENT;
  const TC_bytes writable[] = {{(const uint8_t*)send, sizeof *send},
                               {(const uint8_t*)out, sizeof *out}};
  if (!tc_internal_writes_disjoint(writable, 2, NULL, 0) ||
      !exchange_storage_disjoint(exchange, writable[0]) ||
      !exchange_storage_disjoint(exchange, writable[1]))
    return TC_APDU_ARGUMENT;
  exchange_state* state = &exchange->state;
  TC_APDU_channel* channel = exchange->channel;
  TC_APDU_result result = finish_step(channel, state, exchange->pending.command,
                                      exchange->pending.response, TC_OK, received);
  int done = 1;
  if (result == TC_APDU_OK && exchange->proprietary) {
    result = accept_proprietary(channel, state, exchange->sequence.step.ne, received);
  } else if (result == TC_APDU_OK) {
    result = sequence_accept(channel, state, &exchange->sequence, received, &done);
  }
  if (result == TC_APDU_OK && !done)
    result = prepare_exchange(exchange, send);
  if (result != TC_APDU_OK) {
    exchange_fail(exchange);
    return result;
  }
  if (done) {
    channel->busy = 0;
    publish_answer(state, out);
    *send = (TC_APDU_transmission){0};
    TC_secure_zero(exchange, sizeof *exchange);
  }
  return TC_APDU_OK;
}

TC_APDU_result TC_APDU_channel_init(TC_APDU_channel* channel, TC_APDU_transport transport,
                                    const TC_APDU_channel_options* options, TC_buffer scratch)
{
  return tc_apdu_channel_init(channel, transport, options, scratch);
}

TC_APDU_result TC_APDU_channel_restrict(TC_APDU_channel* channel, size_t max_command_bytes,
                                        size_t max_response_bytes, unsigned flags)
{
  return tc_apdu_channel_restrict(channel, max_command_bytes, max_response_bytes, flags);
}

TC_APDU_result TC_APDU_transceive(TC_APDU_channel* channel, const TC_APDU_command* command,
                                  TC_buffer response, TC_APDU_response* out)
{
  return tc_apdu_transceive(channel, command, response, out);
}

TC_APDU_result TC_APDU_transceive_proprietary(TC_APDU_channel* channel,
                                              const TC_APDU_command* command, TC_buffer response,
                                              TC_APDU_response* out)
{
  if (!channel)
    return TC_APDU_ARGUMENT;
  return transceive(channel, (TC_APDU_length_format)channel->format, command, response, out, 1);
}

size_t TC_APDU_channel_exchanges_left(const TC_APDU_channel* channel)
{
  return tc_apdu_channel_exchanges_left(channel);
}

void TC_APDU_channel_clear(TC_APDU_channel* channel)
{
  tc_apdu_channel_clear(channel);
}
#endif
#endif
