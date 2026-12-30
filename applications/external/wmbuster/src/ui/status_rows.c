#include "status_rows.h"

#include <stdio.h>

size_t status_rows(
    const WmbusDriverApi* drivers,
    const WmbusDriverAddr* drv,
    const WmbusLinkFrame* link,
    DetailRow* rows) {
    const uint8_t status = link->tpl_status;
    uint8_t parts[WMBUS_TPL_STATUS_PARTS];
    size_t count = wmbus_tpl_status_parts(status, parts);
    size_t n = 0;
    for(size_t i = 0; i < count; i++) {
        DetailRow* r = &rows[n];
        const char* label = NULL;
        if(drivers) {
            const WmbusStatusFlag flag = {status, parts[i], link->ci == 0x7A && !link->is_ell};
            label = drivers->status(
                drv->manuf, drv->version, drv->medium, &flag, r->value, sizeof(r->value));
        }
        if(label && !*label) { /* no meaning: "OK" when it is the only one */
            if(n || i + 1 < count) continue;
            label = NULL;
            parts[i] = 0;
        }
        snprintf(r->label, sizeof(r->label), "%s", label ? label : "Status");
        if(!label) wmbus_tpl_status_str(parts[i], r->value, sizeof(r->value));
        n++;
    }
    return n;
}
