/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* The plain page: a few lines of text and up to three buttons. Like the firmware's Widget, except that
 * the middle button is centred between the other two, so that a wide one doesn't run into it. */
#include <gui/view.h>

typedef struct PageView PageView;

/* pressed(key, ctx): InputKeyLeft, InputKeyOk or InputKeyRight, only for a button that's shown. */
PageView* page_view_alloc(void (*pressed)(InputKey key, void* ctx), void* ctx);
View* page_view_get_view(PageView* p);
void page_view_free(PageView* p);
/* The text is copied. Labels must be constants; NULL: no such button. */
void page_view_set(
    PageView* p,
    const char* text,
    const char* left,
    const char* ok,
    const char* right);
