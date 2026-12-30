#pragma once
/* The loaded driver pack (drivers/packs/packs.h). The drivers are not part of
 * the app: a pack is read from the SD card when a meter's page opens or an
 * export starts, and freed right after. At most one is in memory. GUI thread
 * only; not under app->lock, as loading takes about 75 ms. */

#include "../drivers/engine/driver.h"

typedef enum {
    DriverPackOk = 0,
    DriverPackNoMemory, /* the heap is too short; nothing was tried */
    DriverPackMissing, /* no such file, or not one of this app version */
} DriverPackResult;

/* Load the pack for manufacturer `manuf` in the place of the one that is there;
 * does nothing when that is the one. */
DriverPackResult driver_packs_open(uint16_t manuf);

/* The drivers in memory, NULL when there are none. What they return may point
 * into the pack: don't use it after the next open or close. */
const WmbusDriverApi* driver_packs_api(void);

/* Free it; nothing happens when there is none. */
void driver_packs_close(void);

/* Heap that opening one would still take, 0 while one is open. Any thread. */
size_t driver_packs_pending_heap(void);
