# Release checklist

A release requires a version PR, [ISO 29119 and physical HIL acceptance](acceptance.md)
on the merge commit, and an authorized annotated tag. The version examples
below use `v0.29.0`. Use a new version for each release.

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

## 2. Qualify the exact merge commit

1. In a clean checkout, fetch `main` and inspect the merge commit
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
   git switch --detach $mergeSha
   if ($LASTEXITCODE -ne 0) { throw "Cannot check out the candidate" }
   Write-Output $tag
   ```

2. Follow the [mandatory test plan](acceptance.md#running-the-physical-tests).
   Install the candidate, run the full hardware suite and complete the private
   review. Keep `$report` from that procedure. Validate it in the same session.

   ```powershell
   python scripts/acceptance.py --report $report
   if ($LASTEXITCODE -ne 0) { throw "Release blocked" }
   $annotation = [IO.Path]::ChangeExtension($report, 'tag.txt')
   Get-Content -LiteralPath $annotation
   ```

   Review the generated public summary. Keep the private JSON, operator notes,
   device files and logs out of Git and Actions.

## 3. Tag and verify the release

1. Once publication is authorized, confirm the commit, tag and annotation.
   The tag must be `v` followed by the exact version in `release.json`. Create
   the annotated tag with the generated file, validate it and push only that tag.
   Git can also sign the annotation with SSH or OpenPGP. Acceptance checks
   the message. Signature trust is a separate check.

   ```powershell
   git tag -a $tag $mergeSha -F $annotation
   if ($LASTEXITCODE -ne 0) { throw "Tag creation failed" }
   python scripts/acceptance.py --verify-tag $tag
   if ($LASTEXITCODE -ne 0) { throw "Tag did not pass acceptance" }
   git push origin "refs/tags/$tag"
   ```

2. Follow the [Release workflow](../.github/workflows/release.yaml) in GitHub
   Actions. It checks that the commit is on `origin/main`, rejects missing
   or invalid acceptance evidence, freezes the tag
   object and commit, reruns [CI](../.github/workflows/ci.yaml)
   on that commit, builds with the pinned Flipper SDK and
   [packages the app](../scripts/package-device.py). It rechecks the tag before
   uploading the assets and publishing the release as **Latest**.
3. Check the GitHub release for the ZIP and its matching `.sha256` file.
   Verify the archive checksum and confirm that `component.json` inside the ZIP
   lists the expected tag and merge commit. The ZIP also includes the FAP,
   `INSTALL.txt`, license notices and `SHA256SUMS`.

If a job fails, inspect the failed step before retrying. Rerun the failed
workflow for a transient failure. For a source correction, prepare a new
version and tag through the same process. The workflow refuses to overwrite a
published release.
