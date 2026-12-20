# Flipper Apps Catalog submission guide

This repository keeps its Flipper Apps Catalog assets on `main` under `docs/catalog/`:

- [docs/catalog/README.md](catalog/README.md) — strict-Markdown store description (no backticks, code blocks, `###` headers, horizontal rules, blockquotes, HTML, or inline images).
- [docs/catalog/changelog.md](catalog/changelog.md) — strict-Markdown release history using the same formatting rules.
- `docs/catalog/screenshots/` — unmodified landscape PNG screenshots captured with **qFlipper** (`512x256` at 4× or `1024x512` at 8×).

## Submitting to `flipperdevices/flipper-application-catalog`

1. Screenshots live under `docs/catalog/screenshots/` (`512x256` landscape PNGs captured from Flipper Zero hardware; launching with `--no-usb` keeps Flipper USB RPC active for screen capture without affecting normal launches):
   - `01-home.png` (store preview — Home menu)
   - `02-scan-setup.png` (Scan APs setup)
   - `03-status.png` (Terminal/SD status)
   - `04-about.png` (About screen)
2. Verify that `ufbt faps` builds cleanly from a gitless export (without `.git/`, matching Flipper Application Archivarius).
3. Fork `flipperdevices/flipper-application-catalog` and create `applications/GPIO/fz_wifi_companion/manifest.yml`:

```yaml
sourcecode:
  type: git
  location:
    origin: https://github.com/securecodelabs/fz-wifi-companion.git
    commit_sha: <40-char-commit-sha-on-main>
description: "@docs/catalog/README.md"
changelog: "@docs/catalog/changelog.md"
screenshots:
  - docs/catalog/screenshots/01-home.png
  - docs/catalog/screenshots/02-scan-setup.png
  - docs/catalog/screenshots/03-status.png
  - docs/catalog/screenshots/04-about.png
```

All other required fields (`id`, `name`, `category`, `version`, `short_description`, `author`, `icon`) are imported automatically from [application.fam](../application.fam).

4. Validate the manifest locally using the official catalog bundler:

```powershell
python tools/bundle.py --nolint applications/GPIO/fz_wifi_companion/manifest.yml bundle.zip
```

5. Open a PR against `flipperdevices/flipper-application-catalog:main`. Under **Extra Requirements**, note that the official Flipper Zero ESP32-S2 Wi-Fi Developer Board V1 flashed with `https://github.com/securecodelabs/fz-wifi` is required, and complete the catalog PR template's AI usage disclosure accurately.
