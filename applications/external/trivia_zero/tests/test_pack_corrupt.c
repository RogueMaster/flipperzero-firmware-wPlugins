#include "include/infrastructure/pack_reader.h"
#include <assert.h>

int main(void) {
    Question q;

    assert(pack_open(LangEn) == true);
    assert(pack_count() == 2u);
    assert(pack_get_by_id(0u, &q) == false);

    assert(pack_open(LangEs) == false);
    assert(pack_count() == 0u);
    assert(pack_get_by_id(0u, &q) == false);

    return 0;
}
