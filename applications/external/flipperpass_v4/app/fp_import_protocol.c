#include "fp_import_protocol.h"
#include "../core/fp_memory.h"
#include "../crypto/fp_crypto.h"
#include <string.h>

static const uint8_t magic[] = {'F', 'P', 'S', 'I'};
static const uint8_t label[] = "FlipperPass/FPSI/v1/PC-to-device";

void fp_import_clear(FpImportSession* session) {
    fp_secure_zero(session, sizeof(*session));
}

FpStatus fp_import_begin(FpImportSession* session, FpImportMode mode) {
    if(!session) return FpStatusInvalid;
    fp_import_clear(session);
    if(mode != FpImportPassword && mode != FpImportRecord) return FpStatusInvalid;

    uint8_t secret[FP_IMPORT_SECRET_SIZE] = {0};
    FpStatus status = fp_rng(secret, sizeof(secret));
    if(!status) status = fp_rng(session->session_id, sizeof(session->session_id));
    if(!status)
        status = fp_hkdf(
            secret,
            sizeof(secret),
            session->session_id,
            sizeof(session->session_id),
            label,
            sizeof(label) - 1,
            session->key.b,
            sizeof(session->key.b));
    if(!status) {
        static const char hex[] = "0123456789ABCDEF";
        for(size_t i = 0; i < sizeof(secret); i++) {
            session->code[2 * i] = hex[secret[i] >> 4];
            session->code[2 * i + 1] = hex[secret[i] & 15];
        }
        session->mode = mode;
    } else {
        fp_import_clear(session);
    }
    fp_secure_zero(secret, sizeof(secret));
    return status;
}

void fp_import_hello(const FpImportSession* session, uint8_t out[FP_IMPORT_HELLO_SIZE]) {
    memcpy(out, magic, sizeof(magic));
    out[4] = FP_IMPORT_VERSION;
    out[5] = (uint8_t)session->mode;
    memcpy(out + 6, session->session_id, FP_IMPORT_SESSION_SIZE);
}

FpStatus fp_import_frame_size(const FpImportSession* session, size_t* size) {
    if(!session || !size || session->consumed || session->length < FP_IMPORT_HEADER_SIZE)
        return FpStatusInvalid;
    const uint8_t* p = session->frame;
    if(memcmp(p, magic, sizeof(magic)) || p[4] != FP_IMPORT_VERSION ||
       p[5] != (uint8_t)session->mode ||
       !fp_ct_equal(p + 8, session->session_id, FP_IMPORT_SESSION_SIZE))
        return FpStatusInvalid;
    size_t length = (size_t)p[6] | ((size_t)p[7] << 8);
    if(session->mode == FpImportPassword) {
        if(!length || length > FP_PASSWORD_MAX) return FpStatusInvalid;
    } else if(session->mode == FpImportRecord) {
        if(length < 6 || length > FP_IMPORT_PAYLOAD_MAX) return FpStatusInvalid;
    } else {
        return FpStatusInvalid;
    }
    *size = FP_IMPORT_HEADER_SIZE + length + FP_TAG_SIZE;
    return FpStatusOk;
}

static bool printable(const uint8_t* data, size_t length) {
    for(size_t i = 0; i < length; ++i)
        if(data[i] < 32 || data[i] > 126) return false;
    return true;
}

static FpStatus decode_record(FpImportSession* session, const uint8_t* pt, size_t length) {
    if(session->mode == FpImportPassword) {
        if(!length || length > FP_PASSWORD_MAX || !printable(pt, length)) return FpStatusInvalid;
        memcpy(session->pending.password, pt, length);
        return FpStatusOk;
    }
    /* Full-record payload: four 1-byte lengths, then the four ASCII fields. */
    if(length < 4) return FpStatusInvalid;
    const size_t caps[] = {FP_SERVICE_MAX, FP_LOGIN_MAX, FP_PASSWORD_MAX, FP_DOMAIN_MAX};
    char* fields[] = {
        session->pending.service,
        session->pending.login,
        session->pending.password,
        session->pending.expected_domain};
    if(!pt[0] || !pt[2]) return FpStatusInvalid;
    size_t offset = 4;
    for(size_t i = 0; i < 4; ++i) {
        const size_t n = pt[i];
        if(n > caps[i] || n > length - offset || !printable(pt + offset, n))
            return FpStatusInvalid;
        memcpy(fields[i], pt + offset, n);
        offset += n;
    }
    if(offset != length) return FpStatusInvalid;
    /* Never permit the sender to set an ID or relax USB typing policy. */
    session->pending.id = 0;
    session->pending.high_value = true;
    return FpStatusOk;
}

FpStatus fp_import_decode(FpImportSession* session) {
    if(!session || session->consumed) return FpStatusInvalid;
    size_t expected = 0;
    FpStatus status = fp_import_frame_size(session, &expected);
    session->consumed = true;
    fp_secure_zero(&session->pending, sizeof(session->pending));
    uint8_t plaintext[FP_IMPORT_PAYLOAD_MAX] = {0};
    if(!status && session->length != expected) status = FpStatusInvalid;
    if(!status) {
        const uint8_t* p = session->frame;
        const size_t length = expected - FP_IMPORT_HEADER_SIZE - FP_TAG_SIZE;
        status = fp_aead_decrypt(
            &session->key,
            p + 24,
            p,
            FP_IMPORT_HEADER_SIZE,
            p + FP_IMPORT_HEADER_SIZE,
            length,
            p + FP_IMPORT_HEADER_SIZE + length,
            plaintext);
        if(!status) status = decode_record(session, plaintext, length);
    }
    fp_secure_zero(plaintext, sizeof(plaintext));
    fp_secure_zero(&session->key, sizeof(session->key));
    fp_secure_zero(session->code, sizeof(session->code));
    fp_secure_zero(session->frame, sizeof(session->frame));
    fp_secure_zero(session->session_id, sizeof(session->session_id));
    session->length = 0;
    if(status) fp_secure_zero(&session->pending, sizeof(session->pending));
    return status;
}
