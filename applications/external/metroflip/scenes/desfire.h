#ifndef DESFIRE_H
#define DESFIRE_H

#include "../metroflip_i.h"
#include <lib/nfc/protocols/mf_desfire/mf_desfire.h>

const char* desfire_type(const MfDesfireData* data);
bool is_desfire_locked(const char* card_name);

/* Has the firmware read the whole card? It goes from one file to the next whatever happens, and only
 * tells the last error.
 *
 * It can not read files with records: it asks for as many records as one of them has bytes, and the
 * cards refuse that. Metroflip reads them afterwards, so they do not count here */
bool desfire_is_complete(const MfDesfireData* data, MfDesfireError error);

// How much was read, to compare two attempts. The firmware compares only the first bytes of the lists
uint32_t desfire_size(const MfDesfireData* data);

// Leaves out the applications of which only the list of the files was read. They would crash the app
void desfire_remove_unfinished(MfDesfireData* data);
#endif // DESFIRE_H
