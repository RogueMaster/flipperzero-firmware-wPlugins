#include "gen2_poller_i.h"
#include <nfc/helpers/iso14443_crc.h>

#include <bit_lib/bit_lib.h>
#include "furi_hal_random.h"

#include <furi/furi.h>

#define TAG "GEN2_I"

MfClassicError mf_classic_process_error(Iso14443_3aError error) {
    MfClassicError ret = MfClassicErrorNone;

    switch(error) {
    case Iso14443_3aErrorNone:
        ret = MfClassicErrorNone;
        break;
    case Iso14443_3aErrorNotPresent:
        ret = MfClassicErrorNotPresent;
        break;
    case Iso14443_3aErrorColResFailed:
    case Iso14443_3aErrorCommunication:
    case Iso14443_3aErrorWrongCrc:
        ret = MfClassicErrorProtocol;
        break;
    case Iso14443_3aErrorTimeout:
        ret = MfClassicErrorTimeout;
        break;
    default:
        ret = MfClassicErrorProtocol;
        break;
    }
    return ret;
}

Gen2PollerError gen2_poller_process_iso3_error(Iso14443_3aError error) {
    Gen2PollerError ret = Gen2PollerErrorNone;

    switch(error) {
    case Iso14443_3aErrorNone:
        ret = Gen2PollerErrorNone;
        break;
    case Iso14443_3aErrorNotPresent:
        ret = Gen2PollerErrorNotPresent;
        break;
    case Iso14443_3aErrorWrongCrc:
        ret = Gen2PollerErrorProtocol;
        break;
    case Iso14443_3aErrorTimeout:
        ret = Gen2PollerErrorTimeout;
        break;
    default:
        ret = Gen2PollerErrorProtocol;
        break;
    }
    return ret;
}

Gen2PollerError gen2_poller_process_mifare_classic_error(MfClassicError error) {
    Gen2PollerError ret = Gen2PollerErrorNone;

    switch(error) {
    case MfClassicErrorNone:
        ret = Gen2PollerErrorNone;
        break;
    case MfClassicErrorNotPresent:
        ret = Gen2PollerErrorNotPresent;
        break;
    case MfClassicErrorProtocol:
        ret = Gen2PollerErrorProtocol;
        break;
    case MfClassicErrorAuth:
        ret = Gen2PollerErrorAuth;
        break;
    case MfClassicErrorTimeout:
        ret = Gen2PollerErrorTimeout;
        break;
    default:
        ret = Gen2PollerErrorProtocol;
        break;
    }

    return ret;
}

static Gen2PollerError gen2_poller_get_nt_common(
    Gen2Poller* instance,
    uint8_t block_num,
    MfClassicKeyType key_type,
    MfClassicNt* nt,
    bool is_nested) {
    MfClassicError ret = MfClassicErrorNone;
    Iso14443_3aError error = Iso14443_3aErrorNone;

    do {
        uint8_t auth_type = (key_type == MfClassicKeyTypeB) ? MF_CLASSIC_CMD_AUTH_KEY_B :
                                                              MF_CLASSIC_CMD_AUTH_KEY_A;
        uint8_t auth_cmd[2] = {auth_type, block_num};
        bit_buffer_copy_bytes(instance->tx_plain_buffer, auth_cmd, sizeof(auth_cmd));

        if(is_nested) {
            iso14443_crc_append(Iso14443CrcTypeA, instance->tx_plain_buffer);
            crypto1_encrypt(
                instance->crypto, NULL, instance->tx_plain_buffer, instance->tx_encrypted_buffer);
            error = iso14443_3a_poller_txrx_custom_parity(
                instance->iso3_poller,
                instance->tx_encrypted_buffer,
                instance->rx_plain_buffer, // NT gets decrypted by mf_classic_async_auth
                GEN2_POLLER_MAX_FWT);
            if(error != Iso14443_3aErrorNone) {
                ret = mf_classic_process_error(error);
                break;
            }
        } else {
            FURI_LOG_D(TAG, "Plain auth cmd");
            error = iso14443_3a_poller_send_standard_frame(
                instance->iso3_poller,
                instance->tx_plain_buffer,
                instance->rx_plain_buffer,
                GEN2_POLLER_MAX_FWT);
            // A bare tag nonce carries no CRC, so WrongCrc is the expected
            // "success" here. Anything else - including a CRC-valid (None) frame,
            // which is not a nonce - means no nonce was read; report it as an error
            // so callers never treat an unwritten nt as valid.
            if(error != Iso14443_3aErrorWrongCrc) {
                ret = (error == Iso14443_3aErrorNone) ? MfClassicErrorProtocol :
                                                        mf_classic_process_error(error);
                break;
            }
        }
        if(bit_buffer_get_size_bytes(instance->rx_plain_buffer) != sizeof(MfClassicNt)) {
            ret = MfClassicErrorProtocol;
            break;
        }

        if(nt) {
            bit_buffer_write_bytes(instance->rx_plain_buffer, nt->data, sizeof(MfClassicNt));
        }
    } while(false);

    return gen2_poller_process_mifare_classic_error(ret);
}

Gen2PollerError gen2_poller_get_nt(
    Gen2Poller* instance,
    uint8_t block_num,
    MfClassicKeyType key_type,
    MfClassicNt* nt) {
    return gen2_poller_get_nt_common(instance, block_num, key_type, nt, false);
}

Gen2PollerError gen2_poller_get_nt_nested(
    Gen2Poller* instance,
    uint8_t block_num,
    MfClassicKeyType key_type,
    MfClassicNt* nt) {
    return gen2_poller_get_nt_common(instance, block_num, key_type, nt, true);
}

static Gen2PollerError gen2_poller_auth_common(
    Gen2Poller* instance,
    uint8_t block_num,
    MfClassicKey* key,
    MfClassicKeyType key_type,
    MfClassicAuthContext* data,
    bool is_nested) {
    Gen2PollerError ret = Gen2PollerErrorNone;
    Iso14443_3aError error = Iso14443_3aErrorNone;

    do {
        MfClassicNt nt = {};
        if(is_nested) {
            ret = gen2_poller_get_nt_nested(instance, block_num, key_type, &nt);
        } else {
            ret = gen2_poller_get_nt(instance, block_num, key_type, &nt);
        }
        if(ret != Gen2PollerErrorNone) break;
        if(data) {
            data->nt = nt;
        }

        uint32_t cuid = iso14443_3a_get_cuid(nfc_poller_get_data(instance->poller));
        uint64_t key_num = bit_lib_bytes_to_num_be(key->data, sizeof(MfClassicKey));
        MfClassicNr nr = {};
        furi_hal_random_fill_buf(nr.data, sizeof(MfClassicNr));

        crypto1_encrypt_reader_nonce(
            instance->crypto,
            key_num,
            cuid,
            nt.data,
            nr.data,
            instance->tx_encrypted_buffer,
            is_nested);
        error = iso14443_3a_poller_txrx_custom_parity(
            instance->iso3_poller,
            instance->tx_encrypted_buffer,
            instance->rx_encrypted_buffer,
            GEN2_POLLER_MAX_FWT);

        if(error != Iso14443_3aErrorNone) {
            ret = gen2_poller_process_iso3_error(error);
            break;
        }
        if(bit_buffer_get_size_bytes(instance->rx_encrypted_buffer) != 4) {
            ret = Gen2PollerErrorAuth;
        }

        crypto1_word(instance->crypto, 0, 0);
        instance->auth_state = Gen2AuthStatePassed;

        if(data) {
            data->nr = nr;
            const uint8_t* nr_ar = bit_buffer_get_data(instance->tx_encrypted_buffer);
            memcpy(data->ar.data, &nr_ar[4], sizeof(MfClassicAr));
            bit_buffer_write_bytes(
                instance->rx_encrypted_buffer, data->at.data, sizeof(MfClassicAt));
        }
    } while(false);

    if(ret != Gen2PollerErrorNone) {
        iso14443_3a_poller_halt(instance->iso3_poller);
    }

    return ret;
}

Gen2PollerError gen2_poller_auth(
    Gen2Poller* instance,
    uint8_t block_num,
    MfClassicKey* key,
    MfClassicKeyType key_type,
    MfClassicAuthContext* data) {
    return gen2_poller_auth_common(instance, block_num, key, key_type, data, false);
}

Gen2PollerError gen2_poller_halt(Gen2Poller* instance) {
    Gen2PollerError ret = Gen2PollerErrorNone;
    Iso14443_3aError error = Iso14443_3aErrorNone;

    do {
        uint8_t halt_cmd[2] = {MF_CLASSIC_CMD_HALT_MSB, MF_CLASSIC_CMD_HALT_LSB};
        bit_buffer_copy_bytes(instance->tx_plain_buffer, halt_cmd, sizeof(halt_cmd));
        iso14443_crc_append(Iso14443CrcTypeA, instance->tx_plain_buffer);

        if(instance->auth_state == Gen2AuthStatePassed) {
            // Send an encrypted halt command
            crypto1_encrypt(
                instance->crypto, NULL, instance->tx_plain_buffer, instance->tx_encrypted_buffer);
            FURI_LOG_D(TAG, "Send enc halt");
            error = iso14443_3a_poller_txrx_custom_parity(
                instance->iso3_poller,
                instance->tx_encrypted_buffer,
                instance->rx_encrypted_buffer,
                GEN2_POLLER_MAX_FWT);
        }

        if(error != Iso14443_3aErrorNone) {
            FURI_LOG_D(TAG, "Enc halt error");
            // Do not break because we still need to halt the iso3 poller
        }

        // Send a regular halt command to halt the iso3 poller
        FURI_LOG_D(TAG, "Send reg halt");
        error = iso14443_3a_poller_halt(instance->iso3_poller);

        if(error != Iso14443_3aErrorTimeout) {
            FURI_LOG_D(TAG, "Reg halt error");
            // Do not break as well becaue the first halt command might have worked
            // and the card didn't respond because it was already halted
        }

        crypto1_reset(instance->crypto);
        instance->auth_state = Gen2AuthStateIdle;
    } while(false);

    return ret;
}

Gen2PollerError
    gen2_poller_read_block(Gen2Poller* instance, uint8_t block_num, MfClassicBlock* data) {
    Gen2PollerError ret = Gen2PollerErrorNone;

    do {
        uint8_t read_block_cmd[2] = {MF_CLASSIC_CMD_READ_BLOCK, block_num};
        bit_buffer_copy_bytes(instance->tx_plain_buffer, read_block_cmd, sizeof(read_block_cmd));
        iso14443_crc_append(Iso14443CrcTypeA, instance->tx_plain_buffer);

        crypto1_encrypt(
            instance->crypto, NULL, instance->tx_plain_buffer, instance->tx_encrypted_buffer);

        Iso14443_3aError error = iso14443_3a_poller_txrx_custom_parity(
            instance->iso3_poller,
            instance->tx_encrypted_buffer,
            instance->rx_encrypted_buffer,
            GEN2_POLLER_MAX_FWT);
        if(error != Iso14443_3aErrorNone) {
            ret = gen2_poller_process_iso3_error(error);
            break;
        }
        if(bit_buffer_get_size_bytes(instance->rx_encrypted_buffer) !=
           sizeof(MfClassicBlock) + 2) {
            ret = Gen2PollerErrorProtocol;
            break;
        }

        crypto1_decrypt(
            instance->crypto, instance->rx_encrypted_buffer, instance->rx_plain_buffer);

        if(!iso14443_crc_check(Iso14443CrcTypeA, instance->rx_plain_buffer)) {
            FURI_LOG_D(TAG, "Bad CRC reading block %d", block_num);
            ret = Gen2PollerErrorProtocol;
            break;
        }
        iso14443_crc_trim(instance->rx_plain_buffer);
        bit_buffer_write_bytes(instance->rx_plain_buffer, data->data, sizeof(MfClassicBlock));
    } while(false);

    return ret;
}

Gen2PollerError
    gen2_poller_write_block(Gen2Poller* instance, uint8_t block_num, const MfClassicBlock* data) {
    Gen2PollerError ret = Gen2PollerErrorNone;
    Iso14443_3aError error = Iso14443_3aErrorNone;

    do {
        uint8_t write_block_cmd[2] = {MF_CLASSIC_CMD_WRITE_BLOCK, block_num};
        bit_buffer_copy_bytes(instance->tx_plain_buffer, write_block_cmd, sizeof(write_block_cmd));
        iso14443_crc_append(Iso14443CrcTypeA, instance->tx_plain_buffer);

        crypto1_encrypt(
            instance->crypto, NULL, instance->tx_plain_buffer, instance->tx_encrypted_buffer);

        error = iso14443_3a_poller_txrx_custom_parity(
            instance->iso3_poller,
            instance->tx_encrypted_buffer,
            instance->rx_encrypted_buffer,
            GEN2_POLLER_MAX_FWT);
        if(error != Iso14443_3aErrorNone) {
            ret = gen2_poller_process_iso3_error(error);
            break;
        }
        if(bit_buffer_get_size(instance->rx_encrypted_buffer) != 4) {
            ret = Gen2PollerErrorProtocol;
            break;
        }

        crypto1_decrypt(
            instance->crypto, instance->rx_encrypted_buffer, instance->rx_plain_buffer);

        if(bit_buffer_get_byte(instance->rx_plain_buffer, 0) != MF_CLASSIC_CMD_ACK) {
            FURI_LOG_D(TAG, "NACK received");
            ret = Gen2PollerErrorProtocol;
            break;
        }

        bit_buffer_copy_bytes(instance->tx_plain_buffer, data->data, sizeof(MfClassicBlock));
        iso14443_crc_append(Iso14443CrcTypeA, instance->tx_plain_buffer);

        crypto1_encrypt(
            instance->crypto, NULL, instance->tx_plain_buffer, instance->tx_encrypted_buffer);

        error = iso14443_3a_poller_txrx_custom_parity(
            instance->iso3_poller,
            instance->tx_encrypted_buffer,
            instance->rx_encrypted_buffer,
            GEN2_POLLER_MAX_FWT);
        if(error != Iso14443_3aErrorNone) {
            ret = gen2_poller_process_iso3_error(error);
            break;
        }
        if(bit_buffer_get_size(instance->rx_encrypted_buffer) != 4) {
            ret = Gen2PollerErrorProtocol;
            break;
        }

        crypto1_decrypt(
            instance->crypto, instance->rx_encrypted_buffer, instance->rx_plain_buffer);

        if(bit_buffer_get_byte(instance->rx_plain_buffer, 0) != MF_CLASSIC_CMD_ACK) {
            FURI_LOG_D(TAG, "NACK received");
            ret = Gen2PollerErrorProtocol;
            break;
        }
    } while(false);

    return ret;
}

Gen2PollerError gen2_poller_probe_block0_writable(Gen2Poller* instance, bool* writable) {
    furi_assert(instance);
    furi_assert(writable);

    Gen2PollerError ret = Gen2PollerErrorNone;
    Iso14443_3aError error = Iso14443_3aErrorNone;
    *writable = false;

    // Non-destructive CUID probe: this sends ONLY the first phase of the two-phase
    // MIFARE write to block 0. A directly-writable block 0 (Gen2/CUID) ACKs it, while
    // a normal Classic NAKs its read-only manufacturer block. The 16-byte data phase is
    // never transmitted, so block 0 is never modified. The caller MUST drop the field
    // immediately afterwards (do not send any further frame) so nothing can be written.
    do {
        uint8_t write_block_cmd[2] = {MF_CLASSIC_CMD_WRITE_BLOCK, 0};
        bit_buffer_copy_bytes(instance->tx_plain_buffer, write_block_cmd, sizeof(write_block_cmd));
        iso14443_crc_append(Iso14443CrcTypeA, instance->tx_plain_buffer);

        crypto1_encrypt(
            instance->crypto, NULL, instance->tx_plain_buffer, instance->tx_encrypted_buffer);

        error = iso14443_3a_poller_txrx_custom_parity(
            instance->iso3_poller,
            instance->tx_encrypted_buffer,
            instance->rx_encrypted_buffer,
            GEN2_POLLER_MAX_FWT);
        if(error != Iso14443_3aErrorNone) {
            ret = gen2_poller_process_iso3_error(error);
            break;
        }
        if(bit_buffer_get_size(instance->rx_encrypted_buffer) != 4) {
            ret = Gen2PollerErrorProtocol;
            break;
        }

        crypto1_decrypt(
            instance->crypto, instance->rx_encrypted_buffer, instance->rx_plain_buffer);

        *writable = (bit_buffer_get_byte(instance->rx_plain_buffer, 0) == MF_CLASSIC_CMD_ACK);
    } while(false);

    return ret;
}
