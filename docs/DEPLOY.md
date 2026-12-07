# Deploy Guide

This document covers building, releasing, and publishing GotchiFlip to GitHub, GitLab, and Flipper Lab.

---

## Table of Contents

- [Building Release Artifacts](#building-release-artifacts)
- [Versioning](#versioning)
- [GitHub Release](#github-release)
- [GitLab Release](#gitlab-release)
- [Flipper Lab Submission](#flipper-lab-submission)
- [Updating Versions](#updating-versions)
- [CI/CD (GitHub Actions)](#cicd-github-actions)

---

## Building Release Artifacts

### ESP32 Firmware

```bash
# Build
.\.venv\Scripts\pio.exe run -d firmware -e esp32dev

# Output: firmware/.pio/build/esp32dev/firmware.bin
```

### Flipper FAP

```bash
cd flipper_app
..\..\.venv\Scripts\ufbt.exe build

# Output: flipper_app/dist/pwnagotchi.fap
```

### Artifact Summary

| Artifact | Path | Size (approx) |
|---|---|---|
| ESP32 firmware | `firmware/.pio/build/esp32dev/firmware.bin` | ~1 MB |
| Flipper FAP | `flipper_app/dist/pwnagotchi.fap` | ~30 KB |

---

## Versioning

GotchiFlip uses [Semantic Versioning](https://semver.org/).

**Version locations:**

1. `flipper_app/application.fam` → `fap_version="0.2"`
2. `firmware/include/config.h` → `PWNA_FW_VERSION "0.2.0"`
3. `CHANGELOG.md` → version entry
4. Git tag → `v0.2.0`

**Before release:**

1. Update all version strings.
2. Update `CHANGELOG.md` with release notes.
3. Commit: `git commit -am "Release v0.2.0"`
4. Tag: `git tag v0.2.0`
5. Push: `git push && git push --tags`

---

## GitHub Release

### Prerequisites

- GitHub CLI (`gh`) installed and authenticated, OR
- Manual upload via GitHub web UI

### Create Release (GitHub CLI)

```bash
# Create release with artifacts
gh release create v0.2.0 \
  --title "GotchiFlip v0.2.0" \
  --notes "See [CHANGELOG.md](CHANGELOG.md) for details." \
  firmware/.pio/build/esp32dev/firmware.bin \
  flipper_app/dist/pwnagotchi.fap
```

### Manual Upload

1. Go to GitHub repository → **Releases** → **Draft a new release**.
2. Tag: `v0.2.0` (or select existing tag).
3. Title: `GotchiFlip v0.2.0`.
4. Description: copy from `CHANGELOG.md`.
5. Attach:
   - `firmware.bin` (rename to `gotchiflip-esp32-v0.2.0.bin`)
   - `pwnagotchi.fap` (rename to `gotchiflip-fap-v0.2.0.fap`)
6. Publish release.

---

## GitLab Release

### Prerequisites

- GitLab CLI (`glab`) installed and authenticated, OR
- Manual upload via GitLab web UI

### Create Release (GitLab CLI)

```bash
glab release create v0.2.0 \
  --title "GotchiFlip v0.2.0" \
  --notes "See CHANGELOG.md for details." \
  firmware/.pio/build/esp32dev/firmware.bin \
  flipper_app/dist/pwnagotchi.fap
```

### Manual Upload

1. Go to GitLab project → **Deploy** → **Releases** → **New release**.
2. Tag name: `v0.2.0`.
3. Release title: `GotchiFlip v0.2.0`.
4. Release notes: copy from `CHANGELOG.md`.
5. Upload artifacts as "Release assets".
6. Create release.

---

## Flipper Lab Submission

[Flipper Lab](https://lab.flipper.net/) is the official app marketplace.

### Requirements

1. **Public repository** (GitHub or GitLab).
2. **`application.fam`** with correct metadata:
   - `name`, `appid`, `fap_version`, `fap_description`, `fap_author`
   - `fap_category` → `GPIO` (or `GPIO/ESP` if supported)
   - `fap_icon` → 10×10 PNG
3. **Build with official SDK** (ufbt, API 87.1+).
4. **Release artifact** (`.fap` file) in GitHub/GitLab release.

### Submission Steps

1. **Prepare release:**
   - Tag `v0.2.0`.
   - Build FAP: `ufbt build`.
   - Create GitHub release with `pwnagotchi.fap` attached.

2. **Submit to Flipper Lab:**
   - Go to [lab.flipper.net/submit](https://lab.flipper.net/submit).
   - Fill form:
     - **App name:** GotchiFlip
     - **Category:** GPIO (or GPIO/ESP)
     - **Repository URL:** `https://github.com/your-username/gotchiflip`
     - **Release tag:** `v0.2.0`
     - **Artifact path:** `pwnagotchi.fap` (or URL to release asset)
   - Add screenshots (from `docs/screenshots/`).
   - Submit for review.

3. **Review process:**
   - Flipper Lab team reviews code, builds, and tests.
   - May request changes (metadata, screenshots, documentation).
   - Approval: app appears in Flipper Lab catalog.

### Category: GPIO vs GPIO/ESP

- **`GPIO`** — broad category for GPIO-based apps.
- **`GPIO/ESP`** — subcategory for ESP32-specific apps (if supported by Flipper Lab).

**Recommendation:** Use `GPIO/ESP` in `application.fam` for on-device organization. If Flipper Lab rejects subcategory, use `GPIO` and mention "ESP32" in description.

---

## Updating Versions

### Checklist for New Release

1. [ ] Update `flipper_app/application.fam`:
   ```python
   fap_version="0.3"  # or "0.3.0"
   ```

2. [ ] Update `firmware/include/config.h`:
   ```c
   #define PWNA_FW_VERSION "0.3.0"
   ```

3. [ ] Update `CHANGELOG.md`:
   - Add new section `## [0.3.0] — YYYY-MM-DD`.
   - List changes (Added/Changed/Fixed).

4. [ ] Commit:
   ```bash
   git commit -am "Bump version to 0.3.0"
   ```

5. [ ] Tag:
   ```bash
   git tag v0.3.0
   ```

6. [ ] Push:
   ```bash
   git push origin main
   git push origin v0.3.0
   ```

7. [ ] Create release (GitHub/GitLab).

8. [ ] Submit to Flipper Lab (if applicable).

---

## CI/CD (GitHub Actions)

Optional: automate builds on push/PR.

### `.github/workflows/build.yml`

```yaml
name: Build

on:
  push:
    branches: [main]
  pull_request:
    branches: [main]

jobs:
  build-esp32:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      
      - name: Set up Python
        uses: actions/setup-python@v5
        with:
          python-version: '3.12'
      
      - name: Install PlatformIO
        run: pip install platformio
      
      - name: Build ESP32 firmware
        run: pio run -d firmware -e esp32dev
      
      - name: Upload artifact
        uses: actions/upload-artifact@v4
        with:
          name: esp32-firmware
          path: firmware/.pio/build/esp32dev/firmware.bin

  build-fap:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      
      - name: Set up Python
        uses: actions/setup-python@v5
        with:
          python-version: '3.12'
      
      - name: Install ufbt
        run: pip install ufbt
      
      - name: Build FAP
        working-directory: flipper_app
        run: ufbt build
      
      - name: Upload artifact
        uses: actions/upload-artifact@v4
        with:
          name: flipper-fap
          path: flipper_app/dist/pwnagotchi.fap
```

**Notes:**
- Does not commit artifacts to repo.
- Does not require secrets (public repo).
- Artifacts available for download from Actions tab.

---

## Post-Release Checklist

After publishing release:

- [ ] Test download links (GitHub/GitLab).
- [ ] Verify artifact integrity (checksums if needed).
- [ ] Update README if installation paths changed.
- [ ] Announce on social media / forums (optional).
- [ ] Monitor issues for bug reports.

---

## Troubleshooting

### Flipper Lab rejects submission

**Common issues:**
- Missing or incorrect `application.fam` fields.
- Icon not 10×10 PNG.
- Build fails with official SDK.
- No public release artifact.

**Fix:** Check Flipper Lab submission guidelines, verify metadata, rebuild with `ufbt`.

### GitHub Actions build fails

**Common issues:**
- PlatformIO not installed → add `pip install platformio`.
- ufbt not installed → add `pip install ufbt`.
- Wrong working directory → use `working-directory:` in workflow.

**Fix:** Check workflow logs, verify commands work locally first.

### Version mismatch

**Symptom:** FAP shows old version after update.

**Fix:** Increment `fap_version` in `application.fam`, rebuild, reinstall.

---

## Links

- [Flipper Lab](https://lab.flipper.net/)
- [Flipper Lab Submission Guide](https://docs.flipper.net/development/submitting)
- [GitHub Releases](https://docs.github.com/en/repositories/releasing-projects-on-github)
- [GitLab Releases](https://docs.gitlab.com/ee/user/project/releases/)
- [Semantic Versioning](https://semver.org/)
