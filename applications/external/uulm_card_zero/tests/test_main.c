#include "test_framework.h"
#include "test_suites.h"

int test_failures = 0;

int main(void) {
    desfire_test_suite();
    campus_card_test_suite();
    card_format_test_suite();

    if(test_failures > 0) {
        printf("\n%d assertion(s) failed\n", test_failures);
        return 1;
    }
    printf("\nAll tests passed\n");
    return 0;
}
