// From the firmware's lib/nfc/protocols/mf_classic/mf_classic_listener.c (GPLv3), without value
// blocks, which no Iron Logic reader seen uses, or listener events
#include "scout_mfc.h"
#include "scout_iso14443a.h"
#include "scout_rules.h"

#include <bit_lib/bit_lib.h>
#include <furi.h>
#include <furi_hal_random.h>
#include <nfc/helpers/crypto1.h>
#include <nfc/helpers/iso14443_crc.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_listener.h>

#define SCOUT_MFC_BUFF_SIZE (64U)

// No MIFARE Classic command is 8 bits or shorter
#define SCOUT_MFC_SHORT_FRAME_MAX_BITS (8U)
#define SCOUT_MFC_CMD_BITS             (16U)
// Some devices (like Pixel) send a 15-bit HALT: answer it with silence (IDLE), not NACK
#define SCOUT_MFC_HALT_15_BITS         (15U)

typedef enum {
    ScoutMfcStateIdle,
    ScoutMfcStateAuthComplete,
    // After a 7-bit 0x50, or a REQA right after the select: ATQA the next REQA/WUPA, then go
    // IDLE, not READY
    ScoutMfcStateProbe,
} ScoutMfcState;

// The reader's next frame finishes a command
typedef enum {
    ScoutMfcPendingNone,
    ScoutMfcPendingAuth, // {nR}{aR}
    ScoutMfcPendingWrite, // the block's 16 bytes
} ScoutMfcPending;

typedef enum {
    ScoutMfcReplyDone,
    ScoutMfcReplyAck,
    ScoutMfcReplyNack,
    ScoutMfcReplySleep,
    ScoutMfcReplyHalt,
} ScoutMfcReply;

struct ScoutMfc {
    Iso14443_3aListener* iso3; // the event's, valid inside scout_mfc_run only
    MfClassicData* data;
    uint16_t total_block_num;
    uint32_t cuid;

    ScoutMfcState state;
    bool encrypted;
    ScoutMfcPending pending;
    uint8_t write_block;
    bool probe_atqa; // just sent, for scout_mfc_take_probe_atqa
    // TP sends the selected card nothing before its first AUTH, where every other setting
    // probes. Judged by each select's first frame until it is off or seen: a broken frame or
    // noise decides nothing, as it may have been TP's AUTH
    ScoutTpResult tp;
    bool tp_first; // the frame that judges TP this select is yet to come

    Crypto1* crypto;
    MfClassicAuthContext auth_context;
    // The next plain AUTH's nonce, drawn ahead: the RNG is shared with the radio core and may wait
    MfClassicNt nt_next;

    BitBuffer* tx_plain;
    BitBuffer* tx_encrypted;
    BitBuffer* rx_plain;
};

static void scout_mfc_reset_state(ScoutMfc* mfc) {
    crypto1_reset(mfc->crypto);
    memset(&mfc->auth_context, 0, sizeof(mfc->auth_context));
    mfc->state = ScoutMfcStateIdle;
    mfc->encrypted = false;
    mfc->pending = ScoutMfcPendingNone;
    mfc->write_block = 0;
}

// The cipher keyed for the AUTH, which waits for {nR}{aR}. @return what the cipher takes next,
// nT ^ UID
static uint32_t scout_mfc_auth_start(
    ScoutMfc* mfc,
    MfClassicKeyType key_type,
    uint8_t block_num,
    const MfClassicNt* nt) {
    MfClassicAuthContext* ctx = &mfc->auth_context;
    ctx->key_type = key_type;
    ctx->block_num = block_num;
    ctx->nt = *nt;
    const MfClassicKey key =
        mf_classic_get_key(mfc->data, mf_classic_get_sector_by_block(block_num), key_type);
    crypto1_init(mfc->crypto, bit_lib_bytes_to_num_be(key.data, sizeof(MfClassicKey)));
    mfc->pending = ScoutMfcPendingAuth;
    return bit_lib_bytes_to_num_be(nt->data, sizeof(MfClassicNt)) ^ mfc->cuid;
}

// A plain AUTH: its nT is the nonce drawn ahead, sent already
static void scout_mfc_auth_plain(ScoutMfc* mfc, MfClassicKeyType key_type, uint8_t block_num) {
    crypto1_word(mfc->crypto, scout_mfc_auth_start(mfc, key_type, block_num, &mfc->nt_next), 0);
    furi_hal_random_fill_buf(mfc->nt_next.data, sizeof(MfClassicNt));
}

static ScoutMfcReply scout_mfc_auth(ScoutMfc* mfc, MfClassicKeyType key_type, uint8_t block_num) {
    mfc->state = ScoutMfcStateIdle;
    if(block_num >= mfc->total_block_num) return ScoutMfcReplyNack;

    if(!mfc->encrypted) {
        // nT first: the RNG draw after it may wait past the reply's slot
        bit_buffer_copy_bytes(mfc->tx_plain, mfc->nt_next.data, sizeof(MfClassicNt));
        iso14443_3a_listener_tx(mfc->iso3, mfc->tx_plain);
        scout_mfc_auth_plain(mfc, key_type, block_num);
        return ScoutMfcReplyDone;
    }

    // Nested: nT goes out encrypted with the new sector's key
    MfClassicNt nt;
    furi_hal_random_fill_buf(nt.data, sizeof(MfClassicNt));
    uint8_t key_stream[4] = {};
    bit_lib_num_to_bytes_be(
        scout_mfc_auth_start(mfc, key_type, block_num, &nt), sizeof(uint32_t), key_stream);
    bit_buffer_copy_bytes(mfc->tx_plain, nt.data, sizeof(MfClassicNt));
    crypto1_encrypt(mfc->crypto, key_stream, mfc->tx_plain, mfc->tx_encrypted);
    iso14443_3a_listener_tx_with_custom_parity(mfc->iso3, mfc->tx_encrypted);
    return ScoutMfcReplyDone;
}

static ScoutMfcReply scout_mfc_auth_answer(ScoutMfc* mfc, const BitBuffer* buff) {
    // TP's guard: until TP is off, as if the reader lacked the key, so it never reads the card's
    // value, nor writes a new one. Even after an AUTH with no CRC, which decided nothing
    if(mfc->tp.state != ScoutTpOff) return ScoutMfcReplySleep;
    if(bit_buffer_get_size_bytes(buff) != (sizeof(MfClassicNr) + sizeof(MfClassicAr))) {
        return ScoutMfcReplySleep;
    }
    MfClassicAuthContext* ctx = &mfc->auth_context;
    bit_buffer_write_bytes_mid(buff, ctx->nr.data, 0, sizeof(MfClassicNr));
    bit_buffer_write_bytes_mid(buff, ctx->ar.data, sizeof(MfClassicNr), sizeof(MfClassicAr));

    const uint32_t nr_num = bit_lib_bytes_to_num_be(ctx->nr.data, sizeof(MfClassicNr));
    const uint32_t ar_num = bit_lib_bytes_to_num_be(ctx->ar.data, sizeof(MfClassicAr));
    const uint32_t nt_num = bit_lib_bytes_to_num_be(ctx->nt.data, sizeof(MfClassicNt));

    crypto1_word(mfc->crypto, nr_num, 1);
    const uint32_t secret_poller = ar_num ^ crypto1_word(mfc->crypto, 0, 0);
    // The reader lacks the dump's key: a real card stays silent
    if(secret_poller != crypto1_prng_successor(nt_num, 64)) return ScoutMfcReplySleep;

    const uint32_t at_num = crypto1_prng_successor(nt_num, 96);
    bit_lib_num_to_bytes_be(at_num, sizeof(uint32_t), ctx->at.data);
    bit_buffer_copy_bytes(mfc->tx_plain, ctx->at.data, sizeof(MfClassicAr));
    crypto1_encrypt(mfc->crypto, NULL, mfc->tx_plain, mfc->tx_encrypted);
    iso14443_3a_listener_tx_with_custom_parity(mfc->iso3, mfc->tx_encrypted);

    mfc->state = ScoutMfcStateAuthComplete;
    mfc->encrypted = true;
    return ScoutMfcReplyDone;
}

static bool scout_mfc_in_auth_sector(const ScoutMfc* mfc, uint8_t block_num) {
    return mfc->state == ScoutMfcStateAuthComplete && block_num < mfc->total_block_num &&
           mf_classic_get_sector_by_block(block_num) ==
               mf_classic_get_sector_by_block(mfc->auth_context.block_num);
}

static ScoutMfcReply scout_mfc_read(ScoutMfc* mfc, uint8_t block_num) {
    if(!scout_mfc_in_auth_sector(mfc, block_num)) return ScoutMfcReplyNack;
    MfClassicData* data = mfc->data;
    const MfClassicKeyType key_type = mfc->auth_context.key_type;

    MfClassicBlock block = data->block[block_num];
    if(mf_classic_is_sector_trailer(block_num)) {
        MfClassicSectorTrailer* sec_tr = (MfClassicSectorTrailer*)&block;
        if(!mf_classic_is_allowed_access(data, block_num, key_type, MfClassicActionKeyARead)) {
            memset(sec_tr->key_a.data, 0, sizeof(MfClassicKey));
        }
        if(!mf_classic_is_allowed_access(data, block_num, key_type, MfClassicActionKeyBRead)) {
            memset(sec_tr->key_b.data, 0, sizeof(MfClassicKey));
        }
        if(!mf_classic_is_allowed_access(data, block_num, key_type, MfClassicActionACRead)) {
            memset(sec_tr->access_bits.data, 0, sizeof(MfClassicAccessBits));
        }
    } else if(!mf_classic_is_allowed_access(data, block_num, key_type, MfClassicActionDataRead)) {
        return ScoutMfcReplyNack;
    }

    bit_buffer_copy_bytes(mfc->tx_plain, block.data, sizeof(MfClassicBlock));
    iso14443_crc_append(Iso14443CrcTypeA, mfc->tx_plain);
    crypto1_encrypt(mfc->crypto, NULL, mfc->tx_plain, mfc->tx_encrypted);
    iso14443_3a_listener_tx_with_custom_parity(mfc->iso3, mfc->tx_encrypted);
    return ScoutMfcReplyDone;
}

static ScoutMfcReply scout_mfc_write(ScoutMfc* mfc, uint8_t block_num) {
    if(block_num == 0 || !scout_mfc_in_auth_sector(mfc, block_num)) return ScoutMfcReplyNack;
    mfc->write_block = block_num;
    mfc->pending = ScoutMfcPendingWrite;
    return ScoutMfcReplyAck;
}

// Into the emulation's own copy: the dump file is never written
static ScoutMfcReply scout_mfc_write_data(ScoutMfc* mfc, const BitBuffer* buff) {
    if(bit_buffer_get_size_bytes(buff) != sizeof(MfClassicBlock)) return ScoutMfcReplyNack;

    const uint8_t block_num = mfc->write_block;
    const MfClassicKeyType key_type = mfc->auth_context.key_type;
    MfClassicBlock block = mfc->data->block[block_num];

    if(mf_classic_is_sector_trailer(block_num)) {
        MfClassicSectorTrailer* sec_tr = (MfClassicSectorTrailer*)&block;
        const bool key_a =
            mf_classic_is_allowed_access(mfc->data, block_num, key_type, MfClassicActionKeyAWrite);
        const bool key_b =
            mf_classic_is_allowed_access(mfc->data, block_num, key_type, MfClassicActionKeyBWrite);
        const bool ac =
            mf_classic_is_allowed_access(mfc->data, block_num, key_type, MfClassicActionACWrite);
        if(!key_a && !key_b && !ac) return ScoutMfcReplyNack;
        if(key_a) bit_buffer_write_bytes_mid(buff, sec_tr->key_a.data, 0, sizeof(MfClassicKey));
        if(key_b) bit_buffer_write_bytes_mid(buff, sec_tr->key_b.data, 10, sizeof(MfClassicKey));
        if(ac) {
            bit_buffer_write_bytes_mid(
                buff, sec_tr->access_bits.data, 6, sizeof(MfClassicAccessBits));
        }
    } else if(mf_classic_is_allowed_access(
                  mfc->data, block_num, key_type, MfClassicActionDataWrite)) {
        bit_buffer_write_bytes_mid(buff, block.data, 0, sizeof(MfClassicBlock));
    } else {
        return ScoutMfcReplyNack;
    }

    mfc->data->block[block_num] = block;
    return ScoutMfcReplyAck;
}

static ScoutMfcReply scout_mfc_command(ScoutMfc* mfc, const BitBuffer* buff) {
    const ScoutMfcPending pending = mfc->pending;
    mfc->pending = ScoutMfcPendingNone;
    if(pending == ScoutMfcPendingAuth) return scout_mfc_auth_answer(mfc, buff);
    if(pending == ScoutMfcPendingWrite) return scout_mfc_write_data(mfc, buff);

    const size_t bits = bit_buffer_get_size(buff);
    const uint8_t cmd = bit_buffer_get_byte(buff, 0);
    if(cmd == MF_CLASSIC_CMD_HALT_MSB &&
       (bits == SCOUT_MFC_CMD_BITS || bits == SCOUT_MFC_HALT_15_BITS)) {
        return bit_buffer_get_byte(buff, 1) == MF_CLASSIC_CMD_HALT_LSB ? ScoutMfcReplyHalt :
                                                                         ScoutMfcReplyNack;
    }
    if(bits != SCOUT_MFC_CMD_BITS) return ScoutMfcReplyNack;

    const uint8_t block_num = bit_buffer_get_byte(buff, 1);
    switch(cmd) {
    case MF_CLASSIC_CMD_AUTH_KEY_A:
        return scout_mfc_auth(mfc, MfClassicKeyTypeA, block_num);
    case MF_CLASSIC_CMD_AUTH_KEY_B:
        return scout_mfc_auth(mfc, MfClassicKeyTypeB, block_num);
    case MF_CLASSIC_CMD_READ_BLOCK:
        return scout_mfc_read(mfc, block_num);
    case MF_CLASSIC_CMD_WRITE_BLOCK:
        return scout_mfc_write(mfc, block_num);
    default:
        return ScoutMfcReplyNack;
    }
}

static void scout_mfc_send_short_frame(ScoutMfc* mfc, uint8_t data) {
    BitBuffer* tx_buffer = mfc->tx_plain;
    bit_buffer_set_size(mfc->tx_plain, 4);
    bit_buffer_set_byte(mfc->tx_plain, 0, data);
    if(mfc->encrypted) {
        crypto1_encrypt(mfc->crypto, NULL, mfc->tx_plain, mfc->tx_encrypted);
        tx_buffer = mfc->tx_encrypted;
    }
    iso14443_3a_listener_tx_with_custom_parity(mfc->iso3, tx_buffer);
}

// A frame that decoded clean: 7-bit, or with its CRC. us: its start after the SAK
static void scout_mfc_tp_seen(ScoutMfc* mfc, size_t bits, const uint8_t* data, uint16_t us) {
    if(!mfc->tp_first) return;
    const ScoutTpTell tell = scout_rules_tp_tell(bits, data[0]);
    if(tell == ScoutTpTellNone) return;
    mfc->tp_first = false;
    const uint8_t block = tell == ScoutTpTellAuth ? data[1] : 0;
    const ScoutTp tp = scout_rules_tp_next(mfc->tp.state, tell, block, us);
    // Held again: a timed AUTH tells more than one through the chip
    const bool retimed = tp == ScoutTpHeld && mfc->tp.auth_us == SCOUT_TP_UNTIMED &&
                         us != SCOUT_TP_UNTIMED;
    if(tp == mfc->tp.state && !retimed) return;
    mfc->tp = (ScoutTpResult){.state = tp, .block = block, .auth_us = us};
}

static void scout_mfc_probe_seen(ScoutMfc* mfc) {
    scout_mfc_reset_state(mfc);
    mfc->state = ScoutMfcStateProbe;
}

// Hardware anticollision is off while selected: REQA/WUPA and probe frames reach us
static NfcCommand scout_mfc_short_frame(ScoutMfc* mfc, const BitBuffer* buff) {
    const bool is_7_bit = (bit_buffer_get_size(buff) == 7);
    const uint8_t cmd = bit_buffer_get_byte(buff, 0) & 0x7F;
    const bool is_req = is_7_bit && (cmd == SCOUT_CMD_REQA || cmd == SCOUT_CMD_WUPA);

    if(is_7_bit && cmd == MF_CLASSIC_CMD_HALT_MSB) {
        scout_mfc_probe_seen(mfc);
        return NfcCommandReset;
    }
    if(mfc->state == ScoutMfcStateProbe) {
        if(is_req) {
            bit_buffer_copy_bytes(mfc->tx_plain, mfc->data->iso14443_3a_data->atqa, 2);
            // The watch takes the probe SELECT off the pins, so the chip never sees it: IDLE, as
            // a real card after the pause. On a TX error stay in the probe, so the reader's
            // retried REQA gets the ATQA
            if(iso14443_3a_listener_tx(mfc->iso3, mfc->tx_plain) == Iso14443_3aErrorNone) {
                scout_mfc_reset_state(mfc);
                mfc->probe_atqa = true;
                return NfcCommandSleep;
            }
        }
        return NfcCommandReset;
    }
    scout_mfc_reset_state(mfc);
    return NfcCommandSleep;
}

static NfcCommand scout_mfc_reply(ScoutMfc* mfc, ScoutMfcReply reply, bool crc_valid) {
    switch(reply) {
    case ScoutMfcReplyAck:
        scout_mfc_send_short_frame(mfc, MF_CLASSIC_CMD_ACK);
        return NfcCommandContinue;
    case ScoutMfcReplyNack:
        scout_mfc_send_short_frame(
            mfc, MF_CLASSIC_CMD_NACK + MF_CLASSIC_CMD_NACK_TRANSFER_INVALID);
        scout_mfc_reset_state(mfc);
        return NfcCommandSleep;
    case ScoutMfcReplySleep:
        scout_mfc_reset_state(mfc);
        return NfcCommandSleep;
    case ScoutMfcReplyHalt:
        scout_mfc_reset_state(mfc);
        // A real chip takes a HALT without a valid CRC (15-bit, CRC-less) as junk: IDLE
        return crc_valid ? NfcCommandHalt : NfcCommandSleep;
    default:
        return NfcCommandContinue;
    }
}

NfcCommand scout_mfc_run(NfcGenericEvent event, void* context) {
    furi_check(context);
    furi_check(event.protocol == NfcProtocolIso14443_3a);
    ScoutMfc* mfc = context;
    mfc->iso3 = event.instance;
    const Iso14443_3aListenerEvent* iso3_event = event.event_data;

    if(iso3_event->type == Iso14443_3aListenerEventTypeFieldOff) {
        scout_mfc_reset_state(mfc);
        return NfcCommandSleep;
    }
    if(iso3_event->type == Iso14443_3aListenerEventTypeHalted) {
        static const uint8_t halt[] = {MF_CLASSIC_CMD_HALT_MSB, MF_CLASSIC_CMD_HALT_LSB};
        scout_mfc_tp_seen(mfc, SCOUT_MFC_CMD_BITS, halt, SCOUT_TP_UNTIMED);
        // Authed, mid-command or mid-probe a real chip rejects a plain HLTA: IDLE, not HALT
        const bool busy = mfc->state != ScoutMfcStateIdle || mfc->pending != ScoutMfcPendingNone ||
                          mfc->encrypted;
        scout_mfc_reset_state(mfc);
        return busy ? NfcCommandSleep : NfcCommandHalt;
    }
    if(iso3_event->type != Iso14443_3aListenerEventTypeReceivedData &&
       iso3_event->type != Iso14443_3aListenerEventTypeReceivedStandardFrame) {
        return NfcCommandContinue;
    }
    const BitBuffer* rx = iso3_event->data->buffer;
    const size_t bits = bit_buffer_get_size(rx);
    // Untimed: after the pins' wait. Never TP's AUTH, nor, once held, a probe that turns TP off
    if(mfc->tp_first &&
       (bits == 7U || iso3_event->type == Iso14443_3aListenerEventTypeReceivedStandardFrame)) {
        scout_mfc_tp_seen(mfc, bits, bit_buffer_get_data(rx), SCOUT_TP_UNTIMED);
    }
    if(bits <= SCOUT_MFC_SHORT_FRAME_MAX_BITS) {
        return scout_mfc_short_frame(mfc, rx);
    }
    if(mfc->state == ScoutMfcStateProbe) {
        // A frame over 8 bits ends the probe: IDLE, no reply
        scout_mfc_reset_state(mfc);
        return NfcCommandSleep;
    }

    // Only a decrypted frame can bring a valid CRC: the 3A layer takes a plain HLTA
    bool crc_valid = false;
    const BitBuffer* plain = rx;
    if(mfc->encrypted && mfc->state == ScoutMfcStateAuthComplete) {
        crypto1_decrypt(mfc->crypto, rx, mfc->rx_plain);
        crc_valid = iso14443_crc_check(Iso14443CrcTypeA, mfc->rx_plain);
        if(crc_valid) iso14443_crc_trim(mfc->rx_plain);
        plain = mfc->rx_plain;
    }
    return scout_mfc_reply(mfc, scout_mfc_command(mfc, plain), crc_valid);
}

const MfClassicNt* scout_mfc_peek_nt(const ScoutMfc* mfc) {
    furi_check(mfc);
    return &mfc->nt_next;
}

NfcCommand scout_mfc_take(ScoutMfc* mfc, const ScoutXtxResult* res) {
    furi_check(mfc);
    furi_check(res);
    // A select starts a new session, whatever the last one left
    scout_mfc_reset_state(mfc);
    mfc->tp_first = mfc->tp.state == ScoutTpOpen || mfc->tp.state == ScoutTpHeld;
    // CRC and parity outlast a field loss, noise does not: a 7-bit frame then decides nothing
    if(res->crc_ok || (res->bits == 7U && !res->field_lost)) {
        scout_mfc_tp_seen(mfc, res->bits, res->data, res->start_us);
    }
    // The pins took the select's first frame: no later one is, though the chip stays awake for
    // the probe's REQA after a 7-bit frame taken as the field dropped
    if(res->bits || res->lost) mfc->tp_first = false;
    if(res->sent) {
        const uint8_t block_num = res->data[1];
        // No such block: the reader's {nR}{aR} finds no AUTH pending and gets a NAK. A new nT
        // all the same: a repeated one is a clone's tell
        if(block_num >= mfc->total_block_num) {
            furi_hal_random_fill_buf(mfc->nt_next.data, sizeof(MfClassicNt));
        } else {
            const bool key_b = res->data[0] == MF_CLASSIC_CMD_AUTH_KEY_B;
            scout_mfc_auth_plain(mfc, key_b ? MfClassicKeyTypeB : MfClassicKeyTypeA, block_num);
        }
        return NfcCommandContinue;
    }
    // Gen1's 50(7), or OTP 1's REQA: the probe REQA follows, then the SELECT
    if(res->bits == 7U &&
       (res->data[0] == MF_CLASSIC_CMD_HALT_MSB || res->data[0] == SCOUT_CMD_REQA)) {
        scout_mfc_probe_seen(mfc);
        return NfcCommandContinue;
    }
    if(!res->bits && !res->lost && !res->field_lost) return NfcCommandContinue;
    // Anything else the chip never got: HLTA halts, as in scout_mfc_run with nothing pending, the
    // rest is a NAK's or silence's IDLE, as is a field-off
    const bool halt = !res->field_lost && res->crc_ok && res->data[0] == MF_CLASSIC_CMD_HALT_MSB &&
                      res->data[1] == MF_CLASSIC_CMD_HALT_LSB;
    return halt ? NfcCommandHalt : NfcCommandSleep;
}

bool scout_mfc_take_probe_atqa(ScoutMfc* mfc) {
    furi_check(mfc);
    const bool sent = mfc->probe_atqa;
    mfc->probe_atqa = false;
    return sent;
}

ScoutTpResult scout_mfc_get_tp(const ScoutMfc* mfc) {
    furi_check(mfc);
    return mfc->tp;
}

ScoutMfc* scout_mfc_alloc(const MfClassicData* data) {
    furi_check(data);
    ScoutMfc* mfc = malloc(sizeof(ScoutMfc));
    mfc->data = mf_classic_alloc();
    mf_classic_copy(mfc->data, data);
    mfc->total_block_num = mf_classic_get_total_block_num(mfc->data->type);
    mfc->cuid = iso14443_3a_get_cuid(mfc->data->iso14443_3a_data);
    mfc->crypto = crypto1_alloc();
    mfc->tx_plain = bit_buffer_alloc(SCOUT_MFC_BUFF_SIZE);
    mfc->tx_encrypted = bit_buffer_alloc(SCOUT_MFC_BUFF_SIZE);
    mfc->rx_plain = bit_buffer_alloc(SCOUT_MFC_BUFF_SIZE);
    furi_hal_random_fill_buf(mfc->nt_next.data, sizeof(MfClassicNt));
    mfc->tp.state =
        (uint8_t)scout_rules_tp_start(iso14443_3a_get_sak(mfc->data->iso14443_3a_data));
    scout_mfc_reset_state(mfc);
    return mfc;
}

void scout_mfc_free(ScoutMfc* mfc) {
    furi_check(mfc);
    crypto1_free(mfc->crypto);
    bit_buffer_free(mfc->tx_plain);
    bit_buffer_free(mfc->tx_encrypted);
    bit_buffer_free(mfc->rx_plain);
    mf_classic_free(mfc->data);
    free(mfc);
}
