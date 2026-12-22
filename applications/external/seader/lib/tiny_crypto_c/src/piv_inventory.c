/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* The catalog inventory: access-rule evaluation (SP 800-73-5 Part 1 Table 2
 * and footnote 9, TWIC Part 2 v5 4.5), one GET DATA per readable object and
 * the object states. */
#include <tiny_crypto/piv_catalog.h>
#include "apdu_internal.h"
#if TC_PIV_NEEDS_INVENTORY
#include "internal.h"
#include "piv_inventory_internal.h"
#include "piv_catalog_internal.h"

/* 1 when region can take the largest single answer the card may send: Ne
 * bytes and SW1 SW2 on a plain link, one 256-byte chunk under secure
 * messaging (Part 2 4.2.6), and never more than the card's DO 7F66
 * response limit (ISO/IEC 7816-4 12.8.1). A smaller buffer could make the
 * transport fail and stop the link. */
static int region_fits(const TC_PIV_link* link, const TC_PIV_link_info* info, TC_buffer region)
{
  const uint32_t ne = info->secured ? TC_APDU_SHORT_MAX_NE : link->response_ne;
  size_t largest = (size_t)ne + TC_APDU_STATUS_BYTES;
  if (link->channel.max_response_bytes && link->channel.max_response_bytes < largest)
    largest = link->channel.max_response_bytes;
  return region.capacity >= largest;
}

/* 1 when a secure messaging session present in info ended during the last
 * command. */
static int session_lost(const TC_PIV_link* link, const TC_PIV_link_info* info)
{
  return info->secured && !(link->flags & TC_PIV_LINK_SECURED);
}

/* Map a completed GET DATA answer other than success to ABSENT or DENIED.
 * Returns 0 for a status that aborts the inventory. */
static int refusal_state(uint16_t sw, TC_PIV_application_id application, uint8_t* state)
{
  switch (tc_piv_status_classify(sw, TC_PIV_COMMAND_GET_DATA, application, NULL)) {
  case TC_PIV_SW_NOT_FOUND:
    *state = TC_PIV_OBJECT_ABSENT;
    return 1;
  case TC_PIV_SW_SECURITY_STATUS:
  case TC_PIV_SW_NOT_SUPPORTED:
    *state = TC_PIV_OBJECT_DENIED;
    return 1;
  default:
    return 0;
  }
}

/* Decide whether an object needs a command and record skipped states. */
static int object_readable(const TC_PIV_link* link, const TC_PIV_link_info* info, unsigned flags,
                           TC_buffer region, TC_PIV_object* object)
{
  const TC_PIV_object_info* entry = object->info;
  if (entry->kind == TC_PIV_KIND_PAIRING_CODE && !(flags & TC_PIV_INVENTORY_PAIRING_CODE))
    object->state = TC_PIV_OBJECT_SKIPPED;
  else if (!tc_piv_catalog_access_met(entry, info))
    object->state = TC_PIV_OBJECT_RESTRICTED;
  else if (!region_fits(link, info, region))
    object->state = TC_PIV_OBJECT_OVERSIZED;
  else
    return 1;
  return 0;
}

static TC_PIV_result object_received(const TC_PIV_link* link, const TC_PIV_link_info* info,
                                     TC_PIV_result result, const TC_PIV_data_object* data,
                                     TC_PIV_object* object)
{
  object->secured = info->secured;
  switch (result) {
  case TC_PIV_OK:
    /* TWIC Part 2 v5 4.5 note: only an optional object may answer 9000
     * without data. */
    if (data->form == TC_PIV_FORM_NONE && object->info->requirement != TC_PIV_OPTIONAL)
      return TC_PIV_INVALID;
    object->encoded = data->encoded;
    object->value = data->value;
    object->status = data->status;
    object->state = data->value.length ? TC_PIV_OBJECT_PRESENT : TC_PIV_OBJECT_EMPTY;
    return TC_PIV_OK;
  case TC_PIV_CARD_STATUS:
    object->status = tc_piv_link_status(link);
    if (session_lost(link, info) ||
        !refusal_state(object->status, info->application, &object->state))
      return TC_PIV_CARD_STATUS;
    return TC_PIV_OK;
  case TC_PIV_LIMIT:
    /* The channel stays usable after a LIMIT (ISO/IEC 7816-4 5.3.4), unless
     * the budget ran out or the secure messaging session ended (Part 2
     * 4.3). */
    if (session_lost(link, info) || !tc_apdu_channel_exchanges_left(&link->channel))
      return TC_PIV_LIMIT;
    object->state = TC_PIV_OBJECT_OVERSIZED;
    return TC_PIV_OK;
  default:
    return result;
  }
}

/* Spend units of work. On a charge above the budget, empty it and return
 * 0. */
static int work_charge(size_t* work, size_t units)
{
  if (units > *work) {
    *work = 0;
    return 0;
  }
  *work -= units;
  return 1;
}

static int arguments_valid(const TC_PIV_link* link, const TC_PIV_inventory_plan* plan,
                           TC_buffer pool, const size_t* work, const TC_PIV_inventory* inventory)
{
  if (!tc_piv_link_ready(link) || !work || !inventory ||
      (plan && (plan->flags & ~(unsigned)TC_PIV_INVENTORY_PAIRING_CODE)) ||
      (!pool.data && pool.capacity) || (!inventory->objects && inventory->capacity) ||
      inventory->capacity > SIZE_MAX / sizeof *inventory->objects)
    return 0;
  const void* objects = inventory->objects;
  const size_t objects_bytes = inventory->capacity * sizeof *inventory->objects;
  /* The read writes the pool, the objects, *work and *inventory, and the
   * link changes with every command. */
  return tc_piv_link_disjoint(link, pool.data, pool.capacity) &&
         tc_piv_link_disjoint(link, objects, objects_bytes) &&
         tc_piv_link_disjoint(link, work, sizeof *work) &&
         tc_piv_link_disjoint(link, inventory, sizeof *inventory) &&
         tc_internal_ranges_disjoint(work, sizeof *work, inventory, sizeof *inventory) &&
         tc_internal_ranges_disjoint(pool.data, pool.capacity, plan, plan ? sizeof *plan : 0) &&
         tc_internal_ranges_disjoint(pool.data, pool.capacity, work, sizeof *work) &&
         tc_internal_ranges_disjoint(pool.data, pool.capacity, inventory, sizeof *inventory) &&
         tc_internal_ranges_disjoint(pool.data, pool.capacity, objects, objects_bytes) &&
         tc_internal_ranges_disjoint(objects, objects_bytes, work, sizeof *work) &&
         tc_internal_ranges_disjoint(objects, objects_bytes, inventory, sizeof *inventory);
}

/* Pool bytes one read may use: the rest of the pool, or the plan cap. */
static size_t object_cap(const TC_PIV_inventory_plan* plan, size_t pool_capacity)
{
  if (!plan || !plan->max_object_bytes || plan->max_object_bytes >= pool_capacity)
    return pool_capacity;
  return TC_PIV_RESPONSE_BYTES(plan->max_object_bytes);
}

/* Wipe the objects array and the pool bytes the card could have written,
 * and leave an empty inventory. */
static TC_PIV_result inventory_abort(TC_PIV_inventory* inventory, uint8_t* pool, size_t touched,
                                     TC_PIV_result result)
{
  TC_secure_zero(pool, touched);
  TC_secure_zero(inventory->objects, inventory->capacity * sizeof *inventory->objects);
  inventory->count = 0;
  inventory->pool = NULL;
  inventory->pool_used = 0;
  TC_secure_zero(&inventory->link, sizeof inventory->link);
  return result;
}

static int profile_enabled(const TC_PIV_link_info* info)
{
  if (TC_ENABLE_PIV_CATALOG)
    return 1;
  if (info->application == TC_PIV_APPLICATION_PIV)
    return TC_PIV_INVENTORY_ENABLE_PIV;
  return info->application == TC_PIV_APPLICATION_TWIC &&
         ((info->profile == TC_TWIC_LEGACY_CARD && TC_PIV_INVENTORY_ENABLE_TWIC_LEGACY) ||
          (info->profile == TC_TWIC_NEXGEN_CARD && TC_PIV_INVENTORY_ENABLE_TWIC_NEXGEN));
}

static TC_PIV_result inventory_init(TC_PIV_link* link, const TC_PIV_inventory_plan* plan,
                                    TC_buffer pool, size_t* work, TC_PIV_inventory* inventory,
                                    tc_piv_inventory_cursor* cursor)
{
  if (!arguments_valid(link, plan, pool, work, inventory))
    return TC_PIV_ARGUMENT;
  TC_PIV_link_info info;
  tc_piv_link_info_get(link, &info);
  if (info.application == TC_PIV_APPLICATION_NONE || info.sm_lost)
    return TC_PIV_REFUSED;
  if (!profile_enabled(&info))
    return TC_PIV_UNSUPPORTED;
  const size_t count = TC_PIV_catalog_count(info.application, info.profile);
  if (!count)
    return TC_PIV_UNSUPPORTED;
  if (inventory->capacity < count)
    return TC_PIV_LIMIT;
  *cursor = (tc_piv_inventory_cursor){.inventory = inventory,
                                      .pool = pool,
                                      .work = work,
                                      .info = info,
                                      .count = count,
                                      .cap = object_cap(plan, pool.capacity),
                                      .flags = plan ? plan->flags : 0};
  return TC_PIV_OK;
}

static TC_PIV_result inventory_store(tc_piv_inventory_cursor* cursor)
{
  /* Retain the complete prefix through the object, including any secure
   * messaging header in front of a decrypted value. */
  const TC_bytes encoded = cursor->object.encoded;
  const size_t kept =
      encoded.length ? (size_t)(encoded.data + encoded.length - cursor->region.data) : 0;
  if (!work_charge(cursor->work, kept))
    return inventory_abort(cursor->inventory, cursor->pool.data, cursor->touched, TC_PIV_LIMIT);
  cursor->used += kept;
  cursor->inventory->objects[cursor->index++] = cursor->object;
  return TC_PIV_OK;
}

static TC_PIV_result inventory_next(const TC_PIV_link* link, tc_piv_inventory_cursor* cursor,
                                    uint8_t* needs_read)
{
  *needs_read = 0;
  while (cursor->index < cursor->count) {
    if (!work_charge(cursor->work, 1))
      return inventory_abort(cursor->inventory, cursor->pool.data, cursor->touched, TC_PIV_LIMIT);
    cursor->object = (TC_PIV_object){
        .info = TC_PIV_catalog_at(cursor->info.application, cursor->info.profile, cursor->index),
        .state = TC_PIV_OBJECT_SKIPPED};
    const size_t left = cursor->pool.capacity - cursor->used;
    cursor->region = (TC_buffer){cursor->pool.data ? cursor->pool.data + cursor->used : NULL,
                                 left < cursor->cap ? left : cursor->cap};
    if (object_readable(link, &cursor->info, cursor->flags, cursor->region, &cursor->object)) {
      const size_t end = cursor->used + cursor->region.capacity;
      if (end > cursor->touched)
        cursor->touched = end;
      *needs_read = 1;
      return TC_PIV_OK;
    }
    const TC_PIV_result stored = inventory_store(cursor);
    if (stored != TC_PIV_OK)
      return stored;
  }
  /* Erase SW bytes, padding and MACs after the last object. */
  TC_secure_zero(cursor->pool.data ? cursor->pool.data + cursor->used : NULL,
                 cursor->touched - cursor->used);
  cursor->inventory->count = cursor->count;
  cursor->inventory->pool = cursor->pool.data;
  cursor->inventory->pool_used = cursor->used;
  cursor->inventory->link = cursor->info;
  return TC_PIV_OK;
}

static TC_bytes inventory_tag(const tc_piv_inventory_cursor* cursor)
{
  const TC_PIV_object_info* entry = cursor->object.info;
  return (TC_bytes){entry->tag, entry->tag_length};
}

static TC_PIV_result inventory_received(const TC_PIV_link* link, tc_piv_inventory_cursor* cursor,
                                        TC_PIV_result result, const TC_PIV_data_object* data)
{
  const TC_PIV_result received =
      object_received(link, &cursor->info, result, data, &cursor->object);
  if (received != TC_PIV_OK)
    return inventory_abort(cursor->inventory, cursor->pool.data, cursor->touched, received);
  return inventory_store(cursor);
}

TC_PIV_result TC_PIV_inventory_read(TC_PIV_link* link, const TC_PIV_inventory_plan* plan,
                                    TC_buffer pool, size_t* work, TC_PIV_inventory* inventory)
{
  tc_piv_inventory_cursor cursor;
  TC_PIV_result result = inventory_init(link, plan, pool, work, inventory, &cursor);
  while (result == TC_PIV_OK) {
    uint8_t needs_read = 0;
    result = inventory_next(link, &cursor, &needs_read);
    if (result != TC_PIV_OK || !needs_read)
      break;
    TC_PIV_data_object data;
    result = tc_piv_get_data(link, inventory_tag(&cursor), cursor.region, &data);
    result = inventory_received(link, &cursor, result, &data);
  }
  return result;
}

#if TC_APDU_ENABLE_CHANNEL
TC_PIV_result tc_piv_inventory_init(TC_PIV_link* link, const TC_PIV_inventory_plan* plan,
                                    TC_buffer pool, size_t* work, TC_PIV_inventory* inventory,
                                    tc_piv_inventory_exchange* state)
{
  return inventory_init(link, plan, pool, work, inventory, &state->cursor);
}

TC_PIV_result tc_piv_inventory_begin(TC_PIV_link* link, tc_piv_inventory_exchange* state,
                                     TC_APDU_exchange* exchange, TC_APDU_transmission* send,
                                     uint8_t* sends)
{
  tc_piv_inventory_cursor* cursor = &state->cursor;
  *sends = 0;
  for (;;) {
    uint8_t needs_read = 0;
    TC_PIV_result result = inventory_next(link, cursor, &needs_read);
    if (result != TC_PIV_OK || !needs_read)
      return result;
    TC_PIV_data_object data;
    result =
        tc_piv_get_data_begin(link, inventory_tag(cursor), cursor->region, &data, &state->wire,
                              (TC_buffer){state->command, sizeof state->command}, exchange, send);
    if (result == TC_PIV_OK) {
      *sends = 1;
      return TC_PIV_OK;
    }
    result = inventory_received(link, cursor, result, NULL);
    if (result != TC_PIV_OK)
      return result;
  }
}

TC_PIV_result tc_piv_inventory_finish(TC_PIV_link* link, tc_piv_inventory_exchange* state,
                                      TC_APDU_result result, const TC_APDU_response* answer)
{
  tc_piv_inventory_cursor* cursor = &state->cursor;
  TC_PIV_data_object data;
  const TC_PIV_result received = tc_piv_get_data_finish(link, inventory_tag(cursor), cursor->region,
                                                        &data, &state->wire, result, answer);
  return inventory_received(link, cursor, received, &data);
}
#endif

const TC_PIV_object* TC_PIV_inventory_find(const TC_PIV_inventory* inventory, uint16_t container)
{
  if (!inventory)
    return NULL;
  for (size_t i = 0; i < inventory->count; ++i)
    if (inventory->objects[i].info->container == container)
      return &inventory->objects[i];
  return NULL;
}

void TC_PIV_inventory_clear(TC_PIV_inventory* inventory)
{
  if (!inventory)
    return;
  TC_secure_zero(inventory->pool, inventory->pool_used);
  TC_secure_zero(inventory->objects, inventory->capacity * sizeof *inventory->objects);
  inventory->count = 0;
  inventory->pool = NULL;
  inventory->pool_used = 0;
  TC_secure_zero(&inventory->link, sizeof inventory->link);
}
#endif
