#include "sam_codec.h"
#include "uhf_response_codec.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <ctype.h>
#include <asn_application.h>
#include <der_encoder.h>
#include <ber_decoder.h>

static void check_receive_vectors(const char* path, unsigned expected) {
    FILE* file = fopen(path, "r");
    assert(file);
    char line[800];
    unsigned checked = 0;
    while(fgets(line, sizeof(line), file)) {
        const char* start = NULL;
        if(strncmp(line, "RX ", 3) == 0) start = line + 3;
        if(strncmp(line, "SAM_RX ", 7) == 0) start = line + 7;
        if(!start) continue;
        uint8_t frame[350];
        size_t length = 0;
        for(const char* cursor = start; isxdigit((unsigned char)cursor[0]) &&
                                         isxdigit((unsigned char)cursor[1]);
            cursor += 2) {
            unsigned value;
            if(sscanf(cursor, "%2x", &value) != 1) break;
            assert(length < sizeof(frame));
            frame[length++] = (uint8_t)value;
        }
        assert(length > 6);
        if(frame[6] != 0xBD && frame[6] != 0xBE && frame[6] != 0xA1) continue;
        SeaderDecodedPayload current;
        assert(seader_sam_decode_payload(&current, frame + 6, length - 6));
        for(size_t truncated = 0; truncated < length - 6; ++truncated)
            assert(!seader_sam_decode_payload(&current, frame + 6, truncated));
        assert(seader_sam_decode_payload(&current, frame + 6, length - 6));
#ifdef SEADER_CODEC_SANITIZE
        // The legacy reference decoder rejects captured PACS2 BER under
        // instrumentation. Exercise the hand parser without that runtime.
        if(frame[6] == 0xBD && frame[8] == 0xB3) {
            assert(current.payload.choice.response.present == Response_PR_samResponse2);
            assert(current.payload.choice.response.choice.samResponse2.choice.pacs.bits);
            checked++;
            continue;
        }
#endif
        Payload_t* reference = NULL;
        asn_dec_rval_t decoded = asn_decode(
            NULL, ATS_DER, &asn_DEF_Payload, (void**)&reference, frame + 6, length - 6);
        if(decoded.code != RC_OK || decoded.consumed != length - 6)
            fprintf(stderr, "%s frame %u tag %02x length %zu code %d consumed %zu\n",
                    path, checked, frame[6], length, decoded.code, decoded.consumed);
        assert(decoded.code == RC_OK && decoded.consumed == length - 6);
        assert(current.payload.present == reference->present);
        if(reference->present == Payload_PR_response) {
            const Response_t* old = &reference->choice.response;
            const Response_t* now = &current.payload.choice.response;
            assert(old->present == now->present);
            if(old->present == Response_PR_samResponse) {
                const OCTET_STRING_t* a = &old->choice.samResponse;
                const OCTET_STRING_t* b = &now->choice.samResponse;
                assert(a->size == b->size && memcmp(a->buf, b->buf, a->size) == 0);
                if(checked == 0 && strstr(path, "sam_startup")) {
                    uint8_t version[2];
                    assert(seader_sam_decode_version(a->buf, a->size, version));
                    assert(version[0] == 1 && version[1] == 0xbd);
                }
            } else if(old->present == Response_PR_samResponse2) {
                const Pacs2_t* a = &old->choice.samResponse2.choice.pacs;
                const Pacs2_t* b = &now->choice.samResponse2.choice.pacs;
                assert(a->bits && b->bits && a->bits->size == b->bits->size);
                assert(memcmp(a->bits->buf, b->bits->buf, a->bits->size) == 0);
                assert(a->oid && b->oid && a->oid->size == b->oid->size);
                assert(memcmp(a->oid->buf, b->oid->buf, a->oid->size) == 0);
                assert(a->type && b->type && *a->type == *b->type);
            }
        } else if(reference->present == Payload_PR_errorResponse) {
            assert(current.payload.choice.errorResponse.errorCode ==
                   reference->choice.errorResponse.errorCode);
            const OCTET_STRING_t* a = &reference->choice.errorResponse.data;
            const OCTET_STRING_t* b = &current.payload.choice.errorResponse.data;
            assert(a->size == b->size && memcmp(a->buf, b->buf, a->size) == 0);
        } else if(reference->present == Payload_PR_nfcCommand) {
            const NFCCommand_t* a = &reference->choice.nfcCommand;
            const NFCCommand_t* b = &current.payload.choice.nfcCommand;
            assert(a->present == b->present);
            if(a->present == NFCCommand_PR_nfcSend) {
                assert(a->choice.nfcSend.timeOut == b->choice.nfcSend.timeOut);
                assert(a->choice.nfcSend.data.size == b->choice.nfcSend.data.size);
                assert(memcmp(
                           a->choice.nfcSend.data.buf,
                           b->choice.nfcSend.data.buf,
                           a->choice.nfcSend.data.size) == 0);
                assert(a->choice.nfcSend.protocol.size == b->choice.nfcSend.protocol.size);
                assert(memcmp(
                           a->choice.nfcSend.protocol.buf,
                           b->choice.nfcSend.protocol.buf,
                           a->choice.nfcSend.protocol.size) == 0);
                assert((a->choice.nfcSend.format == NULL) == (b->choice.nfcSend.format == NULL));
            }
        }
        ASN_STRUCT_FREE(asn_DEF_Payload, reference);
        checked++;
    }
    fclose(file);
    if(checked != expected) fprintf(stderr, "%s checked %u expected %u\n", path, checked, expected);
    assert(checked == expected);
}

static void check_malformed(void) {
    const uint8_t good[] = {0xBD, 0x04, 0x8A, 0x02, 0x01, 0x02};
    SeaderDecodedPayload decoded;
    assert(seader_sam_decode_payload(&decoded, good, sizeof(good)));
    for(size_t length = 0; length < sizeof(good); ++length)
        assert(!seader_sam_decode_payload(&decoded, good, length));
    const uint8_t oversized[] = {0xBD, 0x84, 0xFF, 0xFF, 0xFF, 0xFF};
    assert(!seader_sam_decode_payload(&decoded, oversized, sizeof(oversized)));
    const uint8_t duplicate[] = {0xBD, 0x04, 0x8A, 0x00, 0x8A, 0x00};
    assert(!seader_sam_decode_payload(&decoded, duplicate, sizeof(duplicate)));
    const uint8_t wide_error[] =
        {0xBE, 0x09, 0x80, 0x05, 0x01, 0x00, 0x00, 0x00, 0x00, 0x81, 0x00};
    assert(!seader_sam_decode_payload(&decoded, wide_error, sizeof(wide_error)));
    const uint8_t negative_error[] =
        {0xBE, 0x09, 0x80, 0x05, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x81, 0x00};
    assert(seader_sam_decode_payload(&decoded, negative_error, sizeof(negative_error)));
    assert(decoded.payload.choice.errorResponse.errorCode == -1);
    uint8_t version[2];
    assert(!seader_sam_decode_version(good, sizeof(good), version));
    const uint8_t partial_version[] = {0x80, 0x02, 0x07, 0x35};
    version[0] = 0xaa;
    version[1] = 0xbb;
    assert(!seader_sam_decode_version(partial_version, sizeof(partial_version), version));
    assert(version[0] == 0xaa && version[1] == 0xbb);
    const uint8_t full_version[] = {
        0x80, 0x02, 0x07, 0x35, 0x81, 0x06, 0x79, 0x3d, 0x81, 0xf9, 0xf3, 0x85,
        0x82, 0x01, 0x04, 0xa5, 0x1e, 0x80, 0x04, 0x00, 0x00, 0x00, 0x01,
        0x81, 0x06, 0x05, 0x30, 0x00, 0x00, 0x00, 0x00, 0x82, 0x0b, 0x32,
        0x33, 0x30, 0x35, 0x31, 0x39, 0x31, 0x32, 0x32, 0x39, 0x5a, 0x83,
        0x01, 0x52};
    assert(seader_sam_decode_version(full_version, sizeof(full_version), version));
    assert(version[0] == 7 && version[1] == 0x35);
    uint8_t tiny[2];
    size_t offset, length;
    assert(!seader_uhf_encode_response(
        SeaderUhfResponsePasswordSet, NULL, 0, NULL, 0, tiny, sizeof(tiny), &offset, &length));
}

static void check(Payload_t* p) {
    uint8_t old[300]={0}, now[300]={0};
    asn_enc_rval_t encoded=der_encode_to_buffer(&asn_DEF_Payload,p,old,sizeof(old));
    size_t offset=0,length=0;
    assert(encoded.encoded >= 0);
    assert(seader_sam_encode_payload(p,now,sizeof(now),&offset,&length));
    if((size_t)encoded.encoded != length || memcmp(old,now+offset,length)) {
        fprintf(stderr,"mismatch type=%d old=%d new=%zu\n",p->present,(int)encoded.encoded,length);
        for(size_t i=0;i<(size_t)encoded.encoded;i++)fprintf(stderr,"%02X",old[i]);
        fprintf(stderr,"\n");
        for(size_t i=0;i<length;i++)fprintf(stderr,"%02X",now[offset+i]);
        fprintf(stderr,"\n");
        assert(0);
    }
}
static void check_uhf(
    Payload_t* payload,
    SeaderUhfResponseKind kind,
    const uint8_t* first,
    size_t first_len,
    const uint8_t* second,
    size_t second_len) {
    uint8_t old[300] = {0}, now[300] = {0};
    asn_enc_rval_t encoded = der_encode_to_buffer(&asn_DEF_Payload, payload, old, sizeof(old));
    size_t offset = 0, length = 0;
    assert(encoded.encoded >= 0);
    assert(seader_uhf_encode_response(
        kind, first, first_len, second, second_len, now, sizeof(now), &offset, &length));
    assert((size_t)encoded.encoded == length && memcmp(old, now + offset, length) == 0);
}
int main(void) {
    Payload_t p={0};
    p.present=Payload_PR_samCommand;
    p.choice.samCommand.present=SamCommand_PR_version;check(&p);
    p.choice.samCommand.present=SamCommand_PR_serialNumber;check(&p);
    p.choice.samCommand.present=SamCommand_PR_processConfigCard;check(&p);
    uint8_t msg[]={0x30,0x00};
    p.choice.samCommand.present=SamCommand_PR_processSNMPMessage;
    p.choice.samCommand.choice.processSNMPMessage=(OCTET_STRING_t){.buf=msg,.size=sizeof(msg)};check(&p);
    uint8_t long_message[160] = {0};
    p.choice.samCommand.choice.processSNMPMessage =
        (OCTET_STRING_t){.buf=long_message,.size=sizeof(long_message)};check(&p);
    uint8_t oid[]={0x2B,0x06,0x01,0x04};
    OCTET_STRING_t oidstr={.buf=oid,.size=sizeof(oid)};
    p.choice.samCommand.present=SamCommand_PR_requestPacs2;
    p.choice.samCommand.choice.requestPacs2.contentElementTag=4;
    p.choice.samCommand.choice.requestPacs2.oid=&oidstr;check(&p);
    uint8_t proto[]={0,2},csn[]={1,2,3,4},sak[]={8};
    OCTET_STRING_t sakstr={.buf=sak,.size=1};
    p.choice.samCommand.present=SamCommand_PR_cardDetected;
    CardDetails_t* card=&p.choice.samCommand.choice.cardDetected.detectedCardDetails;
    card->protocol=(OCTET_STRING_t){.buf=proto,.size=2};
    card->csn=(OCTET_STRING_t){.buf=csn,.size=4}; card->sak=&sakstr;check(&p);
    memset(&p,0,sizeof(p));p.present=Payload_PR_response;
    p.choice.response.present=Response_PR_nfcResponse;
    p.choice.response.choice.nfcResponse.present=NFCResponse_PR_nfcAck;check(&p);
    p.choice.response.choice.nfcResponse.present=NFCResponse_PR_nfcRx;
    uint8_t status[]={0,0};
    p.choice.response.choice.nfcResponse.choice.nfcRx.rfStatus=(OCTET_STRING_t){.buf=status,.size=2};
    check(&p);
    OCTET_STRING_t data = {.buf=msg,.size=sizeof(msg)};
    p.choice.response.choice.nfcResponse.choice.nfcRx.data=&data;
    check(&p);
    p.choice.response.present=Response_PR_uhfModuleResponse;
    UHFModuleResponse_t* u=&p.choice.response.choice.uhfModuleResponse;
    u->present=UHFModuleResponse_PR_uhfModuleResponseVersion;
    u->choice.uhfModuleResponseVersion=(OCTET_STRING_t){.buf=msg,.size=2};
    check_uhf(&p,SeaderUhfResponseVersion,msg,2,NULL,0);
    u->present=UHFModuleResponse_PR_uhfModuleResponseSetAccessPassword;
    check_uhf(&p,SeaderUhfResponsePasswordSet,NULL,0,NULL,0);
    I2CClockSpeed_t speed=100;
    u->present=UHFModuleResponse_PR_uhfModuleResponseGetProperties;
    u->choice.uhfModuleResponseGetProperties.i2cMaxClockSpeedInKHz=&speed;
    check_uhf(&p,SeaderUhfResponseProperties,NULL,0,NULL,0);
    u->present=UHFModuleResponse_PR_uhfModuleResponseGetPrivateData;
    u->choice.uhfModuleResponseGetPrivateData.tid=(OCTET_STRING_t){.buf=csn,.size=4};
    u->choice.uhfModuleResponseGetPrivateData.userData=(OCTET_STRING_t){.buf=msg,.size=2};
    check_uhf(&p,SeaderUhfResponsePrivateData,csn,4,msg,2);
    check_receive_vectors("lib/host_tests/vectors/sam_startup.samvec", 7);
    check_receive_vectors("lib/host_tests/vectors/uhf_sam_access.samvec", 3);
    check_receive_vectors("lib/host_tests/vectors/iclass_picopass.hfvec", 10);
    check_receive_vectors("lib/host_tests/vectors/iclass_seos.hfvec", 12);
    check_malformed();
    puts("all encodings matched; startup vectors and malformed input passed");return 0;
}
