#include "../calypso_util.h"
#include "../cards/intercode.h"
#include "navigo_i.h"
#include <datetime.h>
#include <stdbool.h>
#include <furi.h>
#include <storage/storage.h>
#include <toolbox/stream/stream.h>
#include <toolbox/stream/buffered_file_stream.h>

#ifndef NAVIGO_H
#define NAVIGO_H

typedef enum {
    NAVIGO_PROVIDER_SNCF = 2,
    NAVIGO_PROVIDER_RATP = 3,
    NAVIGO_PROVIDER_IDFM = 4,
    NAVIGO_PROVIDER_ORA = 8,
    NAVIGO_PROVIDER_VEOLIA_CSO = 115,
    NAVIGO_PROVIDER_VEOLIA_RBUS = 116,
    NAVIGO_PROVIDER_PHEBUS = 156,
    NAVIGO_PROVIDER_RATP_VEOLIA_NANTERRE = 175
} NAVIGO_SERVICE_PROVIDER;

#endif // NAVIGO_H
