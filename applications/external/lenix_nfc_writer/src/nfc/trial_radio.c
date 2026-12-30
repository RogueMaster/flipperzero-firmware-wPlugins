// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#include "trial_radio.h"
#include <string.h>

static void address(uint8_t* request, const uint8_t uid[8]) {
    request[0] = ISO15693_3_REQ_FLAG_DATA_RATE_HI | ISO15693_3_REQ_FLAG_T4_ADDRESSED;
    for(unsigned i = 0; i < 8; ++i)
        request[2 + i] = uid[7 - i];
}

static bool exchange(TrialRadio* radio, const uint8_t* frame, size_t size, uint32_t wait) {
    bit_buffer_copy_bytes(radio->tx, frame, size);
    bit_buffer_reset(radio->rx);
    return iso15693_3_poller_send_frame(radio->iso, radio->tx, radio->rx, wait) ==
           Iso15693_3ErrorNone;
}

bool radio_inspect(void* context, TrialScan* scan) {
    TrialRadio* radio = context;
    *scan = (TrialScan){0};
    if(!valid_reading(&radio->target) || !(radio->target.uid[3] & 0x10)) return false;

    uint8_t request[10] = {0, ISO15693_3_CMD_GET_SYS_INFO};
    address(request, radio->target.uid);
    if(!exchange(radio, request, sizeof(request), ISO15693_3_FDT_POLL_FC)) return false;

    // Require all four standard fields, exactly eight blocks and no reserved size bits.
    const uint8_t* reply = bit_buffer_get_data(radio->rx);
    if(bit_buffer_get_size(radio->rx) != 15U * 8U || reply[0] || reply[1] != 0x0F ||
       memcmp(reply + 2, request + 2, 8) || reply[12] != BlockCount - 1 ||
       reply[13] != BlockSize - 1)
        return false;

    scan->dsfid = reply[10];
    scan->afi = reply[11];
    scan->ic_reference = reply[14];
    scan->tag = radio->target;
    if(!read_addressed_blocks(radio->iso, radio->tx, radio->rx, &scan->tag)) return false;

    uint8_t uid[8];
    if(iso15693_3_poller_inventory(radio->iso, uid) != Iso15693_3ErrorNone ||
       memcmp(uid, scan->tag.uid, sizeof(uid)))
        return false;
    scan->complete_without_retry = true;
    return true;
}

static bool attempt_block(
    void* context,
    const uint8_t uid[8],
    uint8_t block,
    const uint8_t data[BlockSize]) {
    TrialRadio* radio = context;
    const BlockTrial* transaction = radio->transaction;
    if(!transaction || block >= BlockCount || transaction->state != TrialUnknown ||
       transaction->block != block || !(transaction->plan.changed & (1U << block)) ||
       (transaction->verified & (1U << block)) ||
       memcmp(data, transaction->plan.bytes + block * BlockSize, BlockSize) ||
       memcmp(uid, radio->target.uid, sizeof(radio->target.uid)))
        return false;
    uint8_t request[11 + BlockSize] = {0, ISO15693_3_CMD_WRITE_BLOCK};
    address(request, uid);
    request[10] = block;
    memcpy(request + 11, data, BlockSize);

    // 20 ms at 13.56 MHz. Never retry, even if the answer is missing.
    if(!exchange(radio, request, sizeof(request), 271200U)) return false;
    return bit_buffer_get_size(radio->rx) == 8 && bit_buffer_get_data(radio->rx)[0] == 0;
}

void radio_confirm(TrialRadio* radio, BlockTrial* trial, const TrialConsent* consent) {
    radio->transaction = trial;
    trial_confirm(trial, consent, radio_inspect, attempt_block, radio);
    radio->transaction = NULL;
}
