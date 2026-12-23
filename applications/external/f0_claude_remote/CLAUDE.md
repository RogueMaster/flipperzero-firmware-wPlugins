# CLAUDE.md

Spec-driven development on **OpenSpec**, Claude-only:
a change is planned as an OpenSpec change before its code is written,
unless `.claude/rules/planning.md` exempts it.

The process is OpenSpec's own,
and the rules the project adds to it are in `.claude/rules/`,
which loads in every session;
the rules for OpenSpec's artifacts are in `openspec/config.yaml`,
which OpenSpec hands over through `openspec instructions`,
and the domain is in `docs/domain.md`, imported below.
`CLAUDE.md`, the template's rules and `openspec/config.yaml`
belong to the template: `copier update` rewrites them,
so the session never edits them.
The project's own rules go in `.claude/rules/project/`;
where one of them and a template rule disagree, the project's rule holds.
Any of these rules wins over the session's memory:
a memory that contradicts one is corrected or deleted once noticed.

@docs/domain.md
