#pragma once

#include <flipper_application/elf/elf_api_interface.h>

#ifdef __cplusplus
extern "C" {
#endif

// What the plugins can use of the app itself, next to the firmware's API.
extern const ElfApiInterface* const nfc_magic_api_interface;

#ifdef __cplusplus
}
#endif
