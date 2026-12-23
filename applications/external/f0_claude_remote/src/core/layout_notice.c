#include "layout_notice.h"

bool layout_notice_names_file(const LayoutNotice* notice) {
    return notice->file[0] != '\0';
}
