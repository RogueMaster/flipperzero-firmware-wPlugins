#include "usb_callback_guard.h"
#include <furi.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if(!(condition)) {                                                                         \
            fprintf(stderr, "line %d: %s\n", __LINE__, #condition);                                \
            exit(1);                                                                               \
        }                                                                                          \
    } while(0)

typedef struct {
    unsigned identity;
} Context;
static CdcCallbacks* installed;
static void* installed_context;
static unsigned irq_depth, inject_at, delivered, synchronous;
static bool pending;

/* The 1.5.1 CLI restores the interface that was active before it started. */
struct FuriHalUsbInterface {
    unsigned id;
};
struct CliVcp {
    bool enabled;
    FuriHalUsbInterface* previous;
};
FuriHalUsbInterface usb_cdc_single;
static FuriHalUsbInterface* current;
static bool locked, refuse;
static unsigned changes, locks;

FuriHalUsbInterface* furi_hal_usb_get_config(void) { return current; }
bool furi_hal_usb_is_locked(void) { return locked; }
void furi_hal_usb_lock(void) {
    CHECK(!locked && !irq_depth);
    locked = true;
    ++locks;
}
void furi_hal_usb_unlock(void) {
    CHECK(locked && !irq_depth);
    locked = false;
}
bool furi_hal_usb_set_config(FuriHalUsbInterface* mode, void* context) {
    CHECK(!context && !irq_depth);
    if(locked || refuse)
        return false;
    if(current != mode)
        ++changes;
    current = mode;
    return true;
}
void cli_vcp_disable(CliVcp* cli) {
    CHECK(cli->enabled && !irq_depth);
    cli->enabled = false;
    furi_hal_usb_set_config(cli->previous, NULL);
}
void cli_vcp_enable(CliVcp* cli) {
    CHECK(!cli->enabled && !locked && !irq_depth);
    cli->enabled = true;
    cli->previous = current;
    furi_hal_usb_set_config(&usb_cdc_single, NULL);
}
static void usb_handoff(void) {
    CliVcp cli = {.enabled = true};
    FuriHalUsbInterface other = {1};
    FuriHalUsbInterface* saved = NULL;
    current = &usb_cdc_single;
    locked = true;
    CHECK(!fw_usb_acquire(&cli, &saved));
    CHECK(locked && cli.enabled && locks == 0);
    locked = false;
    for(unsigned i = 0; i < 3; ++i) {
        CHECK(fw_usb_acquire(&cli, &saved));
        CHECK(!locked && !cli.enabled && saved == &usb_cdc_single && current == saved);
        fw_usb_release(&cli, saved);
        CHECK(cli.enabled && !locked && !changes && current == &usb_cdc_single);
    }
    CHECK(locks == 3);
    current = cli.previous = &other;
    CHECK(fw_usb_acquire(&cli, &saved));
    CHECK(saved == &other && current == &usb_cdc_single && !cli.enabled);
    fw_usb_release(&cli, saved);
    CHECK(cli.enabled && cli.previous == &other && locks == 3);
    current = &other;
    refuse = true;
    CHECK(!fw_usb_acquire(&cli, &saved));
    CHECK(cli.enabled && !locked && current == &other && locks == 3);
    refuse = false;
    puts("PASS: cold and warm CDC handoff, locked mode and failed setup recovery");
}

static void check_context(void* context, unsigned identity) {
    CHECK(context && ((Context*)context)->identity == identity);
}
static void tx_a(void* context) {
    check_context(context, 1);
    ++delivered;
}
static void tx_b(void* context) {
    check_context(context, 2);
    ++delivered;
}
static void state_a(void* context, CdcState state) {
    (void)state;
    check_context(context, 1);
    ++synchronous;
}
static void state_b(void* context, CdcState state) {
    (void)state;
    check_context(context, 2);
    ++synchronous;
}
static CdcCallbacks callbacks_a = {.tx_ep_callback = tx_a, .state_callback = state_a};
static CdcCallbacks callbacks_b = {.tx_ep_callback = tx_b, .state_callback = state_b};

static void dispatch(void) {
    if(!irq_depth && pending) {
        pending = false;
        if(installed && installed->tx_ep_callback)
            installed->tx_ep_callback(installed_context);
    }
}
unsigned test_critical_enter(void) { return irq_depth++; }
void test_critical_exit(unsigned previous) {
    CHECK(irq_depth == previous + 1);
    irq_depth = previous;
    dispatch();
}
static void interrupt(unsigned point) {
    if(point == inject_at) {
        pending = true;
        dispatch();
    }
}
void furi_hal_cdc_set_callbacks(uint8_t interface, CdcCallbacks* callbacks, void* context) {
    CHECK(interface == 0);
    /* SDK 1.5.1 stores these pointers separately, without a critical section,
     * and invokes state callbacks synchronously during handover. */
    interrupt(0);
    if(installed && installed->state_callback)
        installed->state_callback(installed_context, CdcStateDisconnected);
    installed = callbacks;
    interrupt(1);
    installed_context = context;
    interrupt(2);
    if(installed && installed->state_callback)
        installed->state_callback(installed_context, CdcStateConnected);
    interrupt(3);
}
int main(void) {
    usb_handoff();
    for(unsigned cycle = 0; cycle < 10000; ++cycle) {
        Context* a = malloc(sizeof(*a));
        Context* b = malloc(sizeof(*b));
        CHECK(a && b);
        a->identity = 1;
        b->identity = 2;
        inject_at = cycle % 4;
        unsigned before = delivered;
        fw_usb_callbacks_set(&callbacks_a, a);
        fw_usb_callbacks_set(&callbacks_b, b);
        free(a);
        unsigned previous = test_critical_enter();
        fw_usb_callbacks_set(&callbacks_b, b);
        CHECK(irq_depth == previous + 1); /* Preserve a caller's existing mask. */
        test_critical_exit(previous);
        fw_usb_callbacks_set(NULL, NULL);
        free(b);
        CHECK(!irq_depth && !installed && !installed_context);
        CHECK(delivered > before);
        pending = true;
        dispatch(); /* No callback may use the freed context. */
    }
    CHECK(synchronous == 60000);
    puts("PASS: 10,000 USB callback handovers with injected interrupts and teardown");
    return 0;
}
