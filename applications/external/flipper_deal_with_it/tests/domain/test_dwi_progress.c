#include "include/domain/dwi_progress.h"

#include <assert.h>
#include <stdio.h>

static void test_software_needs_about_15_presses(void) {
    DwiProgress g;
    dwi_progress_start(&g, DwiSourceSoftware, 0);
    for(int i = 1; i <= 14; i++) {
        assert(dwi_progress_event(&g, (uint32_t)i * 200));
    }
    assert(g.permille < 1000);
    assert(dwi_progress_event(&g, 15 * 200));
    assert(g.permille == 1000);
}

static void test_event_rate_is_capped(void) {
    DwiProgress one, ten;
    dwi_progress_start(&one, DwiSourceSoftware, 0);
    dwi_progress_start(&ten, DwiSourceSoftware, 0);
    assert(dwi_progress_event(&one, 1000));
    assert(dwi_progress_event(&ten, 1000));
    for(int i = 0; i < 9; i++) {
        assert(!dwi_progress_event(&ten, 1000));
    }
    assert(!dwi_progress_event(&ten, 1079));
    assert(ten.permille == one.permille);
    assert(dwi_progress_event(&ten, 1080));
}

static void test_sources_have_different_steps(void) {
    DwiProgress s, i, g;
    dwi_progress_start(&s, DwiSourceSoftware, 0);
    dwi_progress_start(&i, DwiSourceInfrared, 0);
    dwi_progress_start(&g, DwiSourceSubGhz, 0);
    dwi_progress_event(&s, 100);
    dwi_progress_event(&i, 100);
    dwi_progress_event(&g, 100);
    assert(s.permille == 67);
    assert(i.permille == 200);
    assert(g.permille == 50);
}

static void test_no_events_no_progress(void) {
    for(int src = DwiSourceSoftware; src <= DwiSourceSubGhz; src++) {
        DwiProgress g;
        dwi_progress_start(&g, (DwiSource)src, 1000);
        assert(g.permille == 0);
        assert(g.last_event_ms == 1000);
        assert(dwi_progress_piece(&g, 0) == 0);
    }
}

static void test_piece_thirds(void) {
    DwiProgress g;
    dwi_progress_start(&g, DwiSourceSoftware, 0);
    g.permille = 500;
    assert(dwi_progress_piece(&g, 0) == 1000);
    assert(dwi_progress_piece(&g, 1) == 500);
    assert(dwi_progress_piece(&g, 2) == 0);
    g.permille = 1000;
    assert(dwi_progress_piece(&g, 2) == 1000);
    g.permille = 0;
    assert(dwi_progress_piece(&g, 0) == 0);
}

int main(void) {
    test_software_needs_about_15_presses();
    test_event_rate_is_capped();
    test_sources_have_different_steps();
    test_no_events_no_progress();
    test_piece_thirds();
    puts("test_dwi_progress: ok");
    return 0;
}
