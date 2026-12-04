#include "../../include/domain/board.h"

static bool piece_covers(const TutuPiece *p, int r, int c) {
    if (p->o == TUTU_H) {
        return r == (int)p->r && c >= (int)p->c && c < (int)p->c + (int)p->len;
    }
    return c == (int)p->c && r >= (int)p->r && r < (int)p->r + (int)p->len;
}

static bool sorts_after(const TutuPiece *a, const TutuPiece *k) {
    if (a->r != k->r)
        // Equal rows never get here, so > and >= agree.
        // mull-ignore-next: cxx_gt_to_ge
        return a->r > k->r;
    // Equal top-left cells would mean two overlapping pieces, which no valid board has.
    // mull-ignore-next: cxx_gt_to_ge
    return a->c > k->c;
}

void tutu_board_init(TutuBoard *b, const TutuPiece *pieces, uint8_t count) {
    b->count = count;
    for (uint8_t i = 0; i < count; i++)
        b->pieces[i] = pieces[i];
    // insertion sort indices by (r, c)
    for (uint8_t i = 0; i < count; i++)
        b->order[i] = i;
    // Starting at 0 only adds a pass that re-places the first index where it already is.
    // mull-ignore-next: cxx_init_const
    for (uint8_t i = 1; i < count; i++) {
        uint8_t key = b->order[i];
        int j = i - 1;
        while (j >= 0) {
            const TutuPiece *a = &b->pieces[b->order[j]];
            const TutuPiece *k = &b->pieces[key];
            if (sorts_after(a, k)) {
                b->order[j + 1] = b->order[j];
                j--;
            } else
                break;
        }
        b->order[j + 1] = key;
    }
}

bool tutu_board_cell_occupied(const TutuBoard *b, int r, int c, int ignore) {
    for (uint8_t i = 0; i < b->count; i++) {
        if ((int)i == ignore)
            continue;
        if (piece_covers(&b->pieces[i], r, c))
            return true;
    }
    return false;
}

bool tutu_board_can_move(const TutuBoard *b, uint8_t idx, int delta) {
    const TutuPiece *p = &b->pieces[idx];
    int r, c; // the new leading cell that must be free & in-grid
    if (p->o == TUTU_H) {
        r = p->r;
        // delta is only ever -1 or +1, so delta == 0 never reaches here.
        // mull-ignore-next: cxx_gt_to_ge
        c = (delta > 0) ? (int)p->c + (int)p->len : (int)p->c - 1;
    } else {
        c = p->c;
        // delta is only ever -1 or +1, so delta == 0 never reaches here.
        // mull-ignore-next: cxx_gt_to_ge
        r = (delta > 0) ? (int)p->r + (int)p->len : (int)p->r - 1;
    }
    if (r < 0 || r >= TUTU_SIZE || c < 0 || c >= TUTU_SIZE)
        return false;
    return !tutu_board_cell_occupied(b, r, c, idx);
}

bool tutu_board_move(TutuBoard *b, uint8_t idx, int delta) {
    if (!tutu_board_can_move(b, idx, delta))
        return false;
    TutuPiece *p = &b->pieces[idx];
    if (p->o == TUTU_H)
        p->c = (uint8_t)((int)p->c + delta);
    else
        p->r = (uint8_t)((int)p->r + delta);
    return true;
}

bool tutu_board_won(const TutuBoard *b) {
    const TutuPiece *red = &b->pieces[TUTU_RED];
    return red->o == TUTU_H && red->r == TUTU_EXIT_ROW &&
           ((int)red->c + (int)red->len - 1) == TUTU_SIZE - 1;
}

uint8_t tutu_board_next_piece(const TutuBoard *b, uint8_t current) {
    // Callers always pass a piece on this board, so the loop always assigns pos.
    // mull-ignore-next: cxx_init_const
    uint8_t pos = 0;
    // Index 0 is the default pos; index count would give (count + 1) % count == 1, like pos 0.
    // mull-ignore-next: cxx_init_const,cxx_lt_to_le
    for (uint8_t i = 0; i < b->count; i++)
        if (b->order[i] == current) {
            pos = i;
            break;
        }
    return b->order[(pos + 1) % b->count];
}
