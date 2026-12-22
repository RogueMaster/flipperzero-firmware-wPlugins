<!-- SPDX-FileCopyrightText: Mistial Dev -->

<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Flipper Cortex-M4 resource checks

From the full Git checkout matching the [Flipper package](flipper.md), run the host known
answers and check each preset's resource ceilings. The slim package contains the probe,
while the full checkout supplies the measurement scripts. The checks require Python 3,
CMake, a native C compiler, Arm GNU GCC and binutils, and the hard-float Cortex-M4
variant of newlib-nano.

```sh
python3 tests/flipper/measure.py
```

For a single preset, retain the ELF, generated headers, manifest, object files
and GCC stack reports for inspection. Set `--cc` to the SDK compiler path to
use the same toolchain as the Flipper build.

```sh
python3 tests/flipper/measure.py --preset desfire --output-dir build/flipper
arm-none-eabi-nm --size-sort --print-size build/flipper/desfire/probe.elf
arm-none-eabi-objdump -d build/flipper/desfire/probe.elf
cat build/flipper/desfire/*.su
```

In the full checkout, `tests/flipper/measure.py` checks every preset
reported by `tools/select_sources.py --list-presets`. Its `LIMITS` entries set
byte ceilings for linked flash, static RAM, the largest frame and the frame sum.
The command fails on a missing budget, failed known answer, unbounded frame,
build error or exceeded ceiling. Use `-j 1` to run the builds sequentially.

## Reading the numbers

The host executable and Arm image share the [probe](../ports/flipper/template/tc_probe.h),
source list and generated configuration. The Arm build uses Thumb, Cortex-M4
hard float, `-Os`, function and data sections, and linker garbage collection.
The entry point calls the selected probe directly. The image includes any
required newlib-nano and libgcc routines. Flipper firmware supplies its own
runtime and loads the application separately.

GNU size reports flash as text plus initialized data and static RAM as data
plus BSS. Linker alignment can account for up to three bytes of static RAM.
The table shows bytes with the uFBT Arm GCC 12.3.1 toolchain.

| Preset        | Flash | Static RAM | Largest frame | Frame sum |
| ------------- | ----: | ---------: | ------------: | --------: |
| none          |   158 |          2 |            40 |       100 |
| sha256-hmac   |  3244 |          0 |           232 |      2448 |
| sha512-hmac   |  4468 |          0 |           392 |      3376 |
| hkdf-sha256   |  3293 |          3 |           368 |      1780 |
| pbkdf2-sha512 |  4443 |          1 |           592 |      2096 |
| chacha20      |  1188 |          0 |           264 |       504 |
| salsa20       |  1208 |          0 |           272 |       528 |
| blake2        |  2867 |          1 |           352 |       988 |
| aes128-cbc    |  2125 |          3 |           304 |       804 |
| aes128-ecb    |  1563 |          1 |           272 |       620 |
| sha1-hmac     |  3120 |          0 |           200 |      2272 |
| aes128-cmac   |  2312 |          0 |           272 |      2012 |
| 3des-cbc      |  2784 |          0 |           392 |      1008 |
| p256-verify   |  4193 |          3 |          1160 |      1852 |
| desfire       |  5040 |          0 |           496 |      1608 |

GCC `-fstack-usage` reports individual function frames. The sum includes
every compiled probe and library frame, even mutually exclusive functions and
sections discarded at link time. It bounds this code's contribution for a
single nonrecursive call chain. Allow separately for prebuilt runtime functions,
the application, operating system and interrupts. Measure the target thread's
stack high-water mark under its actual workload before setting the thread size.

## PIV and X.509 validator stack budgets

Credential validators use the first certificate slot for signer checks before
the path search reuses it. The slot is part of the caller's path workspace.
The signer view borrows the original DER. Keep that input stable throughout
validation and while using a returned view.

The frame column covers each entry point and its inlined code. The chain
column sums the frames along one representative call path per entry point.
Both use uFBT Arm GCC 12.3.1 for Cortex-M4 with Thumb, hard float and `-Os`.

| Function                            | Frame ceiling (bytes) | Chain ceiling (bytes) |
| ----------------------------------- | --------------------: | --------------------: |
| `TC_PIV_biometric_validate`         |                   984 |                10,748 |
| `TC_PIV_CHUID_validate`             |                   928 |                10,692 |
| `TC_PIV_CVC_validate`               |                   784 |                10,948 |
| `tc_x509_validate_evidence`         |                   720 |                 9,884 |
| `tc_x509_ocsp_response_verify_path` |                   880 |                 4,620 |

The first four chains follow revocation checking through CRL dependencies,
scope selection and signer path building. The OCSP chain starts with a responder
candidate. All five continue through anchor validation and parsing an RSA-PSS
public key down to the ASN.1 tag reader. The sums conservatively count caller
frames even across tail calls.

These are regression ceilings for selected paths. Other paths, caller-owned
workspaces, external callbacks, runtime functions and interrupts can change peak
stack usage. Measure the target thread's high-water mark with the application's
actual workload before setting its stack size.

Configure a Ninja test build and put the SDK compiler on `PATH`, or pass its
path with `--cc`. Run from the full checkout.

```sh
cmake -S . -B build-validator -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DTINY_CRYPTO_BUILD_TESTS=ON
python3 tests/flipper/check_validators.py build-validator
```

The check reads each source's `TC_*` definitions from the Ninja commands for
`tiny_crypto_c-test-pki-native`. It compiles the sources on the selected paths
with the Arm flags from `check_sources.py` plus `-fstack-usage` and
`-fcallgraph-info`. Missing frames or calls, unbounded frames and growth beyond
either ceiling fail the check. GCC reports direct targets and identifies indirect
call sites. The five indirect targets are listed in `CALLBACKS`. Recheck them
against the initializers in `x509_revocation.c` and `x509_crl_scope.c` when
changing callback selection. Review compiler version, feature selections and
inlining before updating a chain or ceiling.
