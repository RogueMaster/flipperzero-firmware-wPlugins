# Contributing

Keep changes focused and explain the behavior, validation and remaining limitations.
Follow the [build instructions](README.md#build-on-windows) and
[testing guide](docs/testing.md). Use synthetic fixtures. Keep captures, logs,
credentials, recovered data and local toolchains outside Git.

Before submitting, run the relevant local checks and `git diff --check`, review
the staged diff and check new files for sensitive data. CI runs on GitHub-hosted
runners. Hardware testing is separate and requires an authorized environment.

Open pull requests against `main`. Include a permanent regression test and
update the [defect register](docs/acceptance.md#defect-register) for each fix.
For releases, follow the [release checklist](docs/releases.md) to prepare a
separate version bump. The merged commit requires both host CI and the
[mandatory ISO 29119 and HIL review](docs/acceptance.md) before publication.

Original contributions are provided under Apache-2.0. Preserve upstream license
notices listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Report
vulnerabilities according to [SECURITY.md](SECURITY.md).
