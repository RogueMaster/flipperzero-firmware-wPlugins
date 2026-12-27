---
description: How a change is planned, implemented and landed with OpenSpec, git-flow and Claude Code.
---

# Workflow

Development is spec-driven, on [OpenSpec](https://github.com/Fission-AI/OpenSpec),
through Claude Code's `openspec` and `openspec-*` skills.
The process is OpenSpec's own, as its
[Quickstart](https://github.com/Fission-AI/OpenSpec/blob/v2.3.0/docs-lab/start/quickstart.md) gives it,
and the rules the project adds to it are in
[`.claude/rules/`](https://github.com/petr-korobeinikov/f0-claude-remote/tree/develop/.claude/rules):

| Question | Rule |
|---|---|
| Which change is planned, on which branch and when | [`planning.md`](https://github.com/petr-korobeinikov/f0-claude-remote/blob/develop/.claude/rules/planning.md) |
| How a change is built and lands on `develop` | [`implementing.md`](https://github.com/petr-korobeinikov/f0-claude-remote/blob/develop/.claude/rules/implementing.md) |
| What is reviewed, and what a session leaves behind | [`collaborating.md`](https://github.com/petr-korobeinikov/f0-claude-remote/blob/develop/.claude/rules/collaborating.md) |

A planned change's branch is started and finished with git-flow,
a reported bug's with `bugfix` in place of `feature`:

```shell
git flow feature start <id>
git flow feature finish <id> \
    --squash-message "<proposal's subject>"
```

Browse specs and changes with `mise exec -- openspec view`.

`mise run setup` installs the agent skills in a fresh clone,
at the commits `skills-lock.json` pins.
To install them alone:

```shell
mise run skills:install
```

It also removes a skill the lock has stopped naming
and leaves alone one the lock has never named.

The template's skills are pinned in `.agents/template-skills-lock.json`,
which `copier update` rewrites;
`mise run skills:install` writes them into `skills-lock.json` at the template's commits
and drops one the template has dropped,
so a template skill the project updates itself goes back to the template's commit.
A skill of the project's own joins `skills-lock.json` and keeps its commit:

```shell
mise exec -- skills add <owner>/<repo> \
    --skill <name> \
    --symlink \
    --agent claude-code
```

## Commits

A commit message is a Conventional Commit, in English,
its subject at most 72 characters, and nothing follows the subject:
[Hooks](hooks-and-ci.md#hooks) check all three at `commit-msg`.
The full rules, which agents read, are in
[`.claude/rules/committing.md`](https://github.com/petr-korobeinikov/f0-claude-remote/blob/develop/.claude/rules/committing.md).
