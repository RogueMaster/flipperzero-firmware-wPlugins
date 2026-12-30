# Contributing

Contributions are welcome: bug reports, driver ports, UI fixes, docs.

## Ground rules

1. **Open an issue first** for non-trivial changes so the approach can be
   checked before you write the code.
2. **Follow the existing style**: 4-space indent in C, tabs in `Makefile`, no
   Doxygen, comments explain *why* rather than *what*.
3. **Run** `make -C tests check && scripts/ufbt` locally (or a global `ufbt`);
   both must pass. `scripts/ufbt` needs no install: it sets itself up in `.ufbt/`.
   A change that adds buffers or per-meter fields: check `scripts/ram static`
   before and after (the app runs close to the Flipper's heap limit) and, with
   a Flipper at hand, `scripts/flipper worst-case --fap dist/wmbuster.fap`: your build with 32
   meters and a USB session; your files on the card are restored afterwards.
   A change to `scripts/flipper*` or `scripts/ram*`: `make -C tests check-flipper`.
   `git config core.hooksPath .githooks` runs the tests before every commit
   and both checks before every push.
4. **Never commit real AES keys, real meter IDs, or decrypted captures of
   meters that are not yours.** PRs that contain them are force-pushed clean.
   Use the public wmbusmeters reference telegrams or a synthetic frame
   instead. See [DISCLAIMER §5](DISCLAIMER.md#5-aes-keys).

## Source layout

| Path | Contents |
|---|---|
| `src/app/` | entry point, settings, favourites, meter table (saved and exported) and list order, RSSI history, transmit interval, key store, SD logger |
| `src/protocol/` | EN 13757 codecs: 3-of-6, Manchester, CRC, link layer, ELL, DIF/VIF, AES |
| `src/radio/` | CC1101 worker, FIFO drain, frame slicer, internal/external module selection |
| `src/ui/` | scenes and canvas views |
| `src/drivers/` | driver engine and per-manufacturer decoders ([docs/drivers.md](docs/drivers.md)) |
| `tests/` | host-side regression tests (no Flipper needed); `tests/fake/` stands in for the firmware's storage API |

Every `.c` file must be listed in `sources` in `application.fam`.

## Adding a meter driver

A typical driver is one C file of 25–50 lines.

### 1. Get the (M, V, T) triple

Each driver matches on the link-header triple: manufacturer code (3 letters),
version byte and medium byte.

- **From your meter:** enable **Scan → Config → Log to SD** (it starts Off on
  every launch), wait for a frame, and
  open `/ext/apps_data/wmbuster/log/session_YYYY-MM-DD_HH-MM-SS.log`
  (`session_noclock_<tick>.log` when the Flipper clock is not set). A file that
  has reached 1 MB is followed by `..._p2.log`, `..._p3.log` and so on: the newest
  telegrams are in the highest number. Every telegram is a
  `RAW` line (hex) and a `JSON` line with `manuf`, `ver` and `med`. The last ones
  reach the card within about 10 seconds, or when you switch the log off or leave
  the app. What the app makes of a telegram is on the meter's Data page.
- **From wmbusmeters:** the `mvt =` lines in
  [`drivers/src/<name>.xmq`](https://github.com/wmbusmeters/wmbusmeters/tree/master/drivers/src)
  use the same `manufacturer, version, medium` order.

### 2. Write the driver file

Create `src/drivers/europe/<manufacturer>/<product>.c` (or a new vendor
folder):

```c
/* <Vendor> <Product> — short description.
 * wmbusmeters reference: drivers/src/<name>.xmq */

#include "../../engine/driver.h"

static const WmbusMVT k_mvt[] = {
    {"SEN", 0x68, 0x06},
    {"SEN", 0x68, 0x07},
    {"SEN", 0x7C, 0x07},
    { {0}, 0, 0 }                /* terminator */
};

const WmbusDriver wmbus_drv_sensus_iperl = {
    .title  = "Sensus iPERL water", /* shown on screen */
    .mvt    = k_mvt,             /* no .fn → generic OMS DIF/VIF walker */
};
```

Leave `.fn` out when the payload is OMS DIF/VIF-conformant. Write a custom
decoder only when it is not, and set it as
`.fn = &(const WmbusDriverFns){.decode = my_decode},`. Existing examples:

- Techem compact frames (`techem/_compact.c`): fixed offsets, custom dates.
  (OMS compact frames, CI 0x79 / 0x7B / 0x73, need no decoder: they arrive
  expanded into full frames. A format the meter only sends compact goes
  into the table in `protocol/wmbus_compact.c`; see `docs/drivers.md`.)
- OMS prefix followed by a manufacturer-specific trailer (`DIF 0x0F/0x1F`):
  use `oms_split_emit()` from `engine/oms_split.h`, as in
  `engelmann/hydroclima.c`.
- Walker rows plus a few of the make's own (e.g. the bits of an error word):
  set only `.notes` in `.fn`, as for Hydrus in `diehl/diehl.c`. It
  also runs on decrypted telegrams, which custom decoders do not: a meter
  with an encrypted payload of its own needs both (`apator/apator_water.c`).
- Documented meaning of flags of the TPL status byte (mostly the manufacturer
  bits 7..5): set `.status` in `.fn`, as for Hydrus and Hydrodigit. Without it the
  detail view shows the standard names and `MFCT xx`.
- Diehl IZAR (`diehl/izar.c`): needs the meter ID and CI byte, so it uses
  `decode_ex`, which receives a `WmbusDecodeCtx`.

The `apdu` a decoder receives starts after the CI byte and its TPL header
(AccessNo, Status, configuration word; the TPL address first for a long
header), at the first record, as it does after decryption. A layout that
reads the header bytes finds them in `ctx->tpl` (`decode_ex`), as
`sontex/rfmtx1.c` does. wmbusmeters counts offsets from the L byte of the
whole frame, so for a short header (CI 0x7A) its `frame[15]` is our
`apdu[0]`.

Rules for custom decoders:

- The first output line is the **title**, shown as the detail-view subtitle.
- Each following line is `Label  Value`, with the label at most 11
  characters and the value at most 19; longer text is cut. Where the two don't
  fit on one line, the Data page draws the label in the thin font or puts the
  value on the next line.
- A water meter's decoder calls `wmbus_engine_note_litres()` where it writes the
  total, with the same value in litres: the water history takes its numbers from
  there. Volumes in standard records (walker rows) are found without it.
- Say in a comment which wmbusmeters `src/driver_*.cc` file and lines the
  byte layout comes from.

### 3. Register and build it

1. Add a line `DRV(PACK, wmbus_drv_...)` to `src/drivers/packs/registry_list.h`.
   The first match wins, so put specific MVT
   triples before brand-wide wildcards such as `{"SEN", 0xFF, 0x07}`.
   `PACK` is the driver pack that `src/drivers/packs/route.c` names for the
   manufacturer code, `MISC` when it does not list it.
2. Add the file to that pack in `application.fam`, at the end. `make -C tests
   check` fails when a pack lacks a file or a driver is in the wrong one.
3. Add a regression test with a reference telegram to `tests/test_ports.c`
   (and its source to `PORTS_SRC` in `tests/Makefile`). PRs with a test are
   merged fastest. If the driver ports a wmbusmeters driver, map it in
   `UPSTREAM_TO_OURS` in `scripts/gen_registry_vectors.py` and regenerate
   `tests/registry_vectors.h` (usage at the top of the script):
   `tests/test_registry.c` then checks that its upstream telegrams reach it
   through the real registry.
4. Run `make -C tests check` and `scripts/ufbt`, then on a Flipper (`scripts/ufbt launch`)
   check that the detail screen's Info page shows your title and its Data
   page shows numeric fields rather than only hex.

If the meter has quirks worth knowing, add a short note to
[docs/drivers.md](docs/drivers.md#manufacturer-notes).

### 4. Open the PR

Title: `drivers/<manufacturer>: add <product>`.

- [ ] (M, V, T) triple and the frame it came from (hex, ≤ 80 chars per line,
      no real keys)
- [ ] wmbusmeters reference file, when there is one
- [ ] Test added to `tests/test_ports.c`
- [ ] Upstream driver mapped in `scripts/gen_registry_vectors.py`, vectors regenerated
- [ ] `make -C tests check` and `scripts/ufbt` (or `ufbt`) pass
- [ ] Tested on hardware, or replayed from a log

Correctness matters more than cleverness: two extra MVT rows cost far less
than one mis-decoded field on a real meter.
