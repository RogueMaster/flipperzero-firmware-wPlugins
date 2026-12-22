<!-- SPDX-FileCopyrightText: Mistial Dev -->

<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Flipper Zero

Build for F7 with [uFBT](https://github.com/flipperdevices/flipperzero-ufbt).
The full checkout's `.github/workflows/flipper.yml` runs APPCHK on the release and
development SDK channels. See the
[preset resource measurements](flipper-resources.md) for flash and stack use.

## Build a probe

The SDK check builds one sample application, `tc_probe`, once for each preset.
Each build links the selected sources and passes the SDK application check.
The host runs the known-answer tests for the same presets.

Start in an empty app directory outside the library checkout. Choose one source:

- For a local build, set `CRYPTO_ROOT` to the absolute path of a Git checkout or
  extracted source archive and run the staging command below.
- With a staged slim package, place its root at `lib/tiny_crypto_c` and go directly to
  [preset selection](#select-a-preset).
- For a published slim tag, use the [submodule instructions](#pin-a-slim-release).

### Stage a local package

```sh
mkdir -p lib
python3 "$CRYPTO_ROOT/tools/stage_embedded_package.py" --flipper lib/tiny_crypto_c
```

### Pin a slim release

For a distributed app, pin the slim release as a submodule at the same path.
The `flipper` branch has its own root commit and contains only the staged
package. Match the library tag `vX.Y.Z` to the slim tag `flipper-vX.Y.Z`.
Set `SLIM_TAG` to the published slim tag. The catalog bundles
non-hidden submodule files recursively, including any tests in full checkouts.
uFBT lint skips libraries under `lib/` and scans `vendor/`.

```sh
git submodule add -b flipper https://github.com/mistial-dev/tiny_crypto_c.git lib/tiny_crypto_c
git -C lib/tiny_crypto_c checkout --detach "$SLIM_TAG"
git add .gitmodules lib/tiny_crypto_c
```

### Select a preset

Copy the template and one matching configuration.
Choose the preset for the operation the app needs. Keep the package's `src` directory
intact. Each preset includes two shared headers named by their content digest.
They provide the defaults and checks common to every preset. The standalone
selector emits self-contained configuration headers.

| Operation              | Presets                                                          |
| ---------------------- | ---------------------------------------------------------------- |
| Common helpers         | `none`                                                           |
| Hash and HMAC          | `sha256-hmac`, `sha512-hmac`, `sha1-hmac`                        |
| BLAKE2b and BLAKE2s    | `blake2`                                                         |
| Key derivation         | `pbkdf2-sha512`, `hkdf-sha256`                                   |
| Stream ciphers         | `chacha20`, `salsa20`                                            |
| Block ciphers and CMAC | `aes128-cbc`, `aes128-ecb`, `aes128-cmac`, `3des-cbc`, `desfire` |
| Signature verification | `p256-verify`                                                    |

Reserve SHA-1, 3DES and ECB for existing protocols that require them.
The PBKDF2 probe uses two iterations to exercise the test vector. Choose the
application's work factor separately and bound the iteration count before calling.

The Flipper `desfire` preset selects the primitives dfc-core calls directly.
It includes AES-128 CBC, DES and TDEA ECB and CBC, and inverse CBC. The CMake
`desfire` target also enables AES ECB, CMAC, AN10922 and CRC.

```sh
port=lib/tiny_crypto_c/ports/flipper
cp "$port"/template/* .
preset="$port/presets/sha256-hmac"
cp "$preset"/manifest.json "$preset"/tc_user_config*.h .
ufbt -c
ufbt lint
ufbt
```

Expect `APPCHK` for `dist/tc_probe.fap`. This checks imports against firmware
exports. Running the app exercises the HAL random source and the preset probe.
The entry point returns zero on success and one on failure.

### Generate a standalone configuration

As an alternative to copying a preset, a full Git checkout can generate the configuration
directly in the app root. Keep the template and library in the same locations as above.

```sh
python3 "$CRYPTO_ROOT/tools/select_sources.py" --preset sha256-hmac --output-dir .
```

Keep the selector and library at the same revision. Commit the generated
headers and `manifest.json` together. Preserve Flipper formatting on root
headers for `ufbt lint`. Clean after replacing generated files because SCons
can cache objects across changes to headers included through macros.

## Application manifest

Copy [application.fam](../ports/flipper/template/application.fam) into the
app root. The helper resolves files relative to the manifest, including when
the catalog loads the app from another directory. Use trusted, pinned sources
because the build evaluates Python.

The helper checks the generated manifest against the SHA-256 digest in
`tc_user_config.h`. Copy the manifest and both headers together whenever
the selection changes. The helper constructs `Lib(sources=...)` with an explicit list, avoiding
recursive discovery of examples and tests. Its `cincludes=["."]` makes the
app root visible when compiling private library sources. Put all `TC_*`
defines on `App`. They propagate to private libraries. Defines placed on
`Lib` apply only to that library.

Use the same `cdefines=tc_defines` and `fap_private_libs=[tc_library]` on
each plugin `App` that uses the library. `TC_USER_CONFIG` selects the header.
`TC_EXPECTED_CONFIG_FINGERPRINT` pins that selection at compile time.
The F7 helper sets `TC_EXPECTED_RESULT_BYTES=1` for the SDK's short-enum ABI.
Use the same enum flags for the app, its private library and each plugin.
A translation unit compiled with `-fno-short-enums` fails the width check in
`<tiny_crypto/common.h>`.

For a separately built `.fal`, expose the compiled `TC_CONFIG_FINGERPRINT`
as a `uint64_t` in a fixed plugin descriptor. Compare it to the host value
before passing any context or workspace. Reject a mismatch. Pin the same
library revision and plugin API version on both sides. The configuration
fingerprint checks configuration agreement only. For example, after the
plugin manager verifies the app ID and API version, check the first field
of the application-defined interface.

```c
typedef struct {
    uint64_t config_fingerprint;
    TC_status (*run)(void);
} PluginApi;

static inline TC_status run_plugin(const PluginApi* plugin) {
    if(!plugin || plugin->config_fingerprint != TC_CONFIG_FINGERPRINT || !plugin->run) {
        return TC_ERROR;
    }
    return plugin->run();
}
```

Initialize the plugin's first field with `TC_CONFIG_FINGERPRINT` in its own
translation unit.

## Random source

Include `<tc_flipper_random.h>` and use
`TC_random_source random = tc_flipper_random_source();`. The adapter calls
`furi_hal_random_fill_buf` synchronously. The HAL has a void return type.
A zero-length request succeeds without a HAL call. A nonempty request needs
a writable buffer. The template clears its sample after use.

## Stack budget

The SDK defaults to 2,048 bytes per app thread. The probe requests 4,096
bytes to accommodate a local verification workspace. Set the production
thread's budget from its own deepest call chain.

For example, with the release SDK above and Arm GCC 12.3.1 at `-Os`,
`p256-verify` uses 24 bytes in `tc_probe_app`, 1,160 bytes in `tc_probe`
and 144 bytes in `TC_ECDSA_verify_digest`. Those three frames total 1,328
bytes before the elliptic-curve arithmetic calls.

1. Add `cflags=["-fstack-usage"]` to the helper's `Lib` in a measurement
   copy. Run `ufbt -c` and `ufbt`. Inspect the resulting `.su` files in
   the SDK build directory. For app and callback frames, repeat their
   commands from `.vscode/compile_commands.json` with the same flag.
1. Add the bytes for simultaneously active frames, including caller locals,
   crypto helpers, callback paths and firmware calls. Count reused scratch
   once. A single frame measurement excludes callees. Review dynamic frames
   separately and reserve headroom for platform overhead.
1. Move large workspaces into caller-owned app storage when needed. Give
   overlapping operations separate storage. Measure the thread's minimum
   free stack during the deepest success and error paths on hardware.

## Release pins

The CI release gate requires APPCHK and resource checks on both SDK channels.
Download the `flipper-sources-<commit>` artifact from the successful run.
Extract it and run `sha256sum --check SHA256SUMS` alongside the
`tiny_crypto_c` directory. The checksums cover the source package exercised
by the release SDK.

Stage the package from the signed `vMAJOR.MINOR.PATCH` source tag. Use the orphan
`flipper` branch in the same repository. Keep its history linear by committing
each complete package on top of the previous slim release. Verify the complete
file list and contents against the staged package, including removals. Sign the
package commit and the matching `flipper-vMAJOR.MINOR.PATCH` tag. Record the
source and package commit IDs in the release notes.
Publish the tested SDK and API versions, configuration default changes
and measured resource costs with each release. Check the library tag
and the submodule commit together before updating a catalog entry.

## Catalog submission

Use the [catalog manifest format](https://github.com/flipperdevices/flipper-application-catalog/blob/main/documentation/Manifest.md) and [contribution guide](https://github.com/flipperdevices/flipper-application-catalog/blob/main/documentation/Contributing.md).
In the catalog checkout, create `applications/<category>/<appid>/manifest.yml`.
Replace the sample URL and SHA with the public app repository and its full
40-character commit ID from `git rev-parse HEAD`.

```yaml
sourcecode:
  type: git
  location:
    origin: https://github.com/OWNER/APP.git
    commit_sha: "0123456789abcdef0123456789abcdef01234567"
short_description: Verify a message on Flipper Zero.
description: "@README.md"
changelog: "@CHANGELOG.md"
screenshots:
  - screenshots/main.png
```

- Match the category and app ID in `application.fam`. Increase `fap_version`
  for every update. Use a unique app ID and an app-specific entry point.
- Use level 1 and 2 headings, bold, italic, lists and links in catalog text.
  Supply at least one original qFlipper screenshot. Remove debug logging.
- Distribute the linked app under GPL-compatible terms, retain license
  notices and provide corresponding source under the applicable GPL terms.
  tiny_crypto_c uses GPL-2.0-or-later.
- Run the bundler from the catalog checkout after replacing the path
  placeholders.

```sh
python3 tools/bundle.py applications/<category>/<appid>/manifest.yml bundle.zip
```
