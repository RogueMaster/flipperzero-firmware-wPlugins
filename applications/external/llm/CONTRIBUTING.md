# Contributing

## Commits

- One logical change per commit, which passes the checks of the [README](README.md#development) and
  can be reverted alone.
- [Conventional Commits](https://www.conventionalcommits.org/): `feat`, `fix`, `perf`, `refactor`,
  `test`, `docs`, `build`, `ci`, `chore`, `style`, `revert`. The version is computed from them:
  `feat`, `fix`, `perf` and `revert` each make a new minor version, when they change the application.
- Commits are signed. The `resign` label signs the ones of a pull request.
- The version, the changelog and the tags are written by the pipelines, never by hand.

## Scopes

| Scope | What it covers |
| --- | --- |
| `app` | the screens, the questions and the answers |
| `inference` | `src/tiny_llama.c`, which runs the models |
| `model` | the models, and what takes them from the Hub |
| `release` | the version and the releases |
| `github` | the checks and the settings of the GitHub repository |
| `deps`, `deps-dev` | the updates of Dependabot |

## Models

They are trained and published by [hf-models](https://github.com/goabonga/hf-models): a better answer
starts there. Only the pipeline `models` changes the ones of this repository.
