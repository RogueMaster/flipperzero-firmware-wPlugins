#pragma once

/* application.fam repeats these numbers; build/test scripts verify they match. */
#define FW_VERSION_MAJOR     0
#define FW_VERSION_MINOR     35
#define FW_STRINGIFY_(value) #value
#define FW_STRINGIFY(value)  FW_STRINGIFY_(value)
#define FW_VERSION           FW_STRINGIFY(FW_VERSION_MAJOR) "." FW_STRINGIFY(FW_VERSION_MINOR)
