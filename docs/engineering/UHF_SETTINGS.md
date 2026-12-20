# UHF Settings

Seader stores the selected region, transmit power, and channel in its app data file.
The Settings plugin loads only at startup and while its menu is open. The UHF plugin
is unloaded before Settings opens, so their loaded sections do not overlap.

On first run or when the file is invalid, Seader selects the module's EU region for
Flipper's EU country codes, CN 900 for CN, KR for KR, and US for other codes. The
default power is 20 dBm and the channel is automatic hopping. **Reset defaults**
recalculates this choice from the current Flipper region. The menu cycles through
the module's supported region codes, whole dBm power levels, and channel indices.
The maximum offered power follows the hardware class reported by the module: 20
dBm on unknown or 20 dBm hardware, 26 dBm on 26 or 30 dBm hardware. An existing
saved value above the detected limit is marked `(!)` and must be changed before
a UHF session can start.

Seader applies these values through volatile UART commands at startup and each
UHF session. Menu changes are applied to the module and checked before they are
saved. A rejected change restores the previous selection and retries the
previous radio profile. Seader does not write the module's nonvolatile
configuration. A Read SIO visit temporarily uses
US, 20 dBm, and automatic hopping, then attempts to restore the saved settings
with RF off before the session ends. A failed restore fails the read and is
reported as a radio error; a later session retries the saved profile.

`make test-host-coverage` exercises region defaults, selection, limits, and the
radio command sequence. A fresh diagnostic USB trace is needed after changing
settings because replay checks the exact outgoing UART frames. Only a physical
read can confirm the target module accepts the selected settings and that a
private tag is returned to a confirmed public state.

`tools/fixtures/uhf_settings_21dbm_sio.jsonl` is a complete physical test-tag
capture. Its saved profile starts at 21 dBm, both SIO operations temporarily
use 20 dBm, and both restore 21 dBm. The tag ended in confirmed public state;
the reader plugin was unloaded on the result screen. A device replay of this
capture matched every transmitted frame and the result event. The Python test
checks that this fixture retains the power transitions and terminal result.
