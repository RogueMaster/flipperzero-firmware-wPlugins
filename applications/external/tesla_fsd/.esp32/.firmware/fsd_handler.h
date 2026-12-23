#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "config.h"

// ── CAN frame ─────────────────────────────────────────────────────────────────
// Unified with the Flipper build: CanFrame is the shared CANFRAME
// (fsd_logic/fsd_types.h). Its anonymous unions expose id/dlc/data here and
// canId/data_lenght/buffer on the Flipper side over the same storage, so this
// firmware's existing frame.id / frame.dlc / frame.data accessors are unchanged.
#include "../../fsd_logic/fsd_types.h"
typedef CANFRAME CanFrame;

// ── Hardware version ──────────────────────────────────────────────────────────
// TeslaHWVersion and OpMode are defined in the shared fsd_types.h (included
// above). OpMode is numbered ListenOnly=0, Active=1, Service=2 — the
// ListenOnly/Active values match what this firmware already persists in NVS.

// ── Operation mode ────────────────────────────────────────────────────────────
// (OpMode: see fsd_types.h)

// ── Full FSD state (shared with the Flipper build) ────────────────────────────
#include "../../fsd_logic/fsd_state.h"
// DAS engaged helper + in-car Autopark TX pause (#180), shared header-only.
#include "../../fsd_logic/fsd_autopark.h"

// ── API ───────────────────────────────────────────────────────────────────────

/** Initialise state with safe defaults for a given HW version. */
void fsd_state_init(FSDState *state, TeslaHWVersion hw);

/** Update state for a newly detected HW version (preserves all settings). */
void fsd_apply_hw_version(FSDState *state, TeslaHWVersion hw);

/** Returns true if current state allows transmitting CAN frames. */
bool fsd_can_transmit(const FSDState *state);

/** AP-First stability window (ms): AP must hold engaged this long before AP/FSD/nag
 *  injection is allowed when ap_first is on. */
#define AP_FIRST_STABLE_MS 1000u

// Minimal Inject (#108): when ap_first_minimal is on, only this many AP-enable
// frames are injected at the start of each engagement, then injection stops until
// the car disengages — moving injection to engage onset and off the later abort
// edge. A few frames reliably trigger FSD; tunable. (Value matches fsd_logic.)
#define AP_MINIMAL_INJECT_FRAMES 5u

/** AP-First gate: true if injection is allowed now. When ap_first is off, always
 *  true. When on, requires das_ap_state >= 2 stable for AP_FIRST_STABLE_MS.
 *  now_ms = millis(); ap_unstable_tick_ms is stamped whenever das_ap_state < 2. */
bool fsd_ap_first_allows(const FSDState *state, uint32_t now_ms);

/** Soft Engage: |steering angle| within this of centre before activation begins. */
#define SOFT_ENGAGE_ANGLE_DEG 5.0f

// Nag burst/pause (#122): echo NAG_BURST_MS, rest NAG_PAUSE_MS — the rest period
// is the believed reason a TSL6P-style device evades stricter 14.x detection.
#define NAG_BURST_MS 1000u
#define NAG_PAUSE_MS 1500u
// Nag torque hard cap ±1.8 Nm (raw 1870..2230) — over ±1.8 Nm has been reported
// to trigger FSD disengagements during turns (#122).
#define NAG_TORQUE_RAW_MAX 2230
#define NAG_TORQUE_RAW_MIN 1870
// Configurable signal-mapping context freshness window (#122).
#define NAG_CTX_FRESH_MS 1000u

// Signal Map watchdog (#100): when a DAS id is configured but the standard
// parsers are skipped, an id that never appears on the tapped bus silently
// pauses the nag killer (fsd_das_ctx_fresh fails closed). Surface it after this
// long without that id. Also the boot grace before the check can fire.
#define SIGNAL_MAP_DAS_MISS_MS 3000u

/** Apply configurable signal mapping (#122): extract DAS/steering from the
 *  user-configured positions when cfg_*_id is set, and stamp the freshness clock.
 *  Steering: cfg_steer_id 0x129 is decoded as SCCM_steeringAngleSensor
 *  (fsd_steer_update(), validity-aware), any other id as a signed 16-bit angle
 *  at bytes cfg_steer_hi / cfg_steer_lo, 0.1 deg per bit (hi == lo: not mapped). */
void fsd_apply_signal_config(FSDState *state, const CanFrame *frame, uint32_t now_ms);
/** True if the DAS context is fresh (auto mode always true; configured requires
 *  a cfg-DAS frame within NAG_CTX_FRESH_MS). */
bool fsd_das_ctx_fresh(const FSDState *state, uint32_t now_ms);
/** True when a Signal Map DAS id is configured but hasn't been seen within
 *  SIGNAL_MAP_DAS_MISS_MS (auto mode / boot grace return false). Pure — the
 *  caller owns the one-shot log + status flag (#100). */
bool fsd_signal_map_das_missing(const FSDState *state, uint32_t now_ms);

/** Soft-Engage gate (steer-jerk mitigation, #108). Returns true if injection may
 *  proceed: soft_engage off, already latched, wheel within SOFT_ENGAGE_ANGLE_DEG
 *  of centre, or no 0x129 ever seen (the last two latch it on). Holds while 0x129
 *  is present but no fresh valid angle is known. Mutates soft_engage_latched;
 *  reset it when AP drops. */
bool fsd_soft_engage_allows(FSDState *state, uint32_t now_ms);

// DAS_autopilotState: 2 = AVAILABLE (offered, not engaged), 3 = first genuinely
// engaged state. AP-First gates injection at >= ENGAGED so it never fires while
// AP is merely available (#108).
#define DAS_APSTATE_ENGAGED  3u
// Abort Guard (#108): DAS_autopilotState values meaning the car is aborting.
#define DAS_APSTATE_ABORTING 8u
#define DAS_APSTATE_ABORTED  9u

/** Abort-Guard latch maintenance — call once per RX frame after das_ap_state is
 *  updated. Sets abort_guard_latched on an abort state (8/9), clears it on a clean
 *  disengage (das_ap_state < 2). No-op when abort_guard is off. */
void fsd_abort_guard_update(FSDState *state);

/** Abort-Guard gate. Returns false (suppress injection) only when abort_guard is
 *  on AND an abort was latched this engagement. */
bool fsd_abort_guard_allows(const FSDState *state);

/** Parse DI_speed (0x257) -> vehicle_speed_kph / di_speed_raw / ui_speed / speed_seen (#180). */
void fsd_handle_di_speed(FSDState *state, const CanFrame *frame);

/** Feed the just-parsed 0x257 speed to the Performance read-out (fsd_perf.h),
 *  skipping SNA / above-max-valid raw values. */
void fsd_perf_on_speed(FSDState *state, uint32_t now_ms);

/** Parse SCCM_steeringAngleSensor (0x129) -> steering_angle_deg + validity/freshness
 *  (fsd_logic/fsd_steer.h). */
void fsd_handle_steering_angle(FSDState *state, const CanFrame *frame, uint32_t now_ms);

/** Read GTW_carConfig (0x398) to detect HW version.
 *  Returns TeslaHW_Unknown if frame is not 0x398 or version unrecognised. */
TeslaHWVersion fsd_detect_hw_version(const CanFrame *frame);

/** Parse GTW_carState (0x318) — updates tesla_ota_in_progress. */
void fsd_handle_gtw_car_state(FSDState *state, const CanFrame *frame);

/** Parse DAS_followDistance (0x3F8) — updates speed_profile from stalk. */
void fsd_handle_follow_distance(FSDState *state, const CanFrame *frame);

/** Modify UI_driverAssistControl (0x3F8) — opt-in RHD driving-side override (#66).
 *  Returns true if frame was modified and should be re-sent. */
bool fsd_handle_driver_assist_override(FSDState *state, CanFrame *frame);

/** Modify UI_trackModeSettings (0x313) — adjustable Track Mode inject. Sets the
 *  request ON plus handling balance / stability / cooling and recomputes the
 *  additive checksum. Master opt-in (state->track_mode_inject). The byte6 counter
 *  is left untouched. Returns true if the frame was modified and should be re-sent. */
bool fsd_handle_track_mode_inject(FSDState *state, CanFrame *frame);

// Acceleration Mode override (#211): standstill = |DI_vehicleSpeed| at or under
// ACCEL_STANDSTILL_KPH from a 0x257 no older than ACCEL_CTX_FRESH_MS; with no
// usable speed, a fresh 0x118 DI_gear = P. Nothing fresh = not stopped.
#define ACCEL_STANDSTILL_KPH 1.0f
#define ACCEL_CTX_FRESH_MS   1000u

/** Parse DI_systemStatus (0x118) DI_gear for the Acceleration Mode standstill
 *  gate. Frames with a wrong DLC or bad checksum are ignored. Stamps
 *  last_gear_tick_ms = now_ms on a valid frame. Returns true if parsed. */
bool fsd_handle_di_gear(FSDState *state, const CanFrame *frame, uint32_t now_ms);

/** True when the car is known to be stopped (see ACCEL_STANDSTILL_KPH). Pure. */
bool fsd_accel_standstill(const FSDState *state, uint32_t now_ms);

/** Acceleration Mode override on UI_powertrainControl (0x334). Validates the
 *  frame (DLC 8, checksum, pedal map 0..2), records the car's own pedal map,
 *  updates the standstill latch and rewrites UI_pedalMap + checksum (counter
 *  kept) when the latched mode differs from the car's. Off, a blocked TX gate
 *  or a touchscreen change while moving drop to pass-through immediately.
 *  Returns true if the frame was modified and should be re-sent. */
bool fsd_handle_accel_mode(FSDState *state, CanFrame *frame, uint32_t now_ms);

/** Pedal map going out on 0x334 for the dashboard read-out: -1 before a valid
 *  0x334, the car's own map when passing through or TX is blocked. */
int fsd_accel_sent_map(const FSDState *state);

/** Modify DAS_autopilotControl (0x3FD) for HW3/HW4.
 *  Returns true if frame was modified and should be re-sent. */
bool fsd_handle_autopilot_frame(FSDState *state, CanFrame *frame);

/** Parse STW_ACTN_RQ (0x045) for Legacy stalk position → speed_profile. */
void fsd_handle_legacy_stalk(FSDState *state, const CanFrame *frame);

/** Modify DAS_autopilot (0x3EE) for Legacy/HW1/HW2.
 *  Returns true if frame was modified and should be re-sent. */
bool fsd_handle_legacy_autopilot(FSDState *state, CanFrame *frame);

/** Modify ISA speed limit frame (0x399, HW4 only) to suppress speed chime.
 *  Returns true if frame was modified and should be re-sent. */
bool fsd_handle_isa_speed_chime(CanFrame *frame);

/** Build an echo of EPAS3P_sysStatus (0x370) with counter+1 and handsOnLevel=1.
 *  Writes result into *out.  Returns true if echo should be sent. */
bool fsd_handle_nag_killer(FSDState *state, const CanFrame *frame, CanFrame *out,
                           uint32_t now_ms);

/** Parse EPAS3P_sysStatus (0x370) steering torque. */
void fsd_handle_epas_status(FSDState *state, const CanFrame *frame);

/** Parse ESP_status (0x145) brake pedal state. */
void fsd_handle_esp_status(FSDState *state, const CanFrame *frame);

/** Parse BMS_hvBusStatus (0x132) — updates pack_voltage_v / pack_current_a. */
void fsd_handle_bms_hv(FSDState *state, const CanFrame *frame);

/** Parse BMS_socStatus (0x292) — updates soc_percent from BMS_socUI (fsd_bms.h). */
void fsd_handle_bms_soc(FSDState *state, const CanFrame *frame);

/** Parse UI_range (0x33A) — ui_soc, the SOC on the car's own screen (#251).
 *  Leaves soc_percent (0x292) alone. */
void fsd_handle_ui_range(FSDState *state, const CanFrame *frame);

/** Parse BMS_thermalStatus (0x312) — updates batt_temp_min/max_c when plausible
 *  (fsd_logic/fsd_bms.h); now_ms stamps batt_temp_ms. */
void fsd_handle_bms_thermal(FSDState *state, const CanFrame *frame, uint32_t now_ms);

/** Parse ESP_wheelSpeeds (0x175, Party CAN) — updates the four wheel_speed_*_kph
 *  (read-only, feeds the dashboard wheel-slip read-out). */
void fsd_handle_wheel_speeds(FSDState *state, const CanFrame *frame);

/** Build a UI_tripPlanning (0x082) frame to trigger active battery heating. */
void fsd_build_precondition_frame(CanFrame *frame);

/** Handle CAN ID 0x331 — TLSSC Restore via DAS config spoof.
 *  Overwrites byte[0] lower 6 bits to 0x1B (SELF_DRIVING).
 *  Returns true if frame was modified and should be re-sent. */
bool fsd_handle_tlssc_restore(FSDState *state, CanFrame *frame);
bool fsd_tlssc_cache_update(FSDState *state, const CanFrame *frame);

/** Parse DAS_status from Legacy/HW3 0x399 — updates AP/speed/hands-on state. */
void fsd_handle_das_status_hw3(FSDState *state, const CanFrame *frame);

/** Parse DAS_status from HW4 0x39B — updates AP/speed/hands-on state. */
void fsd_handle_das_status_hw4(FSDState *state, const CanFrame *frame);

/** HW4 hands-on fallback: read only DAS_handsOnState (byte5[5:2]) from 0x399,
 *  for HW4 trims that never broadcast 0x39B. Call only when
 *  das_hw4_status_seen is false. Read-only, leaves das_ap_state untouched. */
void fsd_handle_das_handsonly_399(FSDState *state, const CanFrame *frame);

/** Parse GearLever / right stalk 0x229 for right-stalk detents. */
void fsd_handle_gear_lever(FSDState *state, const CanFrame *frame, uint32_t now_ms);

/** Parse UI_driverAssistMapData 0x238 map/location speed limit. */
void fsd_handle_ui_map_data(FSDState *state, const CanFrame *frame, uint32_t now_ms);

/** Parse DAS_status2 0x389 ACC speed-limit readback. */
void fsd_handle_das_status2(FSDState *state, const CanFrame *frame, uint32_t now_ms);

/** Parse DAS_control 0x2B9 cruise/AP set speed. */
void fsd_handle_das_control(FSDState *state, const CanFrame *frame);

/** Parse VCFRONT_lighting 0x3F5 turn signal request state. */
void fsd_handle_vcfront_lighting(FSDState *state, const CanFrame *frame);

/** Build GearLever / right stalk 0x229 with rolling counter and CRC byte. */
bool fsd_build_gear_lever_frame(CanFrame *frame, uint8_t gear_pos, uint8_t counter);

/** Charge-port type (0x25D CP_status, Vehicle CAN, #228). Read-only decode runs
 *  in every mode: an 8-byte frame updates cp_type / cp_plug_state / cp_status_seen
 *  and stamps cp_status_ms with now_ms, so the dashboard shows what the car
 *  reports and when it stopped reporting it. When cp_type_eu_rewrite is on and
 *  TX is allowed, a US-type frame (CP_type 0) that is unplugged is rewritten to
 *  IEC_CCS in place and the function returns true so the caller re-sends it on
 *  the bus it arrived on; the caller counts it in cp_type_tx_count once the send
 *  has gone out. Returns false (no rewrite) for a short/6-byte 0x25D, a
 *  frame already EU or any non-US type, or any plug state other than unplugged
 *  (fail closed). Source: fsd_logic/fsd_cp_status.h. */
bool fsd_handle_cp_type_rewrite(FSDState *state, CanFrame *frame, uint32_t now_ms);
