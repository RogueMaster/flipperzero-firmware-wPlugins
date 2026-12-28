/* Host-test shim for <toolbox/version.h>. */
#pragma once
#include <stddef.h>
typedef struct Version {
    const char* git_hash;
    const char* git_branch;
    const char* build_date;
    const char* version;
    const char* target;
} Version;
const Version* version_get(void);
