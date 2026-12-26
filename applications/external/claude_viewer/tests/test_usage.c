/* cc -fsanitize=address,undefined tests/test_usage.c usage.c -o /tmp/t &&
 * /tmp/t */
#include "../usage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    Usage u = {0};
    const char* good =
        "plan max\nupdated 1000\nspent 7.00 EUR\nlimit 5-hour 81 5000\nlimit Week 250 0\nend\n";
    assert(usage_parse(&u, good) && u.count == 2 && u.updated == 1000);
    assert(!strcmp(u.spent, "7.00 EUR"));
    assert(!strcmp(u.plan, "max") && !strcmp(u.limit[0].name, "5-hour"));
    assert(u.limit[1].percent == 100 && u.limit[1].resets == 0);
    assert(usage_percent(&u.limit[0], 4999) == 81 && usage_percent(&u.limit[0], 5000) == 0);
    assert(usage_percent(&u.limit[1], 9999) == 100);

    /* Cut off anywhere, the file is refused and the old numbers stay. */
    for(size_t n = 0; n < strlen(good); n++) {
        char cut[100] = {0};
        memcpy(cut, good, n);
        assert(!usage_parse(&u, cut) && u.count == 2);
    }
    assert(!usage_parse(&u, "limit waytoolongname 1 2\nend\n"));
    assert(!usage_parse(&u, "limit Week x 2\nend\n"));
    assert(!usage_parse(&u, "plan max\nend\n"));

    char t[16];
    const struct {
        uint32_t s;
        const char* text;
    } times[] = {{59, "<1m"}, {60, "1m"}, {16200, "4h 30m"}, {6 * 86400 + 21 * 3600, "6d 21h"}};
    for(int i = 0; i < 4; i++) {
        usage_format_time(t, sizeof(t), times[i].s);
        assert(!strcmp(t, times[i].text));
    }
    puts("ok");
}
