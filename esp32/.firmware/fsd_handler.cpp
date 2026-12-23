/*
 * fsd_handler.cpp
 *
 * CAN frame manipulation logic for Tesla FSD unlock.
 * Ported from hypery11/flipper-tesla-fsd  fsd_logic/fsd_handler.c
 *
 * All bit operations, mux dispatch, speed profile mapping, and checksum
 * calculations are kept bit-for-bit identical to the upstream Flipper Zero
 * implementation.
 */

#include "fsd_handler.h"
#include "can_signals.h"
#include "../../fsd_logic/fsd_checksum.h"  // shared Tesla additive checksum (single impl, both platforms)
#include "../../fsd_logic/fsd_can_ops.h"   // shared stateless frame primitives (set_bit / mux / fsd-selected)
#include "../../fsd_logic/fsd_ota.h"       // shared 0x318 OTA-install detection (flag vs rolling counter)
#include "../../fsd_logic/fsd_cp_status.h" // shared 0x25D CP_status decode + EU rewrite predicate (#228)
#include "../../fsd_logic/fsd_steer.h"     // shared 0x129 steering-angle decode + freshness
#include "../../fsd_logic/fsd_bms.h"       // shared 0x292 SOC, 0x312 pack-temperature gate, 0x33A car SOC
#include "../../fsd_logic/fsd_freshness.h" // shared nag fault/override guard (#176)
#include <string.h>

// ── Internal helpers ──────────────────────────────────────────────────────────

// DAS_autopilotControl byte 4 bits [7:6] = UI "FSD selected" flag (bit 38 in the 64-bit data
// field). Note: bit 46 is the *output* FSD-activation bit written to the modified frame —
// a different field at byte 5 bit 6. Logic shared with the Flipper via fsd_can_ops.h.
static void set_bit(CanFrame *frame, int bit, bool value) {
    tesla_set_bit(frame->data, bit, value);
}

static uint8_t read_mux_id(const CanFrame *frame) {
    return tesla_read_mux(frame->data);
}

static bool is_fsd_selected(const CanFrame *frame, bool force_fsd, bool china_mode) {
    return tesla_is_fsd_selected(frame->data, frame->dlc, force_fsd, china_mode);
}

// ── State init ────────────────────────────────────────────────────────────────

void fsd_state_init(FSDState *state, TeslaHWVersion hw) {
    memset(state, 0, sizeof(FSDState));
    fsd_apply_hw_version(state, hw);
    state->das_prev_hands_on_state = 0xFF;  // nag escalation-edge baseline (#100)
    state->op_mode    = OpMode_ListenOnly;  // safe default — never TX on boot

    // Feature flags: nag killer and chime suppress default ON; others OFF
    state->nag_killer           = true;
    state->continuous_ap        = false;
    state->suppress_speed_chime = true;
    state->ignore_ota           = false;
    state->emergency_vehicle_detect = false;
    state->summon_unlock        = false;    // opt-in Summon EU Unlock, default OFF
    state->apmv3_branch         = 0xFF;      // opt-in AP branch/tier selector, default OFF (0xFF sentinel)
    state->assist_tlssc_bit38   = false;    // opt-in TLSSC bit38 explicit enable, default OFF
    state->continue_on_green    = false;    // opt-in Continue on Green, default OFF
    state->hw3_speed_override   = false;    // opt-in legacy HW3 speed write, default OFF (#209)
    state->assist_rhd_override  = false;    // opt-in RHD driving-side override, default OFF
    state->track_mode_inject    = false;    // Track Mode inject master opt-in, default OFF
    state->track_rotation_pct   = 100;      // full rotation = rear-biased / RWD-like
    state->track_stability_pct  = 30;       // 30% keeps a safety margin but lets it move
    state->track_post_cooling   = false;
    state->track_cmp_overclock  = false;
    state->accel_mode           = ACCEL_MODE_OFF;  // Acceleration Mode override, default pass-through (#211)
    state->fsd_unlock           = false;
    state->force_fsd            = false;
    state->china_mode           = false;
    state->bms_output           = false;
    // 14.x warning default ON — most affected users don't know their firmware version
    state->firmware_14x_warning = true;
#if defined(BOARD_TTGO_DISPLAY)
    state->display_enabled      = true;
    state->display_brightness   = 50;
    state->display_timeout_s    = 60;
#endif
    state->sleep_idle_ms        = SLEEP_IDLE_MS;

    strncpy(state->wifi_ssid, "Tesla-FSD", sizeof(state->wifi_ssid));
    strncpy(state->wifi_pass, "12345678",  sizeof(state->wifi_pass));
    state->wifi_hidden = false;
    state->wifi_sta_ssid[0] = '\0';
    state->wifi_sta_pass[0] = '\0';
    strncpy(state->wifi_hostname, WIFI_HOSTNAME_DEFAULT, sizeof(state->wifi_hostname));
}

void fsd_apply_hw_version(FSDState *state, TeslaHWVersion hw) {
    state->hw_version = hw;
    // Default speed profile per HW version
    if (hw == TeslaHW_HW4)
        state->speed_profile = 4;
    else if (hw == TeslaHW_Legacy)
        state->speed_profile = 1;
    else
        state->speed_profile = 2;
}

// ── Transmit gate ─────────────────────────────────────────────────────────────

bool fsd_can_transmit(const FSDState *state) {
    if (state->op_mode == OpMode_ListenOnly) return false;
    // In-car Autopark (#180): pause every TX path for the episode. Checked before
    // ignore_ota so it is NOT overridable — Autopark injection throws AEB/traction
    // /stability/regen warnings.
    if (state->autopark_tx_block) return false;
    if (state->tesla_ota_in_progress && !state->ignore_ota) return false;
    return true;
}

// AP-First gate (parity with the Flipper). When ap_first is on, hold AP/FSD/nag
// injection until AP is engaged AND has held stable for AP_FIRST_STABLE_MS.
// 2 = AVAILABLE (AP offered, NOT engaged); DAS_APSTATE_ENGAGED (3) is the first
// genuinely-engaged state — gating at 2 fired 0x3EE while AP was off (#108).
// now_ms = millis(); ap_unstable_tick_ms is stamped whenever das_ap_state < 3.
//
// Instant Engage / Minimal Inject skip the debounce (#108): the 1 s wait pushes
// the first inject ~1 s past the engage onset, landing it on the car's abort
// window instead of ahead of it (@dunckencn's TX capture measured the injected
// frame arriving 1.3–1.8 s after DAS 3, i.e. 0.2–0.3 s before the abort). A
// burst that is meant to fire at engage onset must not be delayed at all.
bool fsd_ap_first_allows(const FSDState *state, uint32_t now_ms) {
    if (!state->ap_first) return true;             // gate off -> always allow
    if (state->das_ap_state < DAS_APSTATE_ENGAGED) return false;  // AP not engaged yet
    if (state->ap_first_edge || state->ap_first_minimal) return true;  // inject at onset
    return (now_ms - state->ap_unstable_tick_ms) >= AP_FIRST_STABLE_MS;
}

// ── HW version detection from GTW_carConfig (0x398) ──────────────────────────

TeslaHWVersion fsd_detect_hw_version(const CanFrame *frame) {
    if (frame->id != CAN_ID_GTW_CAR_CONFIG) return TeslaHW_Unknown;
    // Some HW4 trims (Juniper/Giga) forward an all-zero 0x398 stub on the
    // gateway copy that reaches Bus 6 — only the mux byte ever moves. An empty
    // GTW_carConfig carries no real das_hw; reading it as 0 would mislabel the
    // car as Legacy and route it through the 0x3EE path. The real HW4 marker
    // lives on Vehicle CAN (0x39B). Treat an all-zero payload as Unknown so
    // detection falls through to the live markers instead of a stub.
    bool all_zero = true;
    for (uint8_t i = 0; i < frame->dlc && i < CAN_FRAME_MAX_DATA_LEN; i++) {
        if (frame->data[i] != 0u) {
            all_zero = false;
            break;
        }
    }
    if (all_zero) return TeslaHW_Unknown;
    // DAS_HWversion field: bits 7:6 of byte 0  (das_hw)
    uint8_t das_hw = (frame->data[SIG_GTW_DAS_HW_BYTE] >> SIG_GTW_DAS_HW_SHIFT) &
                     SIG_GTW_DAS_HW_MASK;
    switch (das_hw) {
        case SIG_GTW_DAS_HW_LEGACY_0:
        case SIG_GTW_DAS_HW_LEGACY_1:
            return TeslaHW_Legacy;   // HW1/HW2/EAP retrofit — uses 0x3EE/0x045
        case SIG_GTW_DAS_HW_HW3: return TeslaHW_HW3;
        case SIG_GTW_DAS_HW_HW4: return TeslaHW_HW4;
        default: return TeslaHW_Unknown;
    }
}

// ── OTA detection from GTW_carState (0x318) ───────────────────────────────────

void fsd_handle_gtw_car_state(FSDState *state, const CanFrame *frame) {
    if (frame->dlc < 7) return;
    // GTW_updateInProgress: bits 1:0 of byte 6. Only a stable raw 2 (installing)
    // pauses TX; on newer cars byte6 is a rolling counter (#183). Same debounce
    // as the Flipper via fsd_ota.h.
    fsd_ota_update(state, frame->data[SIG_GTW_UPDATE_IN_PROGRESS_BYTE]);
}

// ── Follow distance → speed profile (DAS_followDistance 0x3F8) ───────────────

void fsd_handle_follow_distance(FSDState *state, const CanFrame *frame) {
    if (frame->dlc < 6) return;
    // Follow distance stalk position: bits 7:5 of byte 5
    uint8_t fd = (frame->data[SIG_FOLLOW_DIST_BYTE] & SIG_FOLLOW_DIST_MASK) >>
                 SIG_FOLLOW_DIST_SHIFT;
    state->follow_distance      = fd;   // read-out (#209)
    state->follow_distance_seen = true;

    if (state->hw_version == TeslaHW_HW3) {
        // HW3: 3 levels  (fd 1→profile 2, 2→1, 3→0). Only reaches the car with
        // hw3_speed_override on (#209).
        switch (fd) {
            case 1: state->speed_profile = 2; break;
            case 2: state->speed_profile = 1; break;
            case 3: state->speed_profile = 0; break;
            default: break;
        }
    } else {
        // HW4: 5 levels  (fd 1→3, 2→2, 3→1, 4→0, 5→4)
        switch (fd) {
            case 1: state->speed_profile = 3; break;
            case 2: state->speed_profile = 2; break;
            case 3: state->speed_profile = 1; break;
            case 4: state->speed_profile = 0; break;
            case 5: state->speed_profile = 4; break;
            default: break;
        }
    }
}

// ── Driver-assist override (UI_driverAssistControl 0x3F8) ────────────────────
// Opt-in Right-Hand-Drive: set UI_drivingSide = RHD (bit41=1, bit40=0). #66.
// Source: ev-open-can-tools RHD.json (frame 1016, bit41=1).

bool fsd_handle_driver_assist_override(FSDState *state, CanFrame *frame) {
    if (frame->dlc < 8) return false;
    bool modified = false;
    // bit40-41: UI_drivingSide = 2 (RHD)
    if (state->assist_rhd_override) {
        set_bit(frame, 40, false);
        set_bit(frame, 41, true);
        modified = true;
    }
    // Telemetry Off (experimental) — clear the reachable UI_driverAssistControl
    // telemetry-enable flags on 0x3F8. Plain bit-clears, no checksum on this frame.
    //   bit19 UI_enableClipParkedTelemetry
    //   bit42 UI_enableClipTelemetry
    //   bit43 UI_enableTripTelemetry
    //   bit44 UI_enableRoadSegmentTelemetry
    //   bit55 UI_enableClipStartStopTelemetry
    // Source: ev-open-can-tools disable-telemetry.json (GPL-3.0).
    //
    // DELIBERATELY OUT OF SCOPE (documented so coverage is honest):
    //   * 0x389 DAS_status2 bits 13/34/35 — clearing them requires recomputing the
    //     frame counter (byte6 mask 0xF0) + Tesla checksum; deferred to avoid emitting
    //     invalid frames.
    //   * 0x3B3 VCSEC and the ~11 *_alertMatrix *_a030_ECULogUploadRequest frames
    //     (0x340/341/342/360/3BA/3C0/3C8/3CD/3CE/3CF) — on the Vehicle CAN bus, which
    //     this tool does not reliably tap; injecting them on a Chassis/Party tap does
    //     nothing. Reaching them needs Vehicle-bus access first.
    // REACHABLE SUBSET only — does NOT guarantee reduced detection.
    if (state->assist_telemetry_off) {
        set_bit(frame, 19, false);
        set_bit(frame, 42, false);
        set_bit(frame, 43, false);
        set_bit(frame, 44, false);
        set_bit(frame, 55, false);
        modified = true;
    }
    return modified;
}

// ── Track Mode inject (UI_trackModeSettings 0x313) ───────────────────────────
// Adjustable Track Mode via the car's own 0x313 broadcast: request ON + handling
// balance / stability assist / cooling, then recompute the additive checksum.
// The byte6 counter is left untouched (we modify the car's own frame in place).
// Master opt-in only; not gated on trim or the read-back 0x118 state, because the
// enable request works on non-Performance trims too.
// Source: joshwardell/model3dbc UI_trackModeSettings (frame 787).
//   byte0 bits1:0 = UI_trackModeRequest (0 IDLE / 1 ON / 2 OFF)
//   byte1 = UI_trackRotationTendency, factor 0.5 (raw = pct*2, 0..200)
//   byte2 = UI_trackStabilityAssist,  factor 0.5 (raw = pct*2, 0..200)
//   byte3 bit0 = UI_trackPostCooling (bit24), bit1 = UI_trackCmpOverclock (bit25)
//   byte7 = UI_trackModeSettingsChecksum = additive checksum over bytes 0..6
static uint8_t track_pct_to_raw(uint8_t pct) {
    if (pct > 100) pct = 100;   // clamp 0..100
    return (uint8_t)(pct * 2);  // factor 0.5 -> raw 0..200
}

bool fsd_handle_track_mode_inject(FSDState *state, CanFrame *frame) {
    if (!state->track_mode_inject) return false;
    if (frame->dlc < 8) return false;

    frame->data[0] = (uint8_t)((frame->data[0] & 0xFC) | 0x01);      // UI_trackModeRequest = ON
    frame->data[1] = track_pct_to_raw(state->track_rotation_pct);    // UI_trackRotationTendency
    frame->data[2] = track_pct_to_raw(state->track_stability_pct);   // UI_trackStabilityAssist
    set_bit(frame, 24, state->track_post_cooling);                   // UI_trackPostCooling (byte3 bit0)
    set_bit(frame, 25, state->track_cmp_overclock);                  // UI_trackCmpOverclock (byte3 bit1)
    frame->data[7] = tesla_additive_checksum(CAN_ID_TRACK_MODE_SET, frame->data, 7);
    return true;
}

// ── Acceleration Mode override (UI_powertrainControl 0x334, #211) ────────────
// The gateway forwards the touchscreen's 0x334 every 500 ms and the drive
// inverter takes the pedal map from it. Rewrite UI_pedalMap on the car's own
// frame, keep its counter, recompute the checksum and re-send on the same bus;
// the touchscreen keeps showing the driver's own mode. Idea from
// ColinM-sys/tesla-can-boost (#211), written from its README facts only.
//
// Guards: a new value latches only at standstill. Off, a blocked TX gate
// (Listen-Only / OTA / Autopark) and a touchscreen mode change while moving
// drop to pass-through at once and wait for the next standstill. Frames with
// a wrong DLC, a bad checksum or pedal map 3 are never touched — legacy S/X
// reuse id 0x334 for unrelated frames.

bool fsd_handle_di_gear(FSDState *state, const CanFrame *frame, uint32_t now_ms) {
    if (frame->dlc != 8) return false;
    if (frame->data[SIG_DI_STATUS_CHECKSUM_BYTE] !=
        tesla_additive_checksum(CAN_ID_DI_SYS_STATUS, &frame->data[1], 7))
        return false;
    state->di_gear = (frame->data[SIG_DI_GEAR_BYTE] >> SIG_DI_GEAR_SHIFT) & SIG_DI_GEAR_MASK;
    state->di_gear_seen = true;
    state->last_gear_tick_ms = now_ms;
    return true;
}

bool fsd_accel_standstill(const FSDState *state, uint32_t now_ms) {
    // Fresh, valid speed decides. Uses the signed raw: vehicle_speed_kph clamps
    // reverse to 0, which would read a car reversing at 4 km/h as stopped.
    // SNA / out-of-range raws are unknown speed, not standstill.
    if (state->speed_seen &&
        (uint32_t)(now_ms - state->last_speed_tick_ms) <= ACCEL_CTX_FRESH_MS &&
        state->di_speed_raw <= SIG_DI_SPEED_RAW_MAX_VALID) {
        float kph = (float)state->di_speed_raw * 0.08f - 40.0f;
        return kph <= ACCEL_STANDSTILL_KPH && kph >= -ACCEL_STANDSTILL_KPH;
    }
    if (state->di_gear_seen &&
        (uint32_t)(now_ms - state->last_gear_tick_ms) <= ACCEL_CTX_FRESH_MS)
        return state->di_gear == SIG_DI_GEAR_P;
    return false;
}

bool fsd_handle_accel_mode(FSDState *state, CanFrame *frame, uint32_t now_ms) {
    if (frame->dlc != 8 ||
        frame->data[SIG_UI_POWERTRAIN_CHECKSUM_BYTE] !=
            tesla_additive_checksum(CAN_ID_UI_POWERTRAIN, frame->data, 7)) {
        state->accel_bad_frames++;
        return false;
    }
    uint8_t car = (frame->data[SIG_UI_PEDAL_MAP_BYTE] >> SIG_UI_PEDAL_MAP_SHIFT) &
                  SIG_UI_PEDAL_MAP_MASK;
    if (car > SIG_UI_PEDAL_MAP_MAX) {
        state->accel_bad_frames++;
        return false;
    }
    // We never receive our own TX, so a change here is the driver on the touchscreen.
    bool car_changed = state->accel_car_seen && car != state->accel_car_map;
    state->accel_car_map  = car;
    state->accel_car_seen = true;

    uint8_t want = state->accel_mode;
    if (want > ACCEL_MODE_PERFORMANCE) want = ACCEL_MODE_OFF;
    if (want == ACCEL_MODE_OFF || !fsd_can_transmit(state)) {
        state->accel_mode_applied = ACCEL_MODE_OFF;   // pass-through now
        state->accel_mode_pending = false;
        return false;
    }
    if (fsd_accel_standstill(state, now_ms))
        state->accel_mode_applied = want;              // engage / change only when stopped
    else if (car_changed)
        state->accel_mode_applied = ACCEL_MODE_OFF;    // driver's change wins until the next stop
    state->accel_mode_pending = state->accel_mode_applied != want;

    if (state->accel_mode_applied == ACCEL_MODE_OFF) return false;
    uint8_t map = (uint8_t)(state->accel_mode_applied - 1u);
    if (map == car) return false;                       // car already sends it
    frame->data[SIG_UI_PEDAL_MAP_BYTE] = (uint8_t)(
        (frame->data[SIG_UI_PEDAL_MAP_BYTE] &
         (uint8_t)~(SIG_UI_PEDAL_MAP_MASK << SIG_UI_PEDAL_MAP_SHIFT)) |
        (map << SIG_UI_PEDAL_MAP_SHIFT));
    frame->data[SIG_UI_POWERTRAIN_CHECKSUM_BYTE] =
        tesla_additive_checksum(CAN_ID_UI_POWERTRAIN, frame->data, 7);
    state->accel_frames_modified++;
    return true;
}

int fsd_accel_sent_map(const FSDState *state) {
    if (!state->accel_car_seen) return -1;
    if (state->accel_mode_applied == ACCEL_MODE_OFF ||
        state->accel_mode_applied > ACCEL_MODE_PERFORMANCE || !fsd_can_transmit(state))
        return state->accel_car_map;
    return (int)state->accel_mode_applied - 1;
}

// ── HW3/HW4 autopilot control (DAS_autopilotControl 0x3FD) ───────────────────

// HW3 speed read-out (#209): car = field as received, sent = field after the
// handler (equal to car unless something wrote it). Read-only.
static void hw3_speed_note(FSDState *state, const CanFrame *frame, uint8_t mux, bool sent) {
    if (mux == CAN_MUX_0) {
        uint8_t p = tesla_hw3_read_profile(frame->data);
        if (!sent) {
            state->hw3_car_profile  = p;
            state->hw3_profile_seen = true;
        }
        state->hw3_sent_profile = p;
    } else if (mux == CAN_MUX_2) {
        uint8_t o = tesla_hw3_read_fsd_offset(frame->data);
        if (!sent) {
            state->hw3_car_offset  = o;
            state->hw3_offset_seen = true;
        }
        state->hw3_sent_offset = o;
    }
}

bool fsd_handle_autopilot_frame(FSDState *state, CanFrame *frame) {
    if (frame->dlc < 8) return false;
    // Only process known HW versions to avoid corrupting frames for HW_Unknown
    if (state->hw_version != TeslaHW_HW3 && state->hw_version != TeslaHW_HW4)
        return false;

    uint8_t mux     = read_mux_id(frame);
    bool    fsd_ui  = is_fsd_selected(frame, state->force_fsd, state->china_mode);
    bool    modified = false;

    // mux 0 is the authoritative "is FSD requested" mux
    if (mux == CAN_MUX_0) state->fsd_enabled = fsd_ui;

    if (state->hw_version == TeslaHW_HW3) hw3_speed_note(state, frame, mux, false);

    // bit38 explicit TLSSC enable on mux0 (complementary to 0x331 TLSSC Restore)
    if (mux == CAN_MUX_0 && state->assist_tlssc_bit38 && state->fsd_enabled) {
        set_bit(frame, SIG_AP_TLSSC_BIT38, true);
        modified = true;
    }

    // bit39 continue-on-green with lead car (ev-open-can-tools TSLLC plugin);
    // same 0x3FD mux0 frame on HW3/HW4, so apply before the HW split; pairs with TLSSC
    if (mux == CAN_MUX_0 && state->continue_on_green && state->fsd_enabled) {
        set_bit(frame, SIG_AP_CONTINUE_ON_GREEN_BIT, true);   // bit39 continue-on-green
        modified = true;
    }

    if (state->hw_version == TeslaHW_HW3) {
        // ── HW3 ──────────────────────────────────────────────────────────────
        // Default is pass-through (#209): bit46 only; the car's own FSD profile
        // (mux0 bits 49-50) and FSD max-speed offset (mux2 bits 6-13) go out as
        // received. hw3_speed_override restores the legacy write, which put the
        // follow-distance profile and the Autopilot offset x5 into those fields.
        if (mux == CAN_MUX_0 && state->fsd_unlock && state->fsd_enabled) {
            // Compute speed offset from current speed signal (bits 6:1 of byte 3)
            int raw = (int)((frame->data[SIG_AP_HW3_SPEED_RAW_BYTE] >>
                             SIG_AP_HW3_SPEED_RAW_SHIFT) &
                            SIG_AP_HW3_SPEED_RAW_MASK) - SIG_AP_HW3_SPEED_RAW_ZERO;
            int offset = raw * SIG_AP_HW3_SPEED_OFFSET_STEP;
            if (offset < SIG_AP_HW3_SPEED_OFFSET_MIN) offset = SIG_AP_HW3_SPEED_OFFSET_MIN;
            if (offset > SIG_AP_HW3_SPEED_OFFSET_MAX) offset = SIG_AP_HW3_SPEED_OFFSET_MAX;
            state->speed_offset = offset;

            // Activate FSD: set bit 46
            set_bit(frame, SIG_AP_FSD_ENABLE_BIT, true);

            if (state->hw3_speed_override) {
                // Write speed profile into bits 2:1 of byte 6
                frame->data[SIG_AP_SPEED_PROFILE_BYTE] &= (uint8_t)(~SIG_AP_SPEED_PROFILE_MASK);
                frame->data[SIG_AP_SPEED_PROFILE_BYTE] |=
                    (uint8_t)((state->speed_profile & SIG_AP_SPEED_PROFILE_VALUE_MASK) <<
                              SIG_AP_SPEED_PROFILE_SHIFT);
            }
            modified = true;
        }
        if (mux == CAN_MUX_1 &&
            (state->nag_killer || state->summon_unlock || state->assist_telemetry_off ||
             state->apmv3_branch <= 5)) {
            if (state->nag_killer) {
                // Nag suppression via bit 19 (clear = no hands-on-wheel request)
                set_bit(frame, SIG_AP_NAG_CLEAR_BIT, false);
                state->nag_suppressed = true;
                modified = true;
            }
            if (state->summon_unlock) {
                set_bit(frame, SIG_AP_NAG_CLEAR_BIT, false);       // bit19 EU restriction clear
                set_bit(frame, SIG_AP_SUMMON_ENABLE_BIT, true);    // bit47 summon enable
                modified = true;
            }
            // Telemetry Off (experimental): clear reachable DAS_autopilotControl mux1
            // telemetry flags — bit48 UI_enableCabinCameraTelemetry, bit50
            // UI_autopilotTelemetryInChina. Plain bit-clears, no checksum.
            if (state->assist_telemetry_off) {
                set_bit(frame, 48, false);
                set_bit(frame, 50, false);
                modified = true;
            }
            // AP branch/tier selector (experimental, non-persistent): UI_apmv3Branch
            // bits 40-42 = byte5 bits 0-2. 0xFF sentinel = OFF (leave untouched).
            if (state->apmv3_branch <= 5) {
                frame->data[5] = (uint8_t)((frame->data[5] & ~0x07) | (state->apmv3_branch & 0x07));
                modified = true;
            }
        }
        if (mux == CAN_MUX_2 && state->fsd_unlock && state->fsd_enabled &&
            state->hw3_speed_override) {
            // Write speed offset into bits 7:6 of byte 0 and bits 5:0 of byte 1
            frame->data[SIG_AP_HW3_SPEED_OFFSET_LOW_BYTE] &=
                (uint8_t)(~SIG_AP_HW3_SPEED_OFFSET_LOW_MASK);
            frame->data[SIG_AP_HW3_SPEED_OFFSET_HIGH_BYTE] &=
                (uint8_t)(~SIG_AP_HW3_SPEED_OFFSET_HIGH_MASK);
            frame->data[SIG_AP_HW3_SPEED_OFFSET_LOW_BYTE] |=
                (uint8_t)((state->speed_offset & SIG_AP_HW3_SPEED_OFFSET_LOW_VALUE_MASK) <<
                          SIG_AP_HW3_SPEED_OFFSET_LOW_SHIFT);
            frame->data[SIG_AP_HW3_SPEED_OFFSET_HIGH_BYTE] |=
                (uint8_t)(state->speed_offset >> SIG_AP_HW3_SPEED_OFFSET_HIGH_SHIFT);
            modified = true;
        }
        hw3_speed_note(state, frame, mux, true);
    } else {
        // ── HW4 ──────────────────────────────────────────────────────────────
        if (mux == CAN_MUX_0 && state->fsd_unlock && state->fsd_enabled) {
            set_bit(frame, SIG_AP_FSD_ENABLE_BIT, true);       // FSD activation
            set_bit(frame, SIG_AP_HW4_FSD_ENABLE_BIT, true);   // HW4 additional FSD bit
            if (state->emergency_vehicle_detect)
                set_bit(frame, SIG_AP_HW4_EMERGENCY_VEHICLE_BIT, true);
            modified = true;
        }
        if (mux == CAN_MUX_1 &&
            (state->nag_killer || state->summon_unlock || state->assist_telemetry_off ||
             state->apmv3_branch <= 5)) {
            if (state->nag_killer) {
                set_bit(frame, SIG_AP_NAG_CLEAR_BIT, false);      // clear hands-on-wheel nag
                state->nag_suppressed = true;
                modified = true;
            }
            if (state->summon_unlock) {
                set_bit(frame, SIG_AP_NAG_CLEAR_BIT, false);       // bit19 EU restriction clear
                set_bit(frame, SIG_AP_SUMMON_ENABLE_BIT, true);    // bit47 summon enable
                modified = true;
            }
            // Telemetry Off (experimental): clear reachable DAS_autopilotControl mux1
            // telemetry flags — bit48 UI_enableCabinCameraTelemetry, bit50
            // UI_autopilotTelemetryInChina. Plain bit-clears, no checksum.
            if (state->assist_telemetry_off) {
                set_bit(frame, 48, false);
                set_bit(frame, 50, false);
                modified = true;
            }
            // AP branch/tier selector (experimental, non-persistent): UI_apmv3Branch
            // bits 40-42 = byte5 bits 0-2. 0xFF sentinel = OFF (leave untouched).
            if (state->apmv3_branch <= 5) {
                frame->data[5] = (uint8_t)((frame->data[5] & ~0x07) | (state->apmv3_branch & 0x07));
                modified = true;
            }
        }
        if (mux == CAN_MUX_2 && state->fsd_unlock) {
            // Write speed profile into bits 6:4 of byte 7
            frame->data[SIG_AP_HW4_SPEED_PROFILE_BYTE] &=
                (uint8_t)(~(SIG_AP_HW4_SPEED_PROFILE_MASK << SIG_AP_HW4_SPEED_PROFILE_SHIFT));
            frame->data[SIG_AP_HW4_SPEED_PROFILE_BYTE] |=
                (uint8_t)((state->speed_profile & SIG_AP_HW4_SPEED_PROFILE_MASK) <<
                          SIG_AP_HW4_SPEED_PROFILE_SHIFT);
            modified = true;
        }
    }

    if (modified) state->frames_modified++;
    return modified;
}

// ── Legacy autopilot (DAS_autopilot 0x3EE) ───────────────────────────────────

void fsd_handle_legacy_stalk(FSDState *state, const CanFrame *frame) {
    if (frame->dlc < 2) return;
    // STW_ACTN_RQ: stalk position encoded in bits 7:5 of byte 1
    // 0x00=Pos1, 0x21=Pos2, 0x42=Pos3, 0x64=Pos4, 0x85=Pos5, 0xA6=Pos6, 0xC8=Pos7
    uint8_t pos = frame->data[SIG_LEGACY_STALK_POS_BYTE] >> SIG_LEGACY_STALK_POS_SHIFT;
    if (pos <= 1)
        state->speed_profile = 2;
    else if (pos == 2)
        state->speed_profile = 1;
    else
        state->speed_profile = 0;
}

bool fsd_handle_legacy_autopilot(FSDState *state, CanFrame *frame) {
    if (frame->dlc < 8) return false;

    uint8_t mux    = read_mux_id(frame);
    bool    fsd_ui = is_fsd_selected(frame, state->force_fsd, state->china_mode);
    bool    modified = false;

    if (mux == CAN_MUX_0) state->fsd_enabled = fsd_ui;

    if (mux == CAN_MUX_0 && state->fsd_unlock && state->fsd_enabled) {
        set_bit(frame, SIG_AP_FSD_ENABLE_BIT, true);
        // Speed profile in bits 2:1 of byte 6 (same encoding as HW3)
        frame->data[SIG_AP_SPEED_PROFILE_BYTE] &= (uint8_t)(~SIG_AP_SPEED_PROFILE_MASK);
        frame->data[SIG_AP_SPEED_PROFILE_BYTE] |=
            (uint8_t)((state->speed_profile & SIG_AP_SPEED_PROFILE_VALUE_MASK) <<
                      SIG_AP_SPEED_PROFILE_SHIFT);
        modified = true;
    }
    if (mux == CAN_MUX_1 && state->nag_killer) {
        set_bit(frame, SIG_AP_NAG_CLEAR_BIT, false);
        state->nag_suppressed = true;
        modified = true;
    }

    if (modified) state->frames_modified++;
    return modified;
}

// ── ISA speed chime suppress (0x399, HW4 only) ───────────────────────────────

bool fsd_handle_isa_speed_chime(CanFrame *frame) {
    if (frame->dlc < 8) return false;
    // Set "ISA_speedLimitSoundActive" flag: bit 5 of byte 1
    frame->data[SIG_ISA_SOUND_ACTIVE_BYTE] |= SIG_ISA_SOUND_ACTIVE_MASK;
    // Recalculate Tesla checksum (shared impl): sum(byte0..6) + low(CAN_ID) + high(CAN_ID)
    frame->data[7] = tesla_additive_checksum(CAN_ID_ISA_SPEED, frame->data, 7);
    return true;
}

// ── NAG killer: counter+1 echo of EPAS3P_sysStatus (0x370) ──────────────────
//
// When handsOnLevel == 0 (nag imminent) or 3 (escalated alarm), we send a
// spoofed EPAS frame with handsOnLevel=1 and counter+1 before the real frame
// reaches the DAS.  The DAS sees "hands on" and drops the nag.
//
// DAS-aware gating: also checks das_hands_on_state from 0x39B.  States 0
// (NOT_REQD) and 8 (SUSPENDED) mean DAS is already satisfied — skip the echo
// to avoid ~25 spurious frames/sec on the bus.  If 0x39B has never been seen
// (das_seen==false), we echo conservatively based on EPAS level alone.
//
// Organic torque: torsionBarTorque uses a xorshift32 random walk [1.00–2.40 Nm]
// with brief grip pulses [3.10–3.30 Nm] every 5–9 s.  A flat signal for 30+
// minutes is a statistical impossibility from a real hand and is a known
// telemetry detection vector.
//
// Checksum: byte7 = (sum(byte0..6) + 0x70 + 0x03) & 0xFF  (CAN ID 0x370 split)

static uint32_t nag_prng_state       = 0xDEADBEEFu;
static int16_t  nag_torq_walk        = 2230;   // raw init ≈ 1.80 Nm
static uint8_t  nag_exc_frames       = 0;
static uint16_t nag_frames_until_exc = 175;
static uint32_t nag_xorshift32() {
    uint32_t x = nag_prng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    nag_prng_state = x;
    return x;
}

// EPAS-faithful (Mode-C) path — mirror of the Flipper fsd_handler.c logic (#100):
// demand-state-driven torque, handsOnLevel derived from torque magnitude, direction
// opposite steering (held near centre / while unknown, fsd_steer_nag_dir). Raw
// 2048 = 0 Nm, raw = 2048 + Nm*100.
static uint8_t nag_hands_level_from_raw(int16_t raw) {
    int16_t a = (raw >= 2048) ? (raw - 2048) : (2048 - raw);
    if (a >= 200) return 2;
    if (a >= 100) return 1;
    return 0;
}

// ±1.8 Nm torque cap (#122).
static int16_t nag_clamp_torque(int16_t raw) {
    if (raw > NAG_TORQUE_RAW_MAX) return NAG_TORQUE_RAW_MAX;
    if (raw < NAG_TORQUE_RAW_MIN) return NAG_TORQUE_RAW_MIN;
    return raw;
}

// Burst/pause: true while resting (skip the echo). #122.
static bool nag_in_pause(uint32_t now_ms) {
    uint32_t cycle = NAG_BURST_MS + NAG_PAUSE_MS;
    return (now_ms % cycle) >= NAG_BURST_MS;
}

// Configurable signal mapping (#122) — mirror of the shared fsd_handler.c.
void fsd_apply_signal_config(FSDState *state, const CanFrame *frame, uint32_t now_ms) {
    if (state->cfg_das_id != 0 && frame->id == state->cfg_das_id) {
        // A mask of 0 means "not mapped" — ignore the field and keep the prior
        // value instead of forcing it to 0 forever (#100: a tester who set only
        // the DAS id left the masks at 0, which zeroed hands-on so the nag killer
        // never fired).
        if (state->cfg_apstate_mask != 0 && state->cfg_apstate_byte < 8 &&
            frame->dlc > state->cfg_apstate_byte) {
            state->das_ap_state = (frame->data[state->cfg_apstate_byte] >>
                                   state->cfg_apstate_shift) & state->cfg_apstate_mask;
            // Keep ap_active in sync with the configured AP-state (#122): the
            // standard parsers never run for this variant's byte layout, so the
            // dashboard pill would otherwise stick at "Waiting" while engaged.
            state->ap_active = fsd_das_state_engaged(state->das_ap_state);
        }
        if (state->cfg_handson_mask != 0 && state->cfg_handson_byte < 8 &&
            frame->dlc > state->cfg_handson_byte)
            state->das_hands_on_state = (frame->data[state->cfg_handson_byte] >>
                                         state->cfg_handson_shift) & state->cfg_handson_mask;
        state->das_ctx_seen_ms = now_ms;
    }
    if (state->cfg_steer_id != 0 && frame->id == state->cfg_steer_id) {
        if (frame->id == CAN_ID_STEER_ANGLE) {
            // 0x129 has one layout (fsd_steer.h): bytes 0-1 are its CRC and
            // counter, and the angle counts only while its validity is VALID.
            // hi/lo are for other frames.
            if (frame->dlc >= FSD_STEER_MIN_DLC) state->steer_ctx_seen_ms = now_ms;
            fsd_steer_update(state, frame->data, frame->dlc, now_ms);
        } else if (state->cfg_steer_hi != state->cfg_steer_lo &&   // equal = not mapped
                   state->cfg_steer_hi < 8 && state->cfg_steer_lo < 8 &&
                   frame->dlc > state->cfg_steer_hi && frame->dlc > state->cfg_steer_lo) {
            int16_t raw = (int16_t)(((uint16_t)frame->data[state->cfg_steer_hi] << 8) |
                                    frame->data[state->cfg_steer_lo]);
            fsd_steer_set(state, (float)raw * 0.1f, now_ms);
            state->steer_ctx_seen_ms = now_ms;
        }
    }
}

bool fsd_das_ctx_fresh(const FSDState *state, uint32_t now_ms) {
    if (state->cfg_das_id == 0) return true;
    return (now_ms - state->das_ctx_seen_ms) <= NAG_CTX_FRESH_MS;
}

static bool nag_faithful_modec(FSDState *state, const CanFrame *frame,
                               CanFrame *out, uint32_t now_ms) {
    uint8_t das = state->das_hands_on_state;

    static uint8_t  prev_das        = 0xFF;
    static uint32_t s1_enter_ms     = 0;
    static uint32_t s2_enter_ms     = 0;
    static uint32_t strong_enter_ms = 0;
    static int16_t  last_raw        = 2048;
    static uint8_t  last_level      = 0;
    static uint32_t s2_hold_until_ms = 0;
    static int16_t  s2_hold_raw     = 2048;
    static uint8_t  s2_hold_level   = 0;
    static bool     s2_level2_active = false;
    static int16_t  mild_walk       = 2048;

    bool is_strong   = (das == 3 || das == 4 || das == 5);
    bool prev_strong = (prev_das == 3 || prev_das == 4 || prev_das == 5);
    if (prev_das != 1 && das == 1) s1_enter_ms = now_ms;
    if (das != 1) s1_enter_ms = 0;
    if (prev_das != 2 && das == 2) s2_enter_ms = now_ms;
    if (das != 2) { s2_enter_ms = 0; s2_hold_until_ms = 0; s2_level2_active = false; }
    if (!prev_strong && is_strong) strong_enter_ms = now_ms;
    if (!is_strong) strong_enter_ms = 0;
    prev_das = das;

    if (state->das_ap_state < 2u || das == 0 || das == 8 || das == 15) {
        last_raw = 2048; last_level = 0;
        return false;
    }

    int dir = fsd_steer_nag_dir(state, now_ms);
    int16_t torque;
    uint8_t level;

    if (das == 1) {
        if (s1_enter_ms != 0 && (now_ms - s1_enter_ms) < 500u) {
            torque = last_raw; level = last_level;
        } else {
            last_raw = 2048; last_level = 0;
            return false;
        }
    } else if (das == 2) {
        if (s2_enter_ms != 0 && (now_ms - s2_enter_ms) < 2000u) return false;
        if (now_ms < s2_hold_until_ms) {
            torque = s2_hold_raw; level = s2_hold_level;
        } else {
            int16_t lo = (dir < 0) ? 1848 : 2098;
            int16_t hi = (dir < 0) ? 1998 : 2248;
            if (mild_walk < lo || mild_walk > hi) mild_walk = (int16_t)((lo + hi) / 2);
            mild_walk += (int16_t)((int)(nag_xorshift32() % 25u) - 12);
            if (mild_walk < lo) mild_walk = lo;
            if (mild_walk > hi) mild_walk = hi;
            torque = mild_walk;
            level = nag_hands_level_from_raw(torque);
            int16_t a = (torque >= 2048) ? (torque - 2048) : (2048 - torque);
            bool l2 = (a >= 200);
            if (l2 && !s2_level2_active) {
                s2_hold_until_ms = now_ms + 1000u; s2_hold_raw = torque; s2_hold_level = 2;
            }
            s2_level2_active = l2;
        }
    } else {
        if (strong_enter_ms != 0 && (now_ms - strong_enter_ms) < 1000u) return false;
        uint32_t active_ms = (strong_enter_ms == 0) ? 0u : (now_ms - strong_enter_ms - 1000u);
        uint16_t phase = (uint16_t)(active_ms % 1500u);
        int16_t mag = 210;
        if (phase < 500u) mag = (int16_t)(((int32_t)phase * 210) / 500);
        torque = (int16_t)(2048 + dir * mag);
        level = nag_hands_level_from_raw(torque);
    }

    last_raw = torque; last_level = level;
    torque = nag_clamp_torque(torque);   // ±1.8 Nm safety cap (#122)

    out->id  = CAN_ID_EPAS_STATUS;
    out->dlc = 8;
    out->data[0] = frame->data[0];
    out->data[1] = frame->data[1];
    out->data[SIG_EPAS_TORQUE_HIGH_BYTE] =
        (frame->data[SIG_EPAS_TORQUE_HIGH_BYTE] & SIG_EPAS_TORQUE_HIGH_KEEP_MASK) |
        (uint8_t)((torque >> SIG_EPAS_TORQUE_HIGH_SHIFT) & SIG_EPAS_TORQUE_HIGH_VALUE_MASK);
    out->data[SIG_EPAS_TORQUE_LOW_BYTE] = (uint8_t)(torque & SIG_EPAS_TORQUE_LOW_MASK);
    // Leave handsOnLevel untouched — real EPAS keeps it 0 even with hands on
    // (HW3 14.6 + HW4 Feifan, #122); deriving it is a likely 14.x preflight tell.
    (void)level;
    out->data[SIG_EPAS_HANDS_ON_BYTE] = frame->data[SIG_EPAS_HANDS_ON_BYTE];
    out->data[5] = frame->data[5];
    uint8_t cnt = (frame->data[SIG_EPAS_COUNTER_BYTE] & SIG_EPAS_COUNTER_MASK);
    cnt = (cnt + 1u) & SIG_EPAS_COUNTER_MASK;
    out->data[SIG_EPAS_COUNTER_BYTE] =
        (frame->data[SIG_EPAS_COUNTER_BYTE] & SIG_EPAS_COUNTER_KEEP_MASK) | cnt;
    out->data[7] = tesla_additive_checksum(CAN_ID_EPAS_STATUS, out->data, 7);
    state->nag_echo_count++;
    state->nag_suppressed = true;
    return true;
}

bool fsd_handle_nag_killer(FSDState *state, const CanFrame *frame, CanFrame *out,
                           uint32_t now_ms) {
    if (frame->dlc < 8)     return false;
    if (!state->nag_killer) return false;
    if (!fsd_das_ctx_fresh(state, now_ms)) return false;        // cfg DAS stale -> no-op (#122)
    if (state->nag_burst && nag_in_pause(now_ms)) return false;  // burst/pause rest (#122)

    // Fault / driver-override guard (#176): don't assert a spoofed hands-on while
    // the car is aborting AP, or while the driver is clearly applying torque —
    // either way the echo would fight the driver's own input instead of keeping a
    // live engagement nag-free. torsion_bar_torque_nm is this frame's value:
    // fsd_handle_epas_status runs just before the nag killer. Gates both paths.
    if (fsd_nag_suppress_fault(state->das_ap_state, state->torsion_bar_torque_nm))
        return false;

    if (state->nag_epas_faithful) return nag_faithful_modec(state, frame, out, now_ms);

    // EPAS handsOnLevel: bits 7:6 of byte 4.  Skip only when level==1 (hands OK).
    uint8_t hands_on = (frame->data[SIG_EPAS_HANDS_ON_BYTE] >> SIG_EPAS_HANDS_ON_SHIFT) &
                       SIG_EPAS_HANDS_ON_MASK;
    if (hands_on == SIG_EPAS_HANDS_ON_OK) return false;

    // DAS-aware gating + escalation-edge tracking. Track das every frame so a
    // satisfied (0) wave resets the baseline for the next 0->2 rising edge (#100).
    uint8_t das = state->das_hands_on_state;
    uint8_t das_prev = state->das_prev_hands_on_state;
    state->das_prev_hands_on_state = das;
    if (state->das_seen &&
        (das == SIG_DAS_HANDS_ON_NOT_REQUIRED || das == SIG_DAS_HANDS_ON_SUSPENDED))
        return false;

    // On-demand grip pulse — fire a strong excursion when a nag demand appears,
    // via EPAS handsOnLevel (0=imminent, 3=escalated) OR a DAS escalation edge.
    // On some HW4 trims (#100) EPAS byte4 is frozen at 0, so the only signal that
    // moves is das stepping 0->2->3; the DAS edge re-arms the pulse on each wave.
    // Mirrors the Flipper fsd_handle_nag_killer logic. Source: #100. The ESP32
    // path previously had no on-demand pulse at all (only the periodic walk).
    bool das_escalation = state->das_seen && (das_prev == 0xFFu || das > das_prev);
    bool demand_now = (hands_on == 0u || hands_on == 3u);
    if ((das_escalation || (demand_now && !state->nag_demand_active)) && nag_exc_frames == 0) {
        nag_exc_frames       = (uint8_t)(3u + (nag_xorshift32() % 3u));
        nag_frames_until_exc = (uint16_t)(125u + (nag_xorshift32() % 100u));
    }
    state->nag_demand_active = demand_now;

    // Organic torque random walk
    int16_t torq;
    if (nag_exc_frames > 0) {
        // Grip pulse: ~3.20 Nm ± noise
        torq = 2350 + (int16_t)((int)(nag_xorshift32() % 41u) - 20);
        nag_exc_frames--;
    } else {
        int16_t step = (int16_t)((int)(nag_xorshift32() % 31u) - 15);
        nag_torq_walk += step;
        if (nag_torq_walk < 2150) nag_torq_walk = 2150;  // min ~1.00 Nm
        if (nag_torq_walk > 2290) nag_torq_walk = 2290;  // max ~2.40 Nm
        torq = nag_torq_walk;
        if (nag_frames_until_exc > 0) {
            nag_frames_until_exc--;
        } else {
            nag_exc_frames       = (uint8_t)(3u + (nag_xorshift32() % 3u));
            nag_frames_until_exc = (uint16_t)(125u + (nag_xorshift32() % 100u));
        }
    }

    out->id  = CAN_ID_EPAS_STATUS;
    out->dlc = 8;

    torq = nag_clamp_torque(torq);   // ±1.8 Nm safety cap (#122)
    out->data[0] = frame->data[0];
    out->data[1] = frame->data[1];
    out->data[SIG_EPAS_TORQUE_HIGH_BYTE] =
        (frame->data[SIG_EPAS_TORQUE_HIGH_BYTE] & SIG_EPAS_TORQUE_HIGH_KEEP_MASK) |
        (uint8_t)((torq >> SIG_EPAS_TORQUE_HIGH_SHIFT) &
                  SIG_EPAS_TORQUE_HIGH_VALUE_MASK);
    out->data[SIG_EPAS_TORQUE_LOW_BYTE] = (uint8_t)(torq & SIG_EPAS_TORQUE_LOW_MASK);
    out->data[SIG_EPAS_HANDS_ON_BYTE] =
        (frame->data[SIG_EPAS_HANDS_ON_BYTE] & (uint8_t)(~SIG_EPAS_HANDS_ON_CLEAR_MASK)) |
        SIG_EPAS_HANDS_ON_SPOOF_VALUE;  // handsOnLevel = 1
    out->data[5] = frame->data[5];

    // counter+1: lower nibble of byte 6
    uint8_t cnt = (frame->data[SIG_EPAS_COUNTER_BYTE] & SIG_EPAS_COUNTER_MASK);
    cnt = (cnt + 1u) & SIG_EPAS_COUNTER_MASK;
    out->data[SIG_EPAS_COUNTER_BYTE] =
        (frame->data[SIG_EPAS_COUNTER_BYTE] & SIG_EPAS_COUNTER_KEEP_MASK) | cnt;

    // Checksum (shared impl)
    out->data[7] = tesla_additive_checksum(CAN_ID_EPAS_STATUS, out->data, 7);

    state->nag_echo_count++;
    state->nag_suppressed = true;
    return true;
}

void fsd_handle_epas_status(FSDState *state, const CanFrame *frame) {
    if (frame->dlc <= SIG_EPAS_TORQUE_LOW_BYTE) return;

    uint16_t raw_torque =
        ((uint16_t)(frame->data[SIG_EPAS_TORQUE_HIGH_BYTE] &
                    SIG_EPAS_TORQUE_HIGH_VALUE_MASK) << SIG_EPAS_TORQUE_HIGH_SHIFT) |
        (uint16_t)(frame->data[SIG_EPAS_TORQUE_LOW_BYTE] & SIG_EPAS_TORQUE_LOW_MASK);

    state->torsion_bar_torque_nm =
        (float)raw_torque * SIG_EPAS_TORQUE_SCALE_NM + SIG_EPAS_TORQUE_OFFSET_NM;
    state->torsion_bar_torque_seen = true;
}

// Soft-Engage gate — mirror of the Flipper fsd_soft_engage_allows (#108). No
// 0x129 on this tap: latch (AP-First-only). 0x129 present but no fresh valid
// angle: hold.
bool fsd_soft_engage_allows(FSDState *state, uint32_t now_ms) {
    if (!state->soft_engage) return true;
    if (state->soft_engage_latched) return true;
    if (!state->steering_angle_seen) {
        state->soft_engage_latched = true;
        return true;
    }
    if (!fsd_steer_known(state, now_ms)) return false;
    float a = state->steering_angle_deg;
    if (a < 0.0f) a = -a;
    if (a > SOFT_ENGAGE_ANGLE_DEG) return false;   // turning — hold activation
    state->soft_engage_latched = true;             // centred — begin and latch
    return true;
}

// Abort Guard (#108) — mirror of the shared fsd_handler.c.
void fsd_abort_guard_update(FSDState *state) {
    if (!state->abort_guard) return;
    if (state->das_ap_state < 2u) {
        state->abort_guard_latched = false;          // clean disengage re-arms
    } else if (state->das_ap_state == DAS_APSTATE_ABORTING ||
               state->das_ap_state == DAS_APSTATE_ABORTED) {
        state->abort_guard_latched = true;           // abort seen -> suppress injection
    }
}

bool fsd_abort_guard_allows(const FSDState *state) {
    return !(state->abort_guard && state->abort_guard_latched);
}

// DI_speed (0x257): DI_vehicleSpeed bit12|12 LE, factor 0.08, offset -40 kph.
// Read-only — feeds the Autopark release gate (#180). Mirrors the Flipper
// fsd_handle_di_speed decode; sets speed_seen (the caller stamps last_speed_tick_ms).
void fsd_handle_di_speed(FSDState *state, const CanFrame *frame) {
    if (frame->dlc < 4) return;
    uint16_t raw = (uint16_t)(((uint16_t)frame->data[2] << 4) | (frame->data[1] >> 4));
    float kph = (float)raw * 0.08f - 40.0f;
    state->vehicle_speed_kph = kph < 0.0f ? 0.0f : kph;
    state->di_speed_raw = raw;   // signed speed for the Acceleration Mode standstill gate (#211)
    state->ui_speed = frame->data[3];
    state->speed_seen = true;
}

// Performance read-out: feed the timers and est. G only a valid speed. SNA (raw
// 4095) decodes to 287.6 km/h and would lock 0-50 / 0-60 mph / 0-100 at once.
void fsd_perf_on_speed(FSDState *state, uint32_t now_ms) {
    if (state->di_speed_raw > SIG_DI_SPEED_RAW_MAX_VALID) return;
    fsd_perf_update(&state->perf, state->vehicle_speed_kph, now_ms);
}

// SCCM_steeringAngleSensor (0x129): SCCM_steeringAngle 16|14 (0.1, -819.2) deg,
// used only while SCCM_steeringAngleValidity (30|2) is VALID — fsd_steer.h.
void fsd_handle_steering_angle(FSDState *state, const CanFrame *frame, uint32_t now_ms) {
    fsd_steer_update(state, frame->data, frame->dlc, now_ms);
}

void fsd_handle_esp_status(FSDState *state, const CanFrame *frame) {
    if (frame->dlc <= SIG_ESP_DRIVER_BRAKE_BYTE) return;
    uint8_t brake =
        (frame->data[SIG_ESP_DRIVER_BRAKE_BYTE] >> SIG_ESP_DRIVER_BRAKE_SHIFT) &
        SIG_ESP_DRIVER_BRAKE_MASK;
    state->driver_brake_applied = brake >= SIG_ESP_DRIVER_BRAKE_APPLYING;
    state->brake_status_seen = true;
}

// ── BMS read-only parsers ─────────────────────────────────────────────────────

void fsd_handle_bms_hv(FSDState *state, const CanFrame *frame) {
    if (frame->dlc < 4) return;
    // Voltage: uint16 little-endian bytes 1:0, LSB = 0.01 V
    uint16_t raw_v = ((uint16_t)frame->data[SIG_BMS_VOLTAGE_H_BYTE] << 8) |
                     frame->data[SIG_BMS_VOLTAGE_L_BYTE];
    // Current: int16 little-endian bytes 3:2, LSB = 0.1 A (signed)
    int16_t raw_i = (int16_t)(((uint16_t)frame->data[SIG_BMS_CURRENT_H_BYTE] << 8) |
                              frame->data[SIG_BMS_CURRENT_L_BYTE]);
    state->pack_voltage_v = raw_v * SIG_BMS_VOLTAGE_SCALE;
    state->pack_current_a = raw_i * SIG_BMS_CURRENT_SCALE;
    state->bms_seen = true;
}

// SOC: BMS_socUI, bit 10|10, 0.1 %, refused above 100 (fsd_logic/fsd_bms.h,
// shared with the Flipper). Not the car's screen figure: that is 0x33A below.
void fsd_handle_bms_soc(FSDState *state, const CanFrame *frame) {
    fsd_bms_soc_update(state, frame->data, frame->dlc);
}

// Car-displayed SOC (0x33A UI_range, bit 20, 7 bits, #251): read-only, kept apart
// from soc_percent (0x292) — fsd_logic/fsd_bms.h.
void fsd_handle_ui_range(FSDState *state, const CanFrame *frame) {
    fsd_bms_ui_soc_update(state, frame->data, frame->dlc);
}

// Pack temperature: byte4/byte5 − 40 °C, layout unconfirmed, plausibility-gated
// (fsd_logic/fsd_bms.h, shared with the Flipper).
void fsd_handle_bms_thermal(FSDState *state, const CanFrame *frame, uint32_t now_ms) {
    fsd_bms_thermal_update(state, frame->data, frame->dlc, now_ms);
}

// ── Wheel-speeds read-only parser (0x175 ESP_wheelSpeeds, Party CAN) ──────────
// Four 13-bit LE fields in the 64-bit data word, factor 0.04 km/h. Read-only;
// feeds the dashboard wheel-slip read-out. The frame carries a CRC we don't
// model, so instead of a checksum we drop any sample with a field at/above the
// full-scale SNA value — a cheap plausibility gate for a display metric.
void fsd_handle_wheel_speeds(FSDState *state, const CanFrame *frame) {
    if (frame->dlc < 6) return;
    uint64_t w = 0;
    for (int i = 0; i < 8; i++) w |= (uint64_t)frame->data[i] << (8 * i);
    uint16_t fl = (uint16_t)((w >> SIG_ESP_WHEELSPD_FL_SHIFT) & SIG_ESP_WHEELSPD_MASK);
    uint16_t fr = (uint16_t)((w >> SIG_ESP_WHEELSPD_FR_SHIFT) & SIG_ESP_WHEELSPD_MASK);
    uint16_t rl = (uint16_t)((w >> SIG_ESP_WHEELSPD_RL_SHIFT) & SIG_ESP_WHEELSPD_MASK);
    uint16_t rr = (uint16_t)((w >> SIG_ESP_WHEELSPD_RR_SHIFT) & SIG_ESP_WHEELSPD_MASK);
    float fl_k = fl * SIG_ESP_WHEELSPD_SCALE, fr_k = fr * SIG_ESP_WHEELSPD_SCALE;
    float rl_k = rl * SIG_ESP_WHEELSPD_SCALE, rr_k = rr * SIG_ESP_WHEELSPD_SCALE;
    if (fl_k >= SIG_ESP_WHEELSPD_MAX_KPH || fr_k >= SIG_ESP_WHEELSPD_MAX_KPH ||
        rl_k >= SIG_ESP_WHEELSPD_MAX_KPH || rr_k >= SIG_ESP_WHEELSPD_MAX_KPH) return;
    state->wheel_speed_fl_kph = fl_k;
    state->wheel_speed_fr_kph = fr_k;
    state->wheel_speed_rl_kph = rl_k;
    state->wheel_speed_rr_kph = rr_k;
    state->wheel_speed_seen = true;
}

// ── Precondition trigger ──────────────────────────────────────────────────────

void fsd_build_precondition_frame(CanFrame *frame) {
    memset(frame, 0, sizeof(CanFrame));
    frame->id  = CAN_ID_TRIP_PLANNING;
    frame->dlc = 8;
    // byte0: bit0 = tripPlanningActive, bit2 = requestActiveBatteryHeating
    frame->data[SIG_TRIP_PLANNING_FLAGS_BYTE] = SIG_TRIP_PLANNING_PRECONDITION;
}

// ── TLSSC Restore (0x331) ─────────────────────────────────────────────────────

bool fsd_handle_tlssc_restore(FSDState *state, CanFrame *frame) {
    if (!state->tlssc_restore) return false;
    if (frame->dlc < 1) return false;

    uint8_t original = frame->data[SIG_DAS_AP_CONFIG_TIER_BYTE];
    uint8_t modified = (original & SIG_DAS_AP_CONFIG_KEEP_MASK) |
                       SIG_DAS_AP_CONFIG_SELF_DRIVING;

    if (modified == original) return false;

    frame->data[SIG_DAS_AP_CONFIG_TIER_BYTE] = modified;
    state->tlssc_restore_count++;
    return true;
}

// TLSSC No-Reboot: cache the SELF_DRIVING form of a received 0x331 so it can be
// replayed on the next boot/wake. Runs on every received 0x331 while no-reboot is
// on, independently of the live TLSSC Restore toggle, so a cache exists even when
// restore is off. Returns true when the cached bytes changed (caller persists).
bool fsd_tlssc_cache_update(FSDState *state, const CanFrame *frame) {
    if (!state->tlssc_no_reboot) return false;
    if (frame->dlc < 1 || frame->dlc > 8) return false;

    uint8_t next[8] = {0};
    for (uint8_t i = 0; i < frame->dlc; i++) next[i] = frame->data[i];
    // Force tier = SELF_DRIVING, same transform as the live restore.
    next[SIG_DAS_AP_CONFIG_TIER_BYTE] =
        (next[SIG_DAS_AP_CONFIG_TIER_BYTE] & SIG_DAS_AP_CONFIG_KEEP_MASK) |
        SIG_DAS_AP_CONFIG_SELF_DRIVING;

    bool changed = (state->tlssc_cache_dlc != frame->dlc);
    for (uint8_t i = 0; i < frame->dlc && !changed; i++)
        if (state->tlssc_cache[i] != next[i]) changed = true;
    if (!changed) return false;

    for (uint8_t i = 0; i < 8; i++) state->tlssc_cache[i] = next[i];
    state->tlssc_cache_dlc = frame->dlc;
    return true;
}

static void fsd_handle_das_status_common(FSDState *state, const CanFrame *frame) {
    if (frame->dlc != CAN_FRAME_MAX_DATA_LEN) return;

    state->das_speed_limit_1 = frame->data[SIG_DAS_SPEED_LIMIT_BYTE_1];
    state->das_speed_limit_2 = frame->data[SIG_DAS_SPEED_LIMIT_BYTE_2];
    uint8_t vision_raw =
        frame->data[SIG_DAS_VISION_SPEED_LIMIT_BYTE] & SIG_DAS_VISION_SPEED_LIMIT_MASK;
    if (vision_raw != 0u && vision_raw != SIG_DAS_VISION_SPEED_LIMIT_NONE) {
        state->vision_speed_limit_kph =
            (float)vision_raw * SIG_DAS_VISION_SPEED_LIMIT_SCALE_KPH;
        state->speed_limit_kph = state->vision_speed_limit_kph;
        state->speed_limit_source = SpeedLimitSource_Vision;
        state->speed_limit_seen = true;
    }

    // DAS_autopilotHandsOnState: byte5 bits[5:2].
    state->das_hands_on_state =
        (frame->data[SIG_DAS_HANDS_ON_STATE_BYTE] >> SIG_DAS_HANDS_ON_STATE_SHIFT) &
        SIG_DAS_HANDS_ON_STATE_MASK;
    state->das_lane_change_state = frame->data[SIG_DAS_LANE_CHANGE_STATE_BYTE];
    state->das_counter = frame->data[SIG_DAS_COUNTER_BYTE];
    state->das_checksum = frame->data[SIG_DAS_CHECKSUM_BYTE];
    state->das_seen = true;
    state->ap_ready = state->das_ap_state == 2u;
}

// ── DAS status — nag killer gating / AP active status ────────────────────────

void fsd_handle_das_status_hw3(FSDState *state, const CanFrame *frame) {
    if (frame->dlc != CAN_FRAME_MAX_DATA_LEN) return;

    // Legacy/HW3 0x399 layout: DAS_autopilotState is byte0 low nibble.
    state->das_ap_state =
        frame->data[SIG_DAS_HW3_AP_STATE_BYTE] & SIG_DAS_HW3_AP_STATE_MASK;
    // Engaged = 3..6, not == 3: cars whose steady engaged state is 6 (newer fw)
    // reported ap_active=false the whole drive under the old == 3 (#108).
    state->ap_active = fsd_das_state_engaged(state->das_ap_state);
    // DAS_autopark bits: byte3 bits0-2 (same positions on 0x39B) (#180).
    fsd_autopark_parse(state, frame->data[SIG_DAS_AUTOPARK_BYTE]);
    fsd_handle_das_status_common(state, frame);
}

void fsd_handle_das_status_hw4(FSDState *state, const CanFrame *frame) {
    if (frame->dlc != CAN_FRAME_MAX_DATA_LEN) return;

    // HW4/Highland 0x39B: DAS_autopilotState = byte0 low nibble (opendbc party
    // tesla_model3_party.dbc BO_923, DAS_autopilotState = bit 0|4). byte1 is
    // DAS_fusedSpeedLimit etc, NOT AP state — the old byte1[7:4] decode read the
    // fusedSpeedLimit MSB, wrong on every real car we have (#163/#116/#177).
    state->das_ap_state =
        frame->data[SIG_DAS_HW3_AP_STATE_BYTE] & SIG_DAS_HW3_AP_STATE_MASK;
    state->ap_active = fsd_das_state_engaged(state->das_ap_state);  // engaged = 3..6
    // DAS_autopark bits: byte3 bits0-2 (#180).
    fsd_autopark_parse(state, frame->data[SIG_DAS_AUTOPARK_BYTE]);
    fsd_handle_das_status_common(state, frame);
    state->das_hw4_status_seen = true;
}

// Signal Map watchdog (#100): a configured DAS id that never shows up on the
// tapped bus silently pauses the nag killer (fsd_das_ctx_fresh fails closed).
bool fsd_signal_map_das_missing(const FSDState *state, uint32_t now_ms) {
    if (state->cfg_das_id == 0) return false;             // auto mode
    if (now_ms <= SIGNAL_MAP_DAS_MISS_MS) return false;   // boot grace
    if (state->das_ctx_seen_ms != 0 &&
        (uint32_t)(now_ms - state->das_ctx_seen_ms) <= SIGNAL_MAP_DAS_MISS_MS)
        return false;                                     // seen recently
    return true;
}

// HW4 0x399 hands-on fallback — for HW4 trims that never broadcast 0x39B
// (observed on a Juniper RWD, Bus 6, #100). 0x399 carries the hands-on field in
// the same byte5[5:2] slot (verified against a captured nag run: 1→2→3 as the
// visual nag escalates). Reads ONLY that field — not das_ap_state — because the
// HW4 0x399 byte0 layout is unconfirmed (0x399 is the ISA chime there). Call
// only when das_hw4_status_seen is false.
void fsd_handle_das_handsonly_399(FSDState *state, const CanFrame *frame) {
    if (frame->dlc < 6) return;
    state->das_hands_on_state =
        (frame->data[SIG_DAS_HANDS_ON_STATE_BYTE] >> SIG_DAS_HANDS_ON_STATE_SHIFT) &
        SIG_DAS_HANDS_ON_STATE_MASK;
    state->das_seen = true;
}

static bool action_pulse_due(uint32_t now_ms, uint32_t last_ms) {
    return last_ms == 0u || (uint32_t)(now_ms - last_ms) > 300u;
}

static bool gear_pos_is_up(uint8_t pos) {
    return pos == SIG_GEAR_LEVER_HALF_UP || pos == SIG_GEAR_LEVER_FULL_UP;
}

static bool gear_pos_is_down(uint8_t pos) {
    return pos == SIG_GEAR_LEVER_HALF_DOWN || pos == SIG_GEAR_LEVER_FULL_DOWN;
}

static bool gear_same_direction(uint8_t a, uint8_t b) {
    return (gear_pos_is_up(a) && gear_pos_is_up(b)) ||
           (gear_pos_is_down(a) && gear_pos_is_down(b));
}

static uint8_t gear_stronger_pos(uint8_t current, uint8_t next) {
    if (current == SIG_GEAR_LEVER_CENTER) return next;
    if (!gear_same_direction(current, next)) return next;
    if (next == SIG_GEAR_LEVER_FULL_UP || next == SIG_GEAR_LEVER_FULL_DOWN) return next;
    return current;
}

static void emit_gear_lever_action(FSDState *state, uint8_t pos, uint32_t now_ms) {
    if (pos == SIG_GEAR_LEVER_FULL_UP &&
        action_pulse_due(now_ms, state->stalk_full_up_ms)) {
        state->stalk_full_up_ms = now_ms;
    }
}

void fsd_handle_gear_lever(FSDState *state, const CanFrame *frame, uint32_t now_ms) {
    static bool active = false;
    static uint8_t best_pos = SIG_GEAR_LEVER_CENTER;
    static uint32_t last_seen_ms = 0;

    if (frame->dlc < 2) return;

    uint8_t pos =
        (frame->data[SIG_GEAR_LEVER_POS_BYTE] >> SIG_GEAR_LEVER_POS_SHIFT) &
        SIG_GEAR_LEVER_POS_MASK;

    if (pos > SIG_GEAR_LEVER_FULL_DOWN) return;

    if (active && last_seen_ms != 0u && (uint32_t)(now_ms - last_seen_ms) > 500u) {
        emit_gear_lever_action(state, best_pos, last_seen_ms);
        active = false;
        best_pos = SIG_GEAR_LEVER_CENTER;
    }

    if (pos == SIG_GEAR_LEVER_CENTER) {
        if (active) {
            emit_gear_lever_action(state, best_pos, now_ms);
            active = false;
            best_pos = SIG_GEAR_LEVER_CENTER;
        }
        return;
    }

    if (!active || !gear_same_direction(best_pos, pos)) {
        if (active) emit_gear_lever_action(state, best_pos, last_seen_ms);
        active = true;
        best_pos = pos;
    } else {
        best_pos = gear_stronger_pos(best_pos, pos);
    }
    last_seen_ms = now_ms;
}

void fsd_handle_ui_map_data(FSDState *state, const CanFrame *frame, uint32_t now_ms) {
    if (frame->dlc < 2) return;
    uint8_t raw =
        frame->data[SIG_UI_MAP_SPEED_LIMIT_BYTE] & SIG_UI_MAP_SPEED_LIMIT_MASK;
    if (raw == SIG_UI_MAP_SPEED_LIMIT_UNKNOWN ||
        raw == SIG_UI_MAP_SPEED_LIMIT_UNLIMITED ||
        raw == SIG_UI_MAP_SPEED_LIMIT_SNA) {
        return;
    }

    if (raw == 1u) {
        state->map_speed_limit_kph = 5.0f;
    } else if (raw == SIG_UI_MAP_SPEED_LIMIT_7_KPH) {
        state->map_speed_limit_kph = 7.0f;
    } else {
        state->map_speed_limit_kph = (float)(raw - 1u) * 5.0f;
    }
    state->speed_limit_kph = state->map_speed_limit_kph;
    state->speed_limit_source = SpeedLimitSource_Map;
    state->speed_limit_seen = true;
    state->speed_limit_last_ms = now_ms;
}

void fsd_handle_das_status2(FSDState *state, const CanFrame *frame, uint32_t now_ms) {
    if (frame->dlc < 2) return;
    uint16_t raw =
        ((uint16_t)(frame->data[SIG_DAS_ACC_SPEED_LIMIT_HIGH_BYTE] &
                    SIG_DAS_ACC_SPEED_LIMIT_HIGH_MASK) << 8) |
        frame->data[SIG_DAS_ACC_SPEED_LIMIT_LOW_BYTE];
    if (raw == SIG_DAS_ACC_SPEED_LIMIT_NONE || raw == SIG_DAS_ACC_SPEED_LIMIT_SNA) return;

    float kph = (float)raw * SIG_DAS_ACC_SPEED_LIMIT_SCALE_MPH * MPH_TO_KPH;
    state->acc_speed_limit_kph = kph;
    if (!state->speed_limit_seen || state->speed_limit_source == SpeedLimitSource_None) {
        state->speed_limit_kph = kph;
        state->speed_limit_source = SpeedLimitSource_Acc;
        state->speed_limit_seen = true;
        state->speed_limit_last_ms = now_ms;
    }
}

void fsd_handle_das_control(FSDState *state, const CanFrame *frame) {
    if (frame->dlc < 2) return;
    uint16_t raw =
        ((uint16_t)(frame->data[SIG_DAS_CONTROL_SET_SPEED_HIGH_BYTE] &
                    SIG_DAS_CONTROL_SET_SPEED_HIGH_MASK) << 8) |
        frame->data[SIG_DAS_CONTROL_SET_SPEED_LOW_BYTE];
    if (raw == SIG_DAS_CONTROL_SET_SPEED_SNA) return;

    state->cruise_set_speed_kph = (float)raw * SIG_DAS_CONTROL_SET_SPEED_SCALE_KPH;
    state->cruise_set_speed_seen = true;
}

void fsd_handle_vcfront_lighting(FSDState *state, const CanFrame *frame) {
    if (frame->dlc < 1) return;
    uint8_t left_request =
        (frame->data[0] >> SIG_VCFRONT_INDICATOR_LEFT_SHIFT) & SIG_VCFRONT_INDICATOR_MASK;
    uint8_t right_request =
        (frame->data[0] >> SIG_VCFRONT_INDICATOR_RIGHT_SHIFT) & SIG_VCFRONT_INDICATOR_MASK;

    state->left_turn_active = left_request != SIG_VCFRONT_INDICATOR_OFF;
    state->right_turn_active = right_request != SIG_VCFRONT_INDICATOR_OFF;
    state->left_turn_status_seen = true;
    state->right_turn_status_seen = true;
    state->turn_status_seen = true;
}

bool fsd_build_gear_lever_frame(CanFrame *frame, uint8_t gear_pos, uint8_t counter) {
    static const uint8_t NEUTRAL_CRC_BY_COUNTER[16] = {
        0x46u, 0x44u, 0x52u, 0x6Du, 0x43u, 0x41u, 0xDDu, 0xF9u,
        0x4Cu, 0xA5u, 0xF6u, 0x8Cu, 0x49u, 0x2Fu, 0x31u, 0x3Bu,
    };
    static const uint8_t POSITION_CRC_XOR[5] = {
        0x00u, // center
        0xE0u, // half up
        0xEFu, // full up
        0x0Fu, // half down
        0xF1u, // full down
    };

    if (gear_pos > SIG_GEAR_LEVER_FULL_DOWN) return false;

    counter &= SIG_GEAR_LEVER_COUNTER_MASK;
    memset(frame, 0, sizeof(CanFrame));
    frame->id = CAN_ID_SCCM_RSTALK;
    frame->dlc = 3;
    frame->data[1] = (uint8_t)((gear_pos << SIG_GEAR_LEVER_POS_SHIFT) | counter);
    frame->data[2] = 0x00u;
    frame->data[0] = NEUTRAL_CRC_BY_COUNTER[counter] ^ POSITION_CRC_XOR[gear_pos];
    return true;
}

// ── Charge-port type (CP_status 0x25D, Vehicle CAN, #228) ────────────────────
// Read-only decode is always on; the rewrite is opt-in and goes through the
// standard transmit gate. The plug state comes out of the same frame we would
// copy, so it is never stale, and the rewrite is held unless that frame says the
// car is unplugged (fail closed on an unknown plug state). The 6-byte 0x25D on
// Party CAN decodes to nothing (dlc != 8). Idea + on-car validation:
// @Tesla234987234sdf, discussion #228.
bool fsd_handle_cp_type_rewrite(FSDState *state, CanFrame *frame, uint32_t now_ms) {
    if (frame->dlc != 8) return false;   // short / 6-byte 0x25D: not CP_status

    // Read-only decode (every mode, toggle-independent) so the dashboard shows
    // the car's own charge-port type and plug state.
    state->cp_type        = fsd_cp_type_value(frame->data[0]);
    state->cp_plug_state  = (uint8_t)fsd_cp_plug_state(frame->data);
    state->cp_status_seen = true;
    state->cp_status_ms   = now_ms;

    if (!state->cp_type_eu_rewrite || !fsd_can_transmit(state)) return false;
    // Only a genuine US-type frame is eligible — never echo an already-EU frame
    // or touch a non-US variant.
    if (!fsd_cp_type_rewrite_eligible(frame->data, frame->dlc)) return false;
    // Plug guard: no rewrite while a cable is present / charging, and fail closed
    // when the plug state is unknown.
    if (state->cp_plug_state != FSD_CP_PLUG_UNPLUGGED) return false;

    frame->data[0] = fsd_cp_type_make_iec_ccs(frame->data[0]);
    return true;
}
