/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PIV_INVENTORY_INTERNAL_H_
#define TC_PIV_INVENTORY_INTERNAL_H_
#include <tiny_crypto/piv_catalog.h>
#include "piv_link_internal.h"

#if TC_PIV_NEEDS_INVENTORY
/* Track both retained bytes and all bytes offered to the transport. */
typedef struct {
  TC_PIV_inventory* inventory;
  TC_buffer pool;
  size_t* work;
  TC_PIV_link_info info;
  size_t count, index, cap, used, touched;
  unsigned flags;
  TC_PIV_object object;
  TC_buffer region;
} tc_piv_inventory_cursor;

#if TC_APDU_ENABLE_CHANNEL
typedef struct {
  tc_piv_inventory_cursor cursor;
  tc_piv_wire_command wire;
  uint8_t command[TC_PIV_GET_DATA_COMMAND_BYTES];
} tc_piv_inventory_exchange;

/* Keep link, pool, result and work exclusively borrowed until the inventory
 * completes. Abort the APDU exchange before finishing a transport failure. */
TC_PIV_result tc_piv_inventory_init(TC_PIV_link* link, const TC_PIV_inventory_plan* plan,
                                    TC_buffer pool, size_t* work, TC_PIV_inventory* inventory,
                                    tc_piv_inventory_exchange* state);
/* On OK, sends is 1 for a prepared APDU or 0 for a complete inventory. */
TC_PIV_result tc_piv_inventory_begin(TC_PIV_link* link, tc_piv_inventory_exchange* state,
                                     TC_APDU_exchange* exchange, TC_APDU_transmission* send,
                                     uint8_t* sends);
TC_PIV_result tc_piv_inventory_finish(TC_PIV_link* link, tc_piv_inventory_exchange* state,
                                      TC_APDU_result result, const TC_APDU_response* answer);
#endif
#endif
#endif
