#ifndef DESFIRE_H
#define DESFIRE_H

#include "../metroflip_i.h"
#include <lib/nfc/protocols/mf_desfire/mf_desfire.h>

const char* desfire_type(const MfDesfireData* data);
bool is_desfire_locked(const char* card_name);

/* The firmware can not read files with records: it asks for as many records as one of them has
 * bytes, and the cards refuse that. Metroflip reads them afterwards.
 *
 * This is true if nothing but such a file is missing, although the firmware says that the card could
 * not be read. It says so if the last file has records */
bool desfire_only_records_missing(const MfDesfireData* data);
#endif // DESFIRE_H
