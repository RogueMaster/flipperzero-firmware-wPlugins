/* The body of a driver pack: its part of registry_list.h and the entry point
 * of the .fal. A pack's own file defines PACK_<NAME>(d) as `d` for itself, then
 * includes this. The pack has the engine and the OMS walker in it too, so it
 * needs nothing from the app. */

#include "../engine/driver.h"

#include <flipper_application/flipper_application.h>

/* The other packs' drivers are left out. */
#ifndef PACK_MISC
#define PACK_MISC(d)
#endif
#ifndef PACK_TECHEM
#define PACK_TECHEM(d)
#endif
#ifndef PACK_QUNDIS
#define PACK_QUNDIS(d)
#endif
#ifndef PACK_DIEHL
#define PACK_DIEHL(d)
#endif
#ifndef PACK_APATOR
#define PACK_APATOR(d)
#endif
#ifndef PACK_KAMSTRUP
#define PACK_KAMSTRUP(d)
#endif
#ifndef PACK_BMETERS
#define PACK_BMETERS(d)
#endif

#define DRV(p, d)     PACK_##p(extern const WmbusDriver d;)
#define DRV2(p, q, d) PACK_##p(extern const WmbusDriver d;) PACK_##q(extern const WmbusDriver d;)
#include "registry_list.h"
#undef DRV
#undef DRV2

const WmbusDriver* const wmbus_engine_registry[] = {
/* A macro argument can't hold the comma itself. */
#define COMMA         ,
#define DRV(p, d)     PACK_##p(&d COMMA)
#define DRV2(p, q, d) PACK_##p(&d COMMA) PACK_##q(&d COMMA)
#include "registry_list.h"
#undef DRV
#undef DRV2
};

const size_t wmbus_engine_registry_len =
    sizeof(wmbus_engine_registry) / sizeof(wmbus_engine_registry[0]);

static const FlipperAppPluginDescriptor k_descriptor = {
    .appid = WMBUS_DRIVER_API_APPID,
    .ep_api_version = WMBUS_DRIVER_API_VERSION,
    .entry_point = &wmbus_engine_api,
};

const FlipperAppPluginDescriptor* wmbus_pack_ep(void) {
    return &k_descriptor;
}
