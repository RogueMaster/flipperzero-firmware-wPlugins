/**
 * Sub-GHz side of the app: behaves like the buttons of a real remote, and can listen
 * for one to learn its kind and address.
 */
#pragma once

#include "minka_protocol.h"

typedef struct MinkaRadio MinkaRadio;

MinkaRadio* minka_radio_alloc(void);

/** Finishes any transmission or reception in progress first. */
void minka_radio_free(MinkaRadio* radio);

/**
 * Press a button: the command repeats in the background until minka_radio_release().
 * Returns false if the firmware does not allow transmitting on the remote's frequency.
 */
bool minka_radio_press(MinkaRadio* radio, MinkaRemote remote, uint8_t address, MinkaButton button);

/**
 * Release the button. Returns immediately; the frame in progress, the minimum press
 * length and the release frames are completed in the background.
 */
void minka_radio_release(MinkaRadio* radio);

/** Listen for the fan off button of either kind of remote. */
void minka_radio_listen_start(MinkaRadio* radio);

/** Returns true once a remote has been heard, and stores what it is. */
bool minka_radio_listen_result(MinkaRadio* radio, MinkaRemote* remote, uint8_t* address);

void minka_radio_listen_stop(MinkaRadio* radio);
