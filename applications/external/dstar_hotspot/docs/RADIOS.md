# Setting up your radio

The hotspot looks to your radio like a D-STAR repeater on a simplex frequency. Every radio
needs the same four facts:

| Field | Value |
|---|---|
| Repeater callsign (RPT1) | Your callsign with the module letter you gave the host (**B**) as the **8th character**, padded with spaces: `N0CALL B` for a 6-character call, `K1AB   B` for a 4-character one |
| Gateway callsign (RPT2) | The same with **G** as the 8th character: `N0CALL G` |
| Frequency | The Flipper's frequency (e.g. 441.000) |
| Duplex / offset | Off (simplex) |

Then use **DR mode** with **FROM** = the hotspot and **TO** = **CQCQCQ** (Local CQ). For the
calibration and test steps of the Flipper's wizard, use plain **DV mode** on the same frequency.

## Kenwood TH-D75 / TH-D74 (tested with a TH-D75)

**DV mode on a frequency** (for the wizard):
1. [VFO], then set the frequency.
2. [MODE] once: it goes to **DR** (a channel list appears; that's expected).
3. [F], then [MODE]: the Digital Function menu.
4. **5 DV/DR Select** → [A/B]. The screen shows **DV**.

**Add the hotspot** (once):
1. [MENU] → **Menu No. 230** (Memory → Hotspot List).
2. [MENU] → **Add** → [A/B].
3. Fill in, pressing [ENT] on each field and **[Write]** to save it:
   - Name: anything, e.g. `Flipper`. Sub Name: optional.
   - Callsign (RPT1): your call with `B` as the 8th character (`N0CALL B`). Gateway (RPT2): the same with `G`.
   - Frequency: the Flipper's.
   - Latitude/longitude: required, but only used for the radio's "nearby" search; your grid
     square's centre is fine.
4. [A/B] to finish.

**Use it** (DR mode):
- Hold **[▼]**: FROM → **Hotspot List** → your entry.
- Hold **[▲]**: TO → **Local CQ** (talk), or **Reflector** → Echo Test / Link to Reflector /
  Unlink Reflector / Reflector Info.
- Hold **[▶]**: RX history. Menu No. 600 shows the same history with details.

The **L** at the end of a link command (e.g. `XRF054CL`) means "link"; `U` unlinks, `E`
echoes, `I` asks for info.

## Icom ID-52 / ID-50 / ID-51 / IC-705 / IC-9700 (not yet tested with this app)

Icom radios keep hotspots in the **Repeater List**, the same as real repeaters:

1. MENU → **DV Memory** (or **Repeater List**) → pick or create a group (e.g. "Hotspot").
2. **Add Entry**:
   - Type: **DV Repeater**. Name: `Flipper`.
   - Call Sign: your call with `B` as the 8th character (`N0CALL B`). Gateway Call Sign: the same with `G`.
   - Use (From): **Yes**.
   - Frequency: the Flipper's. Dup: **OFF**.
3. Switch to **DR** mode. FROM: your hotspot entry. TO: **Local CQ**.
4. Reflector commands are under TO → **Reflector** (Link, Unlink, Echo Test, Info), as above.

If you get this working on an Icom, please report what you did so this page can say "tested".

## Distance and power

The Flipper's receiver overloads easily. For the wizard and everyday use, put your radio on
its **lowest power** (the TH-D75's EL, 50 mW) and keep it a few metres away. A different
room is fine: the TH-D75 at EL from another room arrived at about −46 dBm, plenty of signal.

The same goes the other way for the wizard's test step: with the TH-D75 right next to the
Flipper, the test showed only green signal bars and no callsign (the radio's receiver was
overloaded). From a few metres away the same burst decoded.
