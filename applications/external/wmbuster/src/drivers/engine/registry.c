/* Every driver of registry_list.h in one array. Only the host tests link it:
 * in the app each pack has its own part (packs/pack.h). */

#include "driver.h"

#define DRV(p, d)     extern const WmbusDriver d;
#define DRV2(p, q, d) extern const WmbusDriver d;
#include "../packs/registry_list.h"
#undef DRV
#undef DRV2

const WmbusDriver* const wmbus_engine_registry[] = {
#define DRV(p, d)     &d,
#define DRV2(p, q, d) &d,
#include "../packs/registry_list.h"
#undef DRV
#undef DRV2
};

const size_t wmbus_engine_registry_len =
    sizeof(wmbus_engine_registry) / sizeof(wmbus_engine_registry[0]);
