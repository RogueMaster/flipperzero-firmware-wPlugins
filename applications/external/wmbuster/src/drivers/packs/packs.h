#pragma once
/* The driver packs: which there are and which one a manufacturer is in. No
 * furi includes, so it builds in the host tests; app/driver_packs.c loads
 * them. */

#include <stdint.h>

/* One .fal each, `wmbuster_<name>.fal`. A new one needs: a line here, its codes
 * in route.c, a file like pack_misc.c, and an entry in application.fam. */
typedef enum {
    WmbusPackMisc = 0, /* every code route.c does not list, unknown ones too */
    WmbusPackTechem,
    WmbusPackQundis,
    WmbusPackDiehl,
    WmbusPackApator,
    WmbusPackKamstrup,
    WmbusPackBmeters,
    WmbusPack_Count,
} WmbusPackId;

/* The pack to ask about a meter of manufacturer `manuf` (the M field). */
WmbusPackId wmbus_pack_of(uint16_t manuf);

/* The name in its file name, e.g. "techem". */
const char* wmbus_pack_name(WmbusPackId id);
