#pragma once

#include <gui/canvas.h>
#include <stddef.h>

size_t boar_book_move(size_t page, bool forward);
void boar_book_draw(Canvas* canvas, size_t page);
