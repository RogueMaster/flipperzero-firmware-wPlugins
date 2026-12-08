# Releasing

How a version goes from master to testers (GitHub release) and to users
(Flipper app catalog). The two are separate: a GitHub release never updates
the catalog.

## Builds on every push and PR

`.github/workflows/build.yml` builds the FAP with uFBT for:

| Firmware | SDK channel |
| --- | --- |
| OFW | release, dev |
| Momentum | release, dev |

The FAPs are uploaded as Actions artifacts. They need a GitHub login and
expire after 90 days, so they're for checking a build, not for testers. The
build also runs daily to catch SDK changes.

## GitHub releases (test builds)

`.github/workflows/release.yml` makes a release. Normal pushes and merges
never do. Both ways below need write access to this repo.

1. Make sure `fap_version` in `application.fam` is the version you're
   releasing, `docs/changelog.md` has a `vX.Y:` entry for it, and both are
   merged to master.
2. Either:
   - in the Actions tab, open "FAP: Release", Run workflow on `master` and
     enter the tag (`v1.0-rc1`). The workflow creates the tag; or
   - tag master and push the tag:

         git tag v1.0-rc1 origin/master
         git push origin v1.0-rc1

3. The workflow checks, before building:
   - the tag matches `fap_version` (`v1.0` or `v1.0-<anything>` for
     `fap_version="1.0"`);
   - the commit is on master, and from the Actions tab the tag doesn't
     exist yet;
   - `docs/changelog.md` has an entry for the version;
   - `ufbt lint` passes;
   - the catalog's own bundle check passes on a manifest for this commit
     (README and changelog rules, screenshots, catalog build).
4. It then builds for OFW release, OFW rc, Momentum release and Momentum
   dev, and creates a GitHub release named after the tag with one FAP per
   firmware, the catalog `manifest.yml` and notes generated from the merged
   PRs.
5. A tag with a `-` (`v1.0-rc1`) makes a pre-release. A plain tag (`v1.0`)
   makes a normal release.

FAP names are `<appid>-<tag>-<firmware>-api<api>.fap`, for example
`proxmark5-v1.0-rc1-mntm-release-api87.1.fap`. A FAP only loads on firmware
with a matching API version, so testers pick the file for their firmware.
Copy it to `/ext/apps/RFID/` on the SD card.

To redo a release, delete the release and the tag on GitHub, fix, then tag
again.

## Flipper app catalog

The catalog is updated by hand, one PR per version, to
[flipper-application-catalog](https://github.com/flipperdevices/flipper-application-catalog).
It stores only a `manifest.yml` that points at a commit in this repo, and
builds that commit itself against the OFW release and rc SDKs. Momentum
users install from GitHub releases.

For each version:

1. Bump `fap_version` (`major.minor`; it must go up every submission) and
   add a `vX.Y:` entry to `docs/changelog.md`. Merge to master.
2. Release it as above. The release's `manifest.yml` already has the
   commit's full SHA. Otherwise use the merge commit's full 40-character SHA.
3. In a fork of the catalog, add or update
   `applications/RFID/proxmark5/manifest.yml`:

       sourcecode:
         type: git
         location:
           origin: https://github.com/RfidResearchGroup/Proxmark5_FlipperZero_FAP.git
           commit_sha: <sha>
       short_description: "Run a Proxmark5 from the Flipper over the CEP port"
       description: "@README.md"
       changelog: "@./docs/changelog.md"
       screenshots:
         - screenshots/ss0.png
         - screenshots/ss1.png
         - screenshots/ss2.png
         - screenshots/ss3.png
         - screenshots/ss4.png
         - screenshots/ss5.png
         - screenshots/ss6.png

4. Validate it from the catalog checkout:

       python3 -m venv venv && . venv/bin/activate
       pip install -r tools/requirements.txt
       python3 tools/bundle.py applications/RFID/proxmark5/manifest.yml bundle.zip

5. Open the PR using the catalog's template, including the AI usage
   disclosure. Review usually takes 1-2 business days; requested changes
   must be answered within 14 days or the app is removed.

Catalog rules that affect this repo:

- `README.md` is the store description and `docs/changelog.md` the
  changelog. Both allow only H1/H2 headings, bold/italic, lists and links:
  no code, images, HTML or H3+.
- Screenshots are unedited qFlipper captures, 128x64 at 4x or 8x, in
  `screenshots/`. The first one is the preview. A scripted RPC screen grab
  matches qFlipper if it writes black on `#FE8A2C`, scaled 4x
  nearest-neighbour.
- The appid is permanent once published. Changing it later moves
  `/ext/apps_data/<appid>/` and loses users' saved files.
