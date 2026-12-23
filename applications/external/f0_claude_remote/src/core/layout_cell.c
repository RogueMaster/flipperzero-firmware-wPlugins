#include "layout_cell.h"

bool layout_cell_assigned(const LayoutCell* cell) {
    return cell->action != ActionNone || cell->label.mark != LayoutMarkNone ||
           cell->label.text != NULL;
}
