#pragma once

#include "scout_xtx.h"

#include <nfc/nfc.h>
#include <nfc/nfc_listener.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The app's own MIFARE Classic emulation, run on the firmware's ISO 14443-3A listener. Unlike
 *  the firmware's, it takes over an AUTH whose nT was sent outside it (scout_xtx). Calls outside
 *  scout_mfc_run never transmit. */
typedef struct ScoutMfc ScoutMfc;

/** Copies data. */
ScoutMfc* scout_mfc_alloc(const MfClassicData* data);

void scout_mfc_free(ScoutMfc* mfc);

/** The ISO 14443-3A listener's callback, context = ScoutMfc. */
NfcCommand scout_mfc_run(NfcGenericEvent event, void* context);

/** NFC worker: the nonce the next plain AUTH gets, drawn ahead so it can be encoded early. */
const MfClassicNt* scout_mfc_peek_nt(const ScoutMfc* mfc);

/** NFC worker: the frame right after a select, taken by scout_xtx_run, which the chip never got.
 *  A plain AUTH answered with scout_mfc_peek_nt's nonce goes on as if sent here, so the reader's
 *  {nR}{aR} comes here next.
 *  @return what nfc.c would do with the chip for this listener: NfcCommandHalt (sleep),
 *  NfcCommandSleep (idle) or NfcCommandContinue. */
NfcCommand scout_mfc_take(ScoutMfc* mfc, const ScoutXtxResult* res);

#ifdef __cplusplus
}
#endif
