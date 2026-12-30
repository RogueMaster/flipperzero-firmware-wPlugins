# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

wM-Buster: a Flipper Zero external app (`.fap`, C) that passively listens to EU wireless M-Bus meters on 868 MHz. What it does, how to build it and the source layout are in `README.md`; how to add a driver is in `CONTRIBUTING.md`.

Rules for specific files live in `.claude/rules/` and load only when you work with those files.

## Always

- **RX-only.** Never add transmit, meter wake-up, replay, spoofing or key cracking. This is the project's scope by design; changing it needs the owner.
- **No real data.** No real AES keys, real meter IDs or decrypted captures of meters that aren't yours, anywhere (code, tests, commits, issues). Use public wmbusmeters reference telegrams or synthetic frames (`DISCLAIMER.md` §5).
- **Never commit or push to `main`**: every task happens on its own branch, the owner merges by typing `/merge-main` (git hooks refuse it for agents). **Never push a tag or publish a release**: the owner does it by typing `/release-tag`. Never start these commands or their scripts (`scripts/merge-main`, `scripts/release-tag`) in any other way (subagent, schedule, another session, a nested `claude`), and never answer their dialogs. Start a task with `git switch main && git pull --ff-only && git switch -c <type>/<topic>` (already on a task branch → stay; uncommitted changes that aren't yours → ask first). Branch names, commits and the hand-off: the `git-workflow` skill. Releases: the `release` skill.
- Every change leaves `make -C tests check` and `ufbt` green. Build with the project-local `scripts/ufbt`, never a global install (the `build` skill). The Stop hook runs both (ufbt only once `scripts/ufbt` is bootstrapped, or where ufbt is installed globally) and blocks finishing on failure; after 3 failures in a row it lets you stop, and you must report the failure. Never bypass hooks (`--no-verify`, `core.hooksPath`, force push other than `--force-with-lease` are blocked).
- Code, comments and docs are in English.
- **Docs stay current.** Before finishing a change, check the tracked docs it touches or that describe what it changed (`CLAUDE.md`, `README.md`, `CONTRIBUTING.md`, `docs/`, `.claude/rules/`, `.claude/skills/`): update what no longer matches, delete what is obsolete. A user-visible change gets a line under `## [Unreleased]` in `CHANGELOG.md`.

## Recording new rules

When the owner states a rule during work that is not a one-off exception, record it before finishing, after working out where it belongs:

- applies to every session → this file;
- concerns certain files → the `.claude/rules/` file whose `paths` cover exactly those files: the narrowest scope, a new file if none fits, never widening an existing file's `paths` to fit it;
- a multi-step procedure → a skill in `.claude/skills/`;
- a decision with a reason → next to the rule it shapes, with one line on why.

Never record what can be read from the code or the repo's own docs. If it is unclear whether a rule is a one-off or where it belongs, ask.
