---
description: The hooks that gate a commit, and the CI jobs that check each push.
---

# Hooks and CI

## Hooks

[prek](https://prek.j178.dev/) holds the gate before a commit is allowed.
It is pinned in `mise.toml` and configured in `prek.toml`.
Every hook is one of prek's own Rust implementations
or a binary pinned in `mise.toml`,
so this repository clones no hook repositories
and pins no third-party revs.

At `pre-commit` run the file-hygiene hooks,
[shellcheck](https://www.shellcheck.net) over every shell script,
the tasks under `.mise/tasks/` included,
`openspec validate` over the changes, the specs and the archived changes,
the docs site's strict build,
and a check that no spec gives a size in `px`.
actionlint hands shellcheck the workflows' `run` steps.
Three more read the message at `commit-msg`:
a subject of at most 72 characters,
in Conventional Commits,
and nothing after it.

To run every pre-commit hook over the whole tree:

```shell
mise exec -- prek run --all-files
```

`mise run setup` wires both git hooks in a fresh clone;
run it again after a prek upgrade:
the generated hooks pin the path of the prek binary they were installed from,
and that path carries the version.

## CI

`.github/workflows/ci.yml` runs on every push to `develop` and `main`
and on every pull request,
and `release.yml` calls it before it publishes,
in four parallel jobs on `ubuntu-24.04`.
Each step is a command to run before pushing:

| Job | Steps |
|---|---|
| `test` | `mise run test` |
| `build` | `mise exec -- sh -c 'ufbt update --branch "$FLIPPER_SDK_VERSION"'`, `mise run build`, `mise exec -- ufbt lint`, `mise run clang-tidy` |
| `hygiene` | `mise exec -- prek run --all-files`, `mise exec -- actionlint -pyflakes=` |
| `docs` | `mise run docs:build` |

On the Mac, `mise run setup` stands in for `build`'s first step.
Actions are pinned by commit, mise by version and the tools by `mise.lock`,
and no cache is restored;
the runner image, with its `cc` and `gh`, stays unpinned.

`mise run workflow:check` runs these jobs on the Mac through `act`,
with no Docker socket, host network or GitHub token in their containers.

`.github/workflows/docs.yml` builds the site on every push to `main`,
which only a release makes,
and publishes it to GitHub Pages,
so the site shows the latest Release.
A manual run publishes the branch it runs on, so it picks `main`.
