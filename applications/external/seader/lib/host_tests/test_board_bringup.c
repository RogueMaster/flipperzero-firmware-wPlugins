#include "munit.h"

#include "board_bringup_logic.h"
#include "board_identity.h"
#include "board_power_lifecycle.h"

#include <string.h>

/* Simulated boards, from the published design files and the bench notes:
   - Flippermeister: 5 V pin feeds the SAM bridge and the UHF module directly; PA4 is pulled
     to 3.3 V; PC3 reaches only the module's enable pin, through a switch or solder jumper.
   - SAMAdams: makes its own supply from 3.3 V, so its bridge idles the UART high at once.
   - NARD: fed from the 5 V pin, no PA4 strap; nothing to see until the rail is up.
   The simulation counts the two things the sequence must never do: drive PC3 low against a
   3.3 V strap, and hold the SAM lines on a bridge with no supply. */

typedef enum {
    BoardBare,
    BoardMeister,
    BoardSamAdams,
    BoardNard,
} BoardKind;

typedef enum {
    EnableOpen, /* jumper left open */
    EnableOnPc3, /* PC3 drives the module's enable pin */
    EnableStrapped, /* enable pin tied to 3.3 V, PC3 not connected to it */
    EnableAllBridged, /* all three pads joined: PC3 sits on 3.3 V */
} EnableWiring;

typedef struct {
    BoardKind kind;
    EnableWiring enable;
    bool usb;
    bool other_app_holds_5v;
    bool charger_mute; /* I2C read fails */
    bool charger_blind; /* answers, never reports boost */
    uint32_t boost_fault_after_ms; /* power service drops the request; 0 = never */
    uint32_t boost_start_ms; /* request to rail up */
    uint32_t decay_ms; /* rail off to ADC floor */

    uint32_t now;
    bool requested;
    uint32_t requested_at;
    uint32_t released_at;
    bool ever_released;
    SeaderBoardEnable enable_level;
    bool lines_attached;

    unsigned shorts; /* PC3 driven low into 3.3 V */
    unsigned backfeeds; /* SAM lines attached with the bridge unpowered */
    unsigned requests_on;
    unsigned requests_off;
    uint32_t lines_attached_at;
    uint32_t longest_off_ms;
    unsigned notes;
} World;

static bool boost_running(const World* world) {
    return !world->usb && world->requested &&
           world->now - world->requested_at >= world->boost_start_ms;
}

static bool rail_up(const World* world) {
    return world->usb || boost_running(world);
}

static bool bridge_powered(const World* world) {
    return world->kind == BoardSamAdams || rail_up(world);
}

static void world_check(World* world) {
    if(world->enable_level == SeaderBoardEnableLow &&
       (world->enable == EnableAllBridged))
        world->shorts++;
    if(world->lines_attached && world->kind != BoardBare && !bridge_powered(world))
        world->backfeeds++;
    if(world->boost_fault_after_ms && world->requested && !world->usb &&
       world->now - world->requested_at >= world->boost_fault_after_ms)
        world->requested = false;
}

static bool sim_read_strap(void* context, SeaderBoardPin pin) {
    World* world = context;
    munit_assert_false(world->lines_attached);
    switch(pin) {
    case SeaderBoardPinPa4:
        return world->kind == BoardMeister;
    case SeaderBoardPinPc0:
        return world->kind == BoardSamAdams || (world->kind == BoardNard && rail_up(world));
    case SeaderBoardPinPc1:
        return false;
    case SeaderBoardPinPc3:
    default:
        if(world->kind != BoardMeister) return false;
        if(world->enable == EnableAllBridged) return true;
        // A running module pulls its own enable pin up, and PC3 with it when they are joined.
        return world->enable == EnableOnPc3 && rail_up(world);
    }
}

static void sim_set_enable(void* context, SeaderBoardEnable level) {
    World* world = context;
    world->enable_level = level;
    world_check(world);
}

static void sim_set_sam_lines(void* context, bool attached) {
    World* world = context;
    world->lines_attached = attached;
    if(attached) world->lines_attached_at = world->now;
    world_check(world);
}

static void sim_request_5v(void* context, bool on) {
    World* world = context;
    if(on) {
        world->requests_on++;
        if(!world->requested) world->requested_at = world->now;
        if(world->ever_released && world->now - world->released_at > world->longest_off_ms)
            world->longest_off_ms = world->now - world->released_at;
    } else {
        world->requests_off++;
        world->released_at = world->now;
        world->ever_released = true;
    }
    world->requested = on;
    world_check(world);
}

static void sim_read_power(void* context, SeaderBoardPowerSample* sample) {
    World* world = context;
    memset(sample, 0, sizeof(*sample));
    sample->requested = world->requested;
    if(world->charger_mute) return;
    sample->valid = true;
    sample->external = world->usb;
    sample->boosting = boost_running(world) && !world->charger_blind;
    if(rail_up(world)) {
        sample->vbus_mv = 5000U;
    } else if(world->ever_released && world->now - world->released_at < world->decay_ms) {
        sample->vbus_mv = 3000U;
    }
}

static void sim_delay_ms(void* context, uint32_t ms) {
    World* world = context;
    while(ms--) {
        world->now++;
        world_check(world);
    }
}

static void sim_note(
    void* context,
    SeaderBoardBringupStep step,
    uint16_t detail,
    const SeaderBoardPowerSample* sample) {
    World* world = context;
    (void)step;
    (void)detail;
    munit_assert_not_null(sample);
    world->notes++;
}

static SeaderBoardBringupOps world_ops(World* world) {
    return (SeaderBoardBringupOps){
        .context = world,
        .read_strap = sim_read_strap,
        .set_enable = sim_set_enable,
        .set_sam_lines = sim_set_sam_lines,
        .request_5v = sim_request_5v,
        .read_power = sim_read_power,
        .delay_ms = sim_delay_ms,
        .note = sim_note,
    };
}

static World world_make(BoardKind kind, EnableWiring enable, bool usb) {
    World world = {
        .kind = kind,
        .enable = enable,
        .usb = usb,
        .boost_start_ms = 30U,
        .decay_ms = 400U,
    };
    world.requested = false;
    return world;
}

static bool run(World* world, bool recover, SeaderBoardBringupResult* result) {
    const SeaderBoardBringupOps ops = world_ops(world);
    const bool go = seader_board_bringup_run(&ops, recover, result);
    munit_assert_uint(world->shorts, ==, 0);
    munit_assert_uint(world->backfeeds, ==, 0);
    munit_assert_true(go == world->lines_attached);
    return go;
}

static MunitResult test_meister_on_battery(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    static const EnableWiring wirings[] = {
        EnableOpen, EnableOnPc3, EnableStrapped, EnableAllBridged};
    for(size_t i = 0; i < 4U; i++) {
        World world = world_make(BoardMeister, wirings[i], false);
        SeaderBoardBringupResult result = {0};
        munit_assert_true(run(&world, false, &result));
        munit_assert_uint(result.board_class, ==, SeaderBoardClassUhfCarrier);
        munit_assert_uint(result.rail, ==, SeaderBoardRailBoost);
        munit_assert_uint(result.status, ==, SeaderBoardStatusPowerReadyPendingValidation);
        munit_assert_true(result.owns_5v);
        munit_assert_true(world.requested);
        // The bridge is spoken to a settle time after the charger reports its boost, not
        // after the full wait kept for a charger that says nothing.
        munit_assert_uint(
            world.lines_attached_at, >=, world.boost_start_ms + SeaderBoardBringupBoostSettleMs);
        munit_assert_uint(world.lines_attached_at, <, SeaderBoardBringupColdSettleMs);
        // The module is held off through SAM detection wherever PC3 can do that safely.
        munit_assert_true(result.enable_low_allowed == (wirings[i] != EnableAllBridged));
        munit_assert_int(
            world.enable_level,
            ==,
            wirings[i] == EnableAllBridged ? SeaderBoardEnableRelease : SeaderBoardEnableLow);
        munit_assert_uint(world.notes, >=, 3);
    }
    return MUNIT_OK;
}

static MunitResult test_meister_on_usb(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    World world = world_make(BoardMeister, EnableOnPc3, true);
    SeaderBoardBringupResult result = {0};
    munit_assert_true(run(&world, false, &result));
    munit_assert_uint(result.board_class, ==, SeaderBoardClassUhfCarrier);
    munit_assert_uint(result.rail, ==, SeaderBoardRailUsb);
    // No second-long wait for a rail that was already up.
    munit_assert_uint(world.now, <=, 2U * SeaderBoardBringupWarmSettleMs);
    // The request is still made, so pulling the cable hands over to the boost converter.
    munit_assert_true(world.requested && result.owns_5v);
    // With the rail up a high PC3 may be the strap or the running module: never pulled low
    // on that evidence.
    munit_assert_false(result.enable_low_allowed);
    munit_assert_int(world.enable_level, ==, SeaderBoardEnableRelease);

    // The cable is pulled and the user retries: the boost holds the rail up, PC3 still reads
    // high, and nothing new is learned.
    world.usb = false;
    munit_assert_true(run(&world, false, &result));
    munit_assert_false(result.enable_low_allowed);
    return MUNIT_OK;
}

static MunitResult test_enable_pin_cleared_once_stays_cleared(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    // Battery start: rail down, PC3 low, so it is not the 3.3 V strap.
    World world = world_make(BoardMeister, EnableOnPc3, false);
    SeaderBoardBringupResult result = {0};
    munit_assert_true(run(&world, false, &result));
    munit_assert_true(result.enable_low_allowed);
    // Second run with the rail up: the module pulls PC3 high, which changes nothing.
    munit_assert_true(run(&world, false, &result));
    munit_assert_true(result.enable_low_allowed);
    munit_assert_int(world.enable_level, ==, SeaderBoardEnableLow);
    return MUNIT_OK;
}

static MunitResult test_samadams(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    // On battery its bridge already answers from 3.3 V: no 5 V is asked for.
    World world = world_make(BoardSamAdams, EnableOpen, false);
    SeaderBoardBringupResult result = {0};
    munit_assert_true(run(&world, false, &result));
    munit_assert_uint(result.board_class, ==, SeaderBoardClassSamOnly);
    munit_assert_uint(result.rail, ==, SeaderBoardRailBoard);
    munit_assert_uint(world.requests_on, ==, 0);
    munit_assert_false(result.owns_5v);
    munit_assert_uint(world.now, <=, 2U * SeaderBoardBringupWarmSettleMs);
    munit_assert_false(seader_board_bringup_can_cycle_rail(&result, false));

    // Its rail cannot be taken away: a recovery neither waits nor asks for 5 V.
    munit_assert_true(run(&world, true, &result));
    munit_assert_false(result.rail_cycled);
    munit_assert_uint(world.requests_on + world.requests_off, ==, 0);

    // With a cable in it looks like any 5 V board: the request is harmless and is made.
    world = world_make(BoardSamAdams, EnableOpen, true);
    result = (SeaderBoardBringupResult){0};
    munit_assert_true(run(&world, false, &result));
    munit_assert_uint(result.board_class, ==, SeaderBoardClassSamOnly);
    munit_assert_uint(result.rail, ==, SeaderBoardRailUsb);
    return MUNIT_OK;
}

static MunitResult test_nard_appears_once_powered(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    World world = world_make(BoardNard, EnableOpen, false);
    SeaderBoardBringupResult result = {0};
    munit_assert_true(run(&world, false, &result));
    munit_assert_uint(result.board_class, ==, SeaderBoardClassSamOnly);
    munit_assert_uint(result.rail, ==, SeaderBoardRailBoost);
    munit_assert_true(result.owns_5v);
    munit_assert_uint(
        world.lines_attached_at, >=, world.boost_start_ms + SeaderBoardBringupBoostSettleMs);
    return MUNIT_OK;
}

static MunitResult test_bare_flipper_still_asks_the_bridge(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    World world = world_make(BoardBare, EnableOpen, false);
    SeaderBoardBringupResult result = {0};
    munit_assert_true(run(&world, false, &result));
    munit_assert_uint(result.board_class, ==, SeaderBoardClassNone);
    munit_assert_uint(result.status, ==, SeaderBoardStatusPowerReadyPendingValidation);
    return MUNIT_OK;
}

static MunitResult test_boost_fault_is_a_board_fault(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    World world = world_make(BoardMeister, EnableOnPc3, false);
    world.boost_fault_after_ms = 300U;
    SeaderBoardBringupResult result = {0};
    munit_assert_false(run(&world, false, &result));
    munit_assert_uint(result.status, ==, SeaderBoardStatusFaultPreEnable);
    munit_assert_false(result.owns_5v);
    munit_assert_false(world.lines_attached);
    // Found when the power service gave up, not a second later.
    munit_assert_uint(world.now, <, SeaderBoardBringupColdSettleMs);
    return MUNIT_OK;
}

static MunitResult test_recover_takes_the_rail_away(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    World world = world_make(BoardMeister, EnableOnPc3, false);
    SeaderBoardBringupResult result = {0};
    munit_assert_true(run(&world, false, &result));
    munit_assert_true(seader_board_bringup_can_cycle_rail(&result, false));
    munit_assert_true(run(&world, true, &result));
    munit_assert_true(result.rail_cycled && result.owns_5v);
    munit_assert_uint(world.requests_off, ==, 1);
    munit_assert_uint(world.longest_off_ms, >=, SeaderBoardBringupOffFloorMs);
    munit_assert_uint(world.longest_off_ms, <, SeaderBoardBringupOffCeilingMs);
    munit_assert_uint(result.rail, ==, SeaderBoardRailBoost);

    // A rail that is slow to fall is waited for, up to the ceiling.
    world.decay_ms = 2200U;
    munit_assert_true(run(&world, true, &result));
    munit_assert_uint(world.longest_off_ms, >=, 2200U);
    world.decay_ms = 60000U;
    munit_assert_true(run(&world, true, &result));
    munit_assert_uint(world.longest_off_ms, ==, SeaderBoardBringupOffCeilingMs);
    return MUNIT_OK;
}

static MunitResult test_recover_cannot_drop_a_cable(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    World world = world_make(BoardMeister, EnableStrapped, true);
    SeaderBoardBringupResult result = {0};
    munit_assert_true(run(&world, false, &result));
    munit_assert_false(seader_board_bringup_can_cycle_rail(&result, true));
    const uint32_t before = world.now;
    munit_assert_true(run(&world, true, &result));
    munit_assert_false(result.rail_cycled);
    munit_assert_uint(world.requests_off, ==, 0);
    munit_assert_uint(world.now - before, <=, 2U * SeaderBoardBringupWarmSettleMs);
    return MUNIT_OK;
}

static MunitResult test_another_apps_5v_is_left_alone(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    World world = world_make(BoardNard, EnableOpen, false);
    world.requested = true; // "5V on GPIO" switched on before the app started
    world.now = 5000U;
    SeaderBoardBringupResult result = {0};
    munit_assert_true(run(&world, false, &result));
    munit_assert_false(result.owns_5v);
    munit_assert_uint(result.rail, ==, SeaderBoardRailBoost);
    munit_assert_true(run(&world, true, &result));
    munit_assert_false(result.rail_cycled);
    munit_assert_uint(world.requests_off, ==, 0);
    return MUNIT_OK;
}

static MunitResult test_charger_that_cannot_be_read(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    // No answer on I2C: the timing alone is used and the bridge is asked.
    World world = world_make(BoardMeister, EnableOnPc3, false);
    world.charger_mute = true;
    SeaderBoardBringupResult result = {0};
    munit_assert_true(run(&world, false, &result));
    munit_assert_uint(result.rail, ==, SeaderBoardRailBoost);
    munit_assert_uint(result.status, ==, SeaderBoardStatusPowerReadyPendingValidation);
    munit_assert_uint(world.lines_attached_at, >=, SeaderBoardBringupColdSettleMs);
    // A SAM-only board is not taken for self-powered on a guess.
    world = world_make(BoardSamAdams, EnableOpen, false);
    world.charger_mute = true;
    result = (SeaderBoardBringupResult){0};
    munit_assert_true(run(&world, false, &result));
    munit_assert_uint(world.requests_on, ==, 1);

    // An answer that never shows boost is kept for the status text; the bridge still decides.
    world = world_make(BoardMeister, EnableOnPc3, false);
    world.charger_blind = true;
    result = (SeaderBoardBringupResult){0};
    munit_assert_true(run(&world, false, &result));
    munit_assert_uint(result.status, ==, SeaderBoardStatusRailDown);
    return MUNIT_OK;
}

static MunitResult test_charger_registers(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderBoardPowerSample sample;
    // VBUS_STAT 111 (boost), VBUSV raw 25 -> 5.1 V
    seader_board_power_decode(0xE2U, 25U, true, &sample);
    munit_assert_true(sample.valid && sample.boosting && sample.requested);
    munit_assert_false(sample.external);
    munit_assert_uint(sample.vbus_mv, ==, 5100);
    // VBUS_STAT 001 (USB host), power good, VBUS good
    seader_board_power_decode(0x26U, 0x80U | 24U, false, &sample);
    munit_assert_true(sample.external);
    munit_assert_false(sample.boosting || sample.requested);
    munit_assert_uint(sample.vbus_mv, ==, 5000);
    // Nothing on VBUS
    seader_board_power_decode(0x02U, 0x00U, false, &sample);
    munit_assert_false(sample.external || sample.boosting);
    munit_assert_uint(sample.vbus_mv, ==, 0);
    return MUNIT_OK;
}

#define BRINGUP_TEST(name, function) \
    {name, function, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL}

static MunitTest tests[] = {
    BRINGUP_TEST("/meister-battery", test_meister_on_battery),
    BRINGUP_TEST("/meister-usb", test_meister_on_usb),
    BRINGUP_TEST("/enable-pin-cleared-stays-cleared", test_enable_pin_cleared_once_stays_cleared),
    BRINGUP_TEST("/samadams", test_samadams),
    BRINGUP_TEST("/nard", test_nard_appears_once_powered),
    BRINGUP_TEST("/bare-flipper", test_bare_flipper_still_asks_the_bridge),
    BRINGUP_TEST("/boost-fault", test_boost_fault_is_a_board_fault),
    BRINGUP_TEST("/recover-drops-rail", test_recover_takes_the_rail_away),
    BRINGUP_TEST("/recover-with-cable", test_recover_cannot_drop_a_cable),
    BRINGUP_TEST("/other-app-5v", test_another_apps_5v_is_left_alone),
    BRINGUP_TEST("/charger-unreadable", test_charger_that_cannot_be_read),
    BRINGUP_TEST("/charger-registers", test_charger_registers),
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_board_bringup_suite = {"/board-bringup", tests, NULL, 1, MUNIT_SUITE_OPTION_NONE};
