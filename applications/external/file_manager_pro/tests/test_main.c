/* Host test runner for File Manager Pro.
 * Usage: fmp_tests [--only util|persistence|scan|ops|ui|robust] [--screens <dir>]
 * Requires FMP_TEST_ROOT to point at a throwaway directory. */
#include "test_common.h"

#include <stdlib.h>
#include <string.h>

int main(int argc, char** argv) {
    const char* root = getenv("FMP_TEST_ROOT");
    if(!root || !*root) {
        fprintf(stderr, "FMP_TEST_ROOT is not set; run tests/run_tests.sh instead.\n");
        return 2;
    }
    fake_storage_init(root);
    char host_ext[1024];
    if(!fake_host_path("/ext", host_ext, sizeof(host_ext))) {
        fprintf(stderr, "FMP_TEST_ROOT is invalid.\n");
        return 2;
    }

    const char* only = NULL;
    const char* screens_dir = NULL;
    for(int i = 1; i < argc; i++) {
        if(strcmp(argv[i], "--only") == 0 && i + 1 < argc)
            only = argv[++i];
        else if(strcmp(argv[i], "--screens") == 0 && i + 1 < argc)
            screens_dir = argv[++i];
    }

    if(screens_dir) {
        t_wipe_all();
        screenshots_capture(screens_dir);
        return 0;
    }

    struct {
        const char* name;
        void (*fn)(void);
    } groups[] = {
        {"util", run_tests_util},
        {"persistence", run_tests_util}, /* persistence tests live in the util group */
        {"scan", run_tests_scan},
        {"ops", run_tests_ops},
        {"ui", run_tests_ui},
        {"robust", run_tests_robustness},
        {"share", run_tests_share},
        {"audit", run_tests_audit},
    };
    bool ran_util = false;
    for(size_t i = 0; i < sizeof(groups) / sizeof(groups[0]); i++) {
        if(only && strcmp(only, groups[i].name) != 0) continue;
        if(groups[i].fn == run_tests_util) {
            if(ran_util) continue;
            ran_util = true;
        }
        groups[i].fn();
    }

    printf("\n%d checks, %d failure(s)\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
