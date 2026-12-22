/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Link state and the command dispatch shared by the PIV command sources. */
#ifndef TC_PIV_LINK_INTERNAL_H_
#define TC_PIV_LINK_INTERNAL_H_
#include <tiny_crypto/piv_command.h>
#include "piv_aid_internal.h"

#define TC_PIV_NEEDS_GET_DATA                                                                      \
  (TC_PIV_COMMAND_SELECTED(PIV_GET_DATA) || TC_PIV_COMMAND_SELECTED(TWIC_GET_DATA) ||              \
   TC_PIV_NEEDS_INVENTORY || TC_ENABLE_PIV_VCI)
#define TC_PIV_NEEDS_VERIFY_QUERY                                                                  \
  (TC_PIV_COMMAND_SELECTED(VERIFY_STATUS) || TC_PIV_COMMAND_SELECTED(PIN_VERIFY))
#define TC_PIV_NEEDS_VERIFY_SUBMIT (TC_PIV_COMMAND_SELECTED(PIN_VERIFY) || TC_ENABLE_PIV_VCI)
#define TC_PIV_NEEDS_SELECT                                                                        \
  (TC_PIV_COMMAND_SELECTED(PIV_SELECT) || TC_PIV_COMMAND_SELECTED(TWIC_SELECT) ||                  \
   TC_PIV_NEEDS_GET_DATA || TC_PIV_NEEDS_VERIFY_QUERY || TC_ENABLE_PIV_SM_APDU ||                  \
   TC_PIV_NEEDS_KEY_PROOF || TC_ENABLE_PIV_CARD_CHECK)
#define TC_PIV_NEEDS_APPLICATION                                                                   \
  (TC_PIV_COMMAND_SELECTED(PIV_APPLICATION) || TC_PIV_COMMAND_SELECTED(TWIC_APPLICATION) ||        \
   TC_PIV_NEEDS_SELECT)
#define TC_PIV_NEEDS_STATUS                                                                        \
  (TC_PIV_COMMAND_SELECTED(PIV_STATUS) || TC_PIV_COMMAND_SELECTED(TWIC_STATUS) ||                  \
   TC_PIV_NEEDS_VERIFY_QUERY || TC_PIV_NEEDS_INVENTORY)

static inline int tc_piv_public_application(TC_PIV_application_id application, unsigned piv,
                                            unsigned twic)
{
#if TC_PIV_COMMAND_OPERATIONS == TC_PIV_CMD_OP_ALL_ENABLED
  (void)application;
  (void)piv;
  (void)twic;
  return 1;
#else
  switch (application) {
  case TC_PIV_APPLICATION_PIV:
    return (TC_PIV_COMMAND_OPERATIONS & piv) != 0;
  case TC_PIV_APPLICATION_TWIC:
    return (TC_PIV_COMMAND_OPERATIONS & twic) != 0;
  default:
    /* Let the command handle unknown and unselected application state. */
    return 1;
  }
#endif
}

/* Private command entry points shared by composed card workflows. */
void tc_piv_link_info_get(const TC_PIV_link* link, TC_PIV_link_info* out);
uint16_t tc_piv_link_status(const TC_PIV_link* link);
TC_TLV_result tc_piv_application_read(TC_bytes response, TC_PIV_application_id expected,
                                      unsigned flags, TC_PIV_application* out);
#if TC_PIV_NEEDS_SELECT
TC_PIV_result tc_piv_select(TC_PIV_link* link, TC_PIV_application_id application, unsigned flags,
                            TC_buffer response, TC_PIV_application* out);
#if TC_APDU_ENABLE_CHANNEL
/* The staged SELECT holds the link and response exclusively until finish.
 * Abort the APDU exchange before finishing an uncertain transport failure. */
TC_PIV_result tc_piv_select_begin(TC_PIV_link* link, TC_PIV_application_id application,
                                  unsigned flags, TC_buffer response, TC_PIV_application* out,
                                  TC_APDU_exchange* exchange, TC_APDU_transmission* send);
TC_PIV_result tc_piv_select_finish(TC_PIV_link* link, TC_PIV_application_id application,
                                   unsigned flags, TC_buffer response, TC_PIV_application* out,
                                   TC_APDU_result result, const TC_APDU_response* answer);
#endif

#endif
/* Decode a complete GET DATA response for live reads and offline inventories. */
TC_TLV_result tc_piv_object_frame(TC_PIV_application_id application, TC_bytes data, uint16_t sw,
                                  TC_bytes tag, TC_PIV_data_object* out);
TC_PIV_result tc_piv_get_data(TC_PIV_link* link, TC_bytes tag, TC_buffer response,
                              TC_PIV_data_object* out);
TC_PIV_result tc_piv_verify_status(TC_PIV_link* link, uint8_t reference,
                                   TC_PIV_reference_status* out);
TC_PIV_result tc_piv_pin_verify(TC_PIV_link* link, uint8_t reference, TC_bytes pin,
                                unsigned minimum_retries, TC_PIV_reference_status* out);
TC_PIV_status tc_piv_status_classify(uint16_t sw, TC_PIV_command command,
                                     TC_PIV_application_id application, unsigned* retries);

TC_PIV_result tc_piv_link_exchange_finish(TC_PIV_link* link, TC_buffer response,
                                          const TC_APDU_response* out, TC_PIV_result result);

/* TC_PIV_link.flags bits. */
enum {
  TC_PIV_LINK_SECURED = 1u << 0,
  TC_PIV_LINK_SM_LOST = 1u << 1,
  TC_PIV_LINK_VCI = 1u << 2,
  TC_PIV_LINK_PIN_VERIFIED = 1u << 3
};

enum {
  TC_PIV_SW_SUCCESS_VALUE = 0x9000,
  TC_PIV_SW_END_OF_OBJECT_VALUE = 0x6282,
  TC_PIV_PLAIN_CLA = 0x00
};

/* Instructions that secure messaging protects (SP 800-73-5 Part 2 4.2).
 * CHANGE REFERENCE DATA (24) is outside this library. */
enum {
  TC_PIV_INS_VERIFY = 0x20,
  TC_PIV_INS_GENERAL_AUTHENTICATE = 0x87,
  TC_PIV_INS_GET_DATA = 0xcb
};

/* Prepared command and its wire encoding mode, held through one exchange. */
typedef struct {
  TC_APDU_command command;
  uint8_t secure;
} tc_piv_wire_command;

/* The command holds a tag list header and a tag of up to three bytes. */
#define TC_PIV_GET_DATA_COMMAND_BYTES 5u
#define TC_PIV_GET_DATA_TAG_BYTES (TC_PIV_GET_DATA_COMMAND_BYTES - 2u)

#if TC_APDU_ENABLE_CHANNEL
/* GET DATA retains its command scratch and the wire descriptor until finish. */
TC_PIV_result tc_piv_get_data_begin(TC_PIV_link* link, TC_bytes tag, TC_buffer response,
                                    TC_PIV_data_object* out, tc_piv_wire_command* wire,
                                    TC_buffer data, TC_APDU_exchange* exchange,
                                    TC_APDU_transmission* send);
TC_PIV_result tc_piv_get_data_finish(TC_PIV_link* link, TC_bytes tag, TC_buffer response,
                                     TC_PIV_data_object* out, const tc_piv_wire_command* wire,
                                     TC_APDU_result result, const TC_APDU_response* answer);
#endif

#define TC_PIV_VERIFY_ANSWER_BYTES 16u
#define TC_PIV_VERIFY_PIN_BYTES 8u

#if TC_APDU_ENABLE_CHANNEL
TC_PIV_result tc_piv_verify_exchange_begin(TC_PIV_link* link, uint8_t reference, TC_bytes data,
                                           TC_buffer response, tc_piv_wire_command* wire,
                                           TC_APDU_exchange* exchange, TC_APDU_transmission* send);
TC_PIV_result tc_piv_verify_exchange_finish(TC_PIV_link* link, TC_buffer response,
                                            const tc_piv_wire_command* wire, TC_APDU_result result,
                                            const TC_APDU_response* answer, uint16_t* sw);
TC_PIV_result tc_piv_verify_begin(TC_PIV_link* link, uint8_t reference, TC_bytes data,
                                  TC_buffer response, TC_PIV_reference_status* out,
                                  tc_piv_wire_command* wire, TC_APDU_exchange* exchange,
                                  TC_APDU_transmission* send);
TC_PIV_result tc_piv_verify_finish(TC_PIV_link* link, uint8_t reference, TC_buffer response,
                                   TC_PIV_reference_status* out, const tc_piv_wire_command* wire,
                                   TC_APDU_result result, const TC_APDU_response* answer,
                                   int submitted);
#endif

TC_PIV_result tc_piv_pin_check(TC_PIV_link* link, uint8_t reference, TC_bytes pin,
                               unsigned minimum_retries, TC_PIV_reference_status* out);
TC_PIV_result tc_piv_pin_retry_check(const TC_PIV_reference_status* status, unsigned minimum);
/* The caller checked the digits and provides TC_PIV_VERIFY_PIN_BYTES. */
void tc_piv_pin_pad(TC_bytes digits, uint8_t* padded);

/* Installed by piv_sm_apdu.c so plain links carry no secure messaging code. */
struct tc_piv_link_security {
  TC_PIV_result (*protect)(TC_PIV_link* link, const TC_APDU_command* command, TC_buffer response,
                           TC_APDU_command* wire);
  void (*unbind)(TC_PIV_link* link);
  TC_PIV_result (*unprotect)(TC_PIV_link* link, const TC_APDU_command* wire, TC_buffer response,
                             TC_APDU_result result, TC_APDU_response* answer);
};

#if TC_APDU_ENABLE_CHANNEL
TC_PIV_result tc_piv_link_exchange_begin(TC_PIV_link* link, TC_PIV_command kind,
                                         const TC_APDU_command* command, TC_buffer response,
                                         tc_piv_wire_command* wire, TC_APDU_exchange* exchange,
                                         TC_APDU_transmission* send);
#endif

TC_PIV_result tc_piv_link_exchange_complete(TC_PIV_link* link, const tc_piv_wire_command* wire,
                                            TC_buffer response, TC_APDU_result result,
                                            TC_APDU_response* answer);

/* Prefix for application PIV or TWIC, NULL for another value. */
const uint8_t* tc_piv_aid_prefix(TC_PIV_application_id application);

/* 1 when link holds an initialized channel. */
int tc_piv_link_ready(const TC_PIV_link* link);
/* 1 when length bytes at data are disjoint from *link, its command scratch,
 * which the channel wipes after every transmit, and a bound secure messaging
 * session, workspace and scratch. */
int tc_piv_link_disjoint(const TC_PIV_link* link, const void* data, size_t length);
/* 1 when response can receive an answer for link and out: data present, at
 * least SW1 SW2, disjoint from *link, its command scratch and out_length bytes
 * at out. */
int tc_piv_response_valid(const TC_PIV_link* link, TC_buffer response, const void* out,
                          size_t out_length);

/* Send command for the command kind and collect the answer in response.
 * Records the kind, and the final SW as the link status on TC_PIV_OK. Every
 * other result sets the link status to 0, except a secure messaging error
 * status, and wipes response. TC_PIV_OK means the card answered with any
 * status. TC_PIV_ERROR also ends a bound session. On a secured link GET DATA, VERIFY and GENERAL AUTHENTICATE go
 * through the installed security operations, and the answer is the decrypted
 * inner response. A link that lost its session refuses them. The callers
 * checked their arguments. */
TC_PIV_result tc_piv_link_transceive(TC_PIV_link* link, TC_PIV_command kind,
                                     const TC_APDU_command* command, TC_buffer response,
                                     TC_APDU_response* out);

/* Clear a bound secure messaging session and leave the link unsecured. */
void tc_piv_link_unbind(TC_PIV_link* link);
/* End a bound session after a secure messaging or transport failure: unbind,
 * clear the VCI and PIN status and set sm_lost, so protected commands are
 * refused until TC_PIV_link_unsecure (Part 2 4.3, footnote 25). */
void tc_piv_link_session_lost(TC_PIV_link* link);
#if TC_ENABLE_PIV_SM_APDU
/* End a scoped binding and forget PIN verification recorded in that scope. */
void tc_piv_link_unsecure_scoped(TC_PIV_link* link);
#endif

/* 1 when digits holds minimum to 8 ASCII digits 30 to 39 (SP 800-73-5 Part 2
 * 2.4.3). */
int tc_piv_digits_valid(TC_bytes digits, size_t minimum);
/* Send VERIFY P1 00 for reference with digits padded with FF to 8 bytes
 * (Part 2 2.4.3, 3.2.1). The padded copy lives in a stack array that is
 * wiped. The caller checked digits with tc_piv_digits_valid and the
 * reference rules. On TC_PIV_OK *sw holds the card status, and VERIFY
 * answers with data are INVALID. */
TC_PIV_result tc_piv_verify_submit(TC_PIV_link* link, uint8_t reference, TC_bytes digits,
                                   uint16_t* sw);

/* The APDU and PIV results share their first six values and meanings. */
TC_PIV_result tc_piv_channel_result(TC_APDU_result result);

/* End a command that failed after transmit: wipe response, set the link
 * status to status and return result. */
TC_PIV_result tc_piv_link_fail(TC_PIV_link* link, TC_buffer response, uint16_t status,
                               TC_PIV_result result);
#endif
