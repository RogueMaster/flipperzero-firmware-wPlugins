// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#include "gui/menu.h"

int32_t lenix_nfc_writer_app(void* argument) {
    (void)argument;
    return writer_menu();
}
