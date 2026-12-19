# Release checklist

A release takes two steps. The pull request updates the version on `main`.
Pushing a new tag starts publication. The examples below use `v0.29.0`.
Use a new version for each release.

Physical hardware and HIL testing in [docs/acceptance.md](acceptance.md) and
[docs/testing.md](testing.md) is optional and runs separately from the
automated release workflow. CI does not require operator input or physical
device evidence to publish a release.

## 1. Prepare and merge the version bump

1. Start from an up-to-date `main` with the intended changes already merged.
   Create a branch such as `release/v0.29.0`.
2. Update all three version declarations together.

   | File | Example |
   | --- | --- |
   | [application.fam](../application.fam) | `fap_version=(0, 29)` |
   | [src/version.h](../src/version.h) | `FW_VERSION_MAJOR 0` and `FW_VERSION_MINOR 29` |
   | [release.json](../release.json) | `"version": "0.29.0"` |

   The app uses a major and minor version. [Host checks](../scripts/ci_host.py)
   require `release.json` to match those numbers with a patch number of zero.
   For example, `0.28.1` would fail this check.
3. Review the diff, commit the version bump and open a PR targeting `main`.
   Summarize the changes since the previous release and link the relevant
   regression IDs. CI runs without physical hardware.
4. Keep the branch up to date with `main`. Once the application build, Linux
   and Windows host tests, and security audit pass, merge the PR. Record the
   merge commit SHA from the merged PR.

## 2. Tag and verify the release

1. Once publication is authorized, fetch `main` and inspect the merge commit
   from the PR. Use its full SHA even if `main` has advanced. In PowerShell,
   run the following from the repository root.

   ```powershell
   git fetch origin main
   $mergeSha = Read-Host "Release PR merge commit SHA"
   if ($mergeSha -notmatch '^[0-9a-f]{40}$') { throw "Use the full commit SHA" }
   git merge-base --is-ancestor $mergeSha origin/main
   if ($LASTEXITCODE -ne 0) { throw "Check the commit and origin/main" }
   git show --no-patch --oneline $mergeSha
   $version = (git show "${mergeSha}:release.json" | ConvertFrom-Json).version
   if ($version -notmatch '^\d+\.\d+\.0$') { throw "Invalid release version" }
   $tag = "v$version"
   Write-Output $tag
   ```

2. Confirm that the commit and tag match the intended release. The tag must be
   `v` followed by the exact version in `release.json`. Create the annotated
   tag and push only that tag.

   ```powershell
   git tag -a $tag $mergeSha -m "Release $tag"
   if ($LASTEXITCODE -eq 0) { git push origin "refs/tags/$tag" }
   ```

3. Follow the [Release workflow](../.github/workflows/release.yaml) in GitHub
   Actions. It checks that the commit is on `origin/main`, freezes the tag
   object and commit, reruns [CI](../.github/workflows/ci.yaml)
   on that commit, builds with the pinned Flipper SDK and
   [packages the app](../scripts/package-device.py). It rechecks the tag before
   uploading the assets and publishing the release as **Latest**.
4. Check the GitHub release for the ZIP and its matching `.sha256` file.
   Verify the archive checksum and confirm that `component.json` inside the ZIP
   lists the expected tag and merge commit. The ZIP also includes the FAP,
   `INSTALL.txt`, license notices and `SHA256SUMS`.

If a job fails, inspect the failed step before retrying. Rerun the failed
workflow for a transient failure. For a source correction, prepare a new
version and tag through the same process. The workflow refuses to overwrite a
published release.
