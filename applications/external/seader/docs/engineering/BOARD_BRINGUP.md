# Board bring-up

How Seader powers, identifies and talks to each supported board, what the Flipper can
observe and set while doing it, and why each wait exists. Every rule is marked **measured**
(seen on a bench, with the capture or note it came from) or **inferred** (read from design
files, datasheets or firmware source and not yet confirmed on hardware).

The decisions live in `board_bringup_logic.c` and `ccid_logic.c`, which the host tests run
against simulated boards (`lib/host_tests/test_board_bringup.c`). The hardware half is the
`plugin_board_bringup` plugin, loaded for one bring-up and unloaded again.

## Supported combinations

| Board | SAM + UHF | UHF, no SAM | SAM, no UHF | SAM in slot 1 | SAM in slot 2 |
|---|---|---|---|---|---|
| Flippermeister | yes | yes | yes | yes | yes |
| SAMAdams V2 | n/a | n/a | yes | yes | n/a |
| NARD, Smart Card 2 Click | n/a | n/a | yes | yes | yes |

"UHF, no SAM" offers Read EPC, Read TID, Scan UHF and UHF Settings from the missing-SAM
screen. Read SIO and relock need the SAM and are not offered.

## The boards

All facts here are **inferred** from the published design files unless noted. The production
Flippermeister sold by RRG may differ from the published KiCad revisions.

### Flippermeister (SAM bridge plus M100 UHF module)

- **Power.** Flipper pin 1 (5 V) feeds the SEC1210 bridge and the UHF connector directly.
  Nothing gates it. On battery the 5 V pin is dead until an app asks the power service for
  it; with a USB cable in, the cable feeds it.
- **PC3** reaches only the UHF module's enable pin, through a slide switch (V1.1) or a
  three-pad jumper joining PC3, EN and 3.3 V (V2.x). How a given PCB came out decides whether
  PC3 switches the module, does nothing (EN strapped to 3.3 V), or is itself tied to 3.3 V.
  **With all three pads joined, driving PC3 low shorts the 3.3 V rail.**
- **Bridge reset.** The SEC1210 reset is an RC (100 kΩ, 0.1 µF) from its own supply. It
  fires only when that supply falls to about 0.1 V. A brief dip does not reset the bridge;
  only a real collapse of the rail does.
- **Straps.** PA4 has 10 kΩ to 3.3 V, readable with the 5 V rail off.
- **Slots.** Two.
- **V2.6.0** reverses the UHF cable pinout relative to earlier revisions.

What the firmware learns: PA4 high means a UHF carrier. PC3 read through a pull-down before
power says whether it is tied to 3.3 V. Whether PC3 actually switches the module can only be
learned by asking the module for its version with PC3 low.

### SAMAdams V2 (SAM bridge only)

- **Power.** Fed from the Flipper's 3.3 V pin through a TPS25221 limiter and its own boost
  converter. It never uses the 5 V pin, so it needs no 5 V request and its bridge is powered
  whenever the Flipper is on. Seader cannot power-cycle it.
- **PC3.** Not connected.
- **Straps.** PC0 high (the bridge drives its UART line), PA4 low.
- **Slots.** One.

What the firmware learns: PC0 high with PA4 low and the 5 V rail down means a self-powered
SAM board. It asks for no 5 V, and "Power Lost" is never raised for it.

### NARD and Smart Card 2 Click (SAM bridge only)

- **Power.** 5 V pin, as the Flippermeister.
- **PC3.** Not connected. **Straps.** None with the rail down: the board reads as nothing
  until 5 V is up, then PC1/PC0 go high.
- **Slots.** Two.

What the firmware learns: "nothing on the straps" is never a reason to stop. The rail goes
up and the straps are read again.

## What the Flipper can observe

| Source | What it tells | Caveat |
|---|---|---|
| Strap PA4, PC1, PC0 through a pull-down | Board class | PC1/PC0 must be free of the UART; read before and after power |
| PC3 through a pull-down, rail down | PC3 is tied to 3.3 V | Says nothing about EN strapped high with PC3 left open |
| Charger `0x0B` VBUS_STAT (bits 7:5), `111` = boost | The boost converter is running | **Inferred**; compare with a meter (below) |
| Charger `0x0B` PG_STAT (bit 2) | A cable is feeding the 5 V pin | |
| Charger `0x11` VBUS_GD (bit 7), VBUSV (bits 6:0, 2600 mV + 100 mV per count) | Rail voltage with a cable in | Read as zero while boosting on a Flippermeister (**measured**), so it says nothing about the rail on battery. Converted about once a second. The firmware's own `furi_hal_power_get_usb_voltage` returns 0 unless VBUS_GD |
| Charger `0x0E` BATV, `0x0F` SYSV (2304 mV + 20 mV per count) | Battery sag under load | Exerciser only |
| `power_is_otg_enabled` | The power service still holds a 5 V request | The service drops the request when the boost faults: this is how Seader sees a fault |
| First valid CCID frame from the bridge | The bridge has power and is running | The only proof of the rail that does not rest on the charger |
| M100 version reply | A UHF module is attached and enabled | 500 ms after enable, up to three tries (**measured**) |

The charger is a BQ25896 at I2C address `0xD6` on `furi_hal_i2c_handle_power`.

**Not read:** charger `0x0C`. Its BOOST_FAULT bit clears when read and the power service
depends on seeing it. Seader used to read it every 500 ms and discard it; it no longer does.
(The Hardware Exerciser's `board-snapshot` still does, which is acceptable for a bench tool.)

## What the Flipper can set

| Control | Effect | Used |
|---|---|---|
| `power_enable_otg` | Asks the power service for 5 V on pin 1 | Yes, unless a cable feeds the pin or the board is self-powered |
| PC3 output | UHF module enable, where the PCB connects it | High for a UHF feature, low otherwise, only where it is not tied to 3.3 V |
| PC1/PC0 analog vs UART (`furi_hal_serial_disable_direction` / `enable_direction`) | Stops the Flipper back-feeding an unpowered bridge through its UART lines | Floating whenever the rail is being taken away or brought up |
| Charger `0x0A` BOOSTV (4.55 to 5.51 V), BOOST_LIM, PFM_OTG_DIS | Boost voltage and current limit | No. The firmware rewrites it from a shadow copy on every 5 V request |
| Charger `0x02` BOOST_FREQ, `0x03` MIN_VBAT_SEL | Boost frequency, exit threshold | No |

Register writes stay out of the code until bench data shows one is needed.

## The state machine

Bring-up runs once at app start, before the UART owns PC1/PC0, and again on the worker
thread for a retry. The SAM search runs on the UART thread, which owns the CCID state.

1. **Float the SAM lines.** PC1/PC0 analog.
2. **Recover only** (Retry, power loss, or a silent bridge), and only when Seader made the
   5 V request and no cable is in at that moment (another app's request is left alone): drop the 5 V request and wait until the charger
   reads 0 V, no less than 1500 ms and no more than 3000 ms. With a cable in, or on a
   self-powered board, the rail cannot be taken away and this step is skipped.
3. **Cold straps.** PA4, PC1, PC0 and PC3 with the rail as found. PC3 high with the rail
   down marks it as tied to 3.3 V: it is never driven low afterwards.
4. **Rail.**
   - Self-powered board (cold SAM-only straps, charger answering, no 5 V): ask for nothing.
   - Otherwise drive PC3 low where allowed, request 5 V if nobody has, and either wait 50 ms
     (rail already live) or poll the charger every 25 ms and go on 250 ms after its status
     reports boost or a cable, or after 1000 ms if it never does.
   - The power service dropped the request: stop with **Board Fault**.
   - The charger answers but reports no 5 V: record **No 5V** and ask the bridge anyway.
5. **Warm straps.** Read again; a board that showed nothing cold shows itself now. The
   class is refreshed on every run.
6. **Attach the SAM lines** and report "power ready, not yet validated".
7. **Slot search** (UART thread). Slot 1, then slot 2. A slot that is empty, mute after a
   cold reset, faulted, or holds an unknown card moves the search on. Only if every slot was
   empty is there a second pass, 100 ms later. A SAM in either slot ends the search. At the
   end: unsupported card if one was seen, otherwise no SAM. A "card inserted" notice during
   the search does not power the slot: the search starts over after the reply it is waiting
   for, at most three times. A bridge just powered reports its card this late, and it drops
   a command sent while it works on another (**measured**, Flippermeister on battery).
8. **Silent bridge.** If no valid frame arrives within 1500 ms of the search being sent, the
   bridge has no supply or is stuck. One automatic recover (step 2) follows; after that the
   screen reports it. A search that reaches no verdict in 12 s is ended as "no SAM", and
   Back ends it after 3 s.
9. **SAM start-up** (version, serial, keys), with the UHF module untouched.
10. **UHF probe**, only after the SAM is ready or declared absent, and only with the UHF
    plugin on. The module is asked with PC3 high. If it answers and PC3 may be driven low,
    it is asked once more with PC3 low: a module that still answers is enabled some other
    way (PC3 does not control it). PC3 is lowered again afterwards. The probe runs on the
    GUI thread and takes up to about 1.5 s when no module answers.
11. **Ready:** SAM and UHF, SAM only, UHF only, or nothing.

Outcome shown on the missing-SAM screen:

| Title | Meaning |
|---|---|
| No SAM Found | The bridge answered; every slot is empty |
| No Response | The rail looked fine but the bridge sent nothing, also after the automatic recover |
| No 5V | The charger reported no 5 V and the bridge sent nothing |
| Board Fault | The power service dropped the 5 V request (boost fault) |
| Power Lost | The rail went away while running |

## Resilience rules

| Rule | Reason | Status |
|---|---|---|
| Wait 250 ms after the charger's status reports the boost, 1000 ms if it never does | The status bit answered in 25 ms on battery; the voltage reading stayed at zero | Status bit **measured**; a SAM start after a 1000 ms wait **measured**; the 250 ms wait **inferred** |
| A recover holds the rail off for at least 1500 ms and until the ADC reads 0 V | The bridge resets only when its supply collapses to about 0.1 V | **Inferred** from the RC values |
| SAM lines float while the rail is off | A bridge back-fed through its UART pins may never see its supply collapse | **Inferred** |
| Never drive PC3 low when it read high with the rail down | A fully bridged jumper would short 3.3 V | **Inferred** |
| The UHF module is not touched before the SAM has started | The module's inrush and its configuration traffic no longer coincide with the SAM's start-up | **Inferred**; the leading suspect for the battery failure |
| PC3 low when no UHF feature is in use | Less load on the boost | Effective only where PC3 switches the module |
| A scan RF fault drops PC3 only, where PC3 is known to switch the module | Dropping the rail also killed the SAM | **Inferred** that EN low ends RF output; elsewhere the rail is still cut |
| Mute or unknown card in slot 1 does not end the search | A SAM in slot 2 was hidden | Host-tested |
| The silent-bridge timer runs from the search, not from a popup timeout | The popup timeout was set after the popup was shown and never armed | **Measured** in firmware source |
| Keys pressed during bring-up are ignored | A key press used to be reported as "no SAM" | |
| Self-powered boards never report "Power Lost" | They never asked for 5 V | Host-tested |
| The boost-fault register is left to the power service | Read-to-clear | Firmware source |

## Open questions

Nothing in this change has been run on a device. These need hardware:

1. **The battery failure itself.** Traced on a Flippermeister: a bridge that has just been
   powered answers "no card" for slot 1, then reports the card going in while slot 2 is
   being asked. Powering the slot from that notice, on top of the query in flight, went
   unanswered, and the slot was then skipped as already powered. The search now keeps the
   notice and powers the slot from its own query. One physical battery start-up has passed
   with this; Retry, slot 2 and the other boards are untested.
2. **Charger truth.** On battery the charger's status reported boosting within 25 ms, and
   its VBUS voltage reading stayed at zero on a run where the SAM then started. So the
   status bits are the only sight of the rail: bring-up waits 250 ms after they report the
   boost (1000 ms when the charger says nothing), and "No 5V" rests on the status alone.
   The 250 ms has not had a battery run. Not yet compared with a meter on pin 1.
3. **PC3 on your Flippermeister.** With the Hardware Exerciser, drive PC3 low and run
   `uhf-probe`. A reply means EN is strapped high. Meter the jumper pads for a three-way
   bridge.
4. **Does EN low stop RF output and survive as a module reset?** Assumed.
5. **Module auto-sleep.** Every UHF session turns the M100's auto-sleep and idle mode off
   and nothing restores them. Whether that survives a power cycle is unknown. Restoring
   them is not implemented: the commands are unverified on this module and `plugin_uhf` has
   under 100 bytes of budget left.
6. **PC3 on a cable-first launch.** PC3 read high with the rail already live proves
   nothing, so PC3 is then never driven low and the module stays enabled until a bring-up
   sees the rail down. A SAMAdams launched with a cable in likewise gets a 5 V request it
   does not need.
7. **Recover with a cable in.** The rail cannot be dropped; the retry only repeats the
   search. A card power off/on over CCID for this case is not implemented.

## Bench matrix

Each on USB and on battery, cold launch and Retry:

| Board | Cases |
|---|---|
| Flippermeister | SAM in slot 1; SAM in slot 2; no SAM with UHF; UHF cable unplugged; unknown card in slot 1 with SAM in slot 2 |
| SAMAdams | SAM; no SAM |
| NARD | SAM in slot 1; SAM in slot 2 |

## Reading the trace

Build with `SEADER_TRACE_LOG=1 ufbt`. Each bring-up step appends a line to
`apps_data/seader/trace.log` on the SD card:

```
Board step=S detail=D charger=C usb=U boost=B req=R vbus=VmV
```

`step` is 0 rail dropped, 1 cold straps, 2 rail up, 3 rail wait ended without a rail,
4 warm straps. `detail` is the strap bits for the strap steps (PA4, PC1, PC0, PC3 from
bit 0) and elapsed milliseconds for the rail steps. The trace build is not the normal
build; it costs core `.text`.

## Device replay

`tools/fixtures/uhf_settings_21dbm_sio.jsonl` was captured when the UHF probe ran before the
SAM exchange. The probe now follows SAM start-up, so replaying that trace will diverge until
it is captured again on hardware.
