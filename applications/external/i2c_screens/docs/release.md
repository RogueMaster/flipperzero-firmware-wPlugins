# Release checklist

I2C Screens 0.1.0 is an independent community application. Its code and metadata are prepared; it is not yet published in the Flipper Apps Catalog.

## Verification

- [ ] Verify the final 0.1.0 source commit builds with the official SDK and passes host driver tests.
- [x] Observe the updated main menu, display tests, backpack mapping and glyph editor on-device.
- [x] Observe 100 successful ACK attempts out of 100 at address 0x27.
- [ ] Verify remaining PCF8574 16x2 visual tests and controls, custom text/glyph output, navigation, disconnect/recovery and idle restoration on hardware.
- [ ] Verify other modules (MCP23008, ST7032, SSD1306 and SH1106) separately; keep unverified profiles explicitly experimental.
- [x] Include six supplied PNG device captures (512x256; identical decoded pixels).

## Prepare the catalog manifest

1. The source repository contains six device PNG captures; see [the screenshot guide](../screenshots/README.md).
2. Check that CI succeeds for the resulting source commit.
3. From the source repository root, install Pillow and generate the manifest pinned to that commit:

   ```powershell
   py -m pip install Pillow
   py tools/prepare_catalog.py
   ```

   On Linux/macOS, substitute python3 for py. The generator reads files from Git HEAD, not uncommitted changes. It checks image dimensions and PNG format and writes dist/catalog/manifest.yml. The official bundler performs its own pixel conversion.

4. The source repository is public; review the source history and confirm licensing. The catalog service must be able to clone the exact source SHA.
5. Fork [flipperdevices/flipper-application-catalog](https://github.com/flipperdevices/flipper-application-catalog), create branch rox4H/i2c_screens_0.1.0, and copy the generated manifest to applications/GPIO/i2c_screens/manifest.yml in that fork.
6. Follow the [official validation instructions](https://github.com/flipperdevices/flipper-application-catalog/blob/main/documentation/Manifest.md#validating-manifest). From the catalog checkout, with dependencies and SDK installed, run:

   ```powershell
   python tools/bundle.py --nolint applications/GPIO/i2c_screens/manifest.yml bundle.zip
   ```

   Resolve any errors, including catalog lint and metadata checks, before submitting.
7. Open one pull request in the official catalog. Suggested title: Add I2C Screens 0.1 (GPIO). Follow the [contribution guide](https://github.com/flipperdevices/flipper-application-catalog/blob/main/documentation/Contributing.md). Complete the author checklist truthfully and disclose AI-generated implementation and documentation. Do not mark the reviewer checklist.
8. Optionally create a GitHub Release v0.1.0 and attach the FAP and checksum from a successful build of the exact source commit. A GitHub Release is not required for catalog submission.

The source release version is 0.1.0; the FAP and catalog version is 0.1 (major.minor). GitHub Actions also runs the official bundler against the pinned source commit on pushes and manual dispatches. Do not submit catalog/manifest.yml.example unchanged. The generator fills the actual commit SHA and screenshot list. Publication requires catalog moderation.
