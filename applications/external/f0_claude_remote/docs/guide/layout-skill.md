---
description: A Claude Code skill that composes a layout file by questions, and how to install, run, update and remove it.
---

# Layout skill

`f0-remote-layout` is a Claude Code skill that asks what the buttons should do
and composes a [layout file](../domain.md#layout-file) with the `keybindings.json` lines it needs.
It installs neither: it gives the commands, and you run them.
The form of the file is in [Button layouts](layouts.md).

## Install

The [`skills`](https://github.com/vercel-labs/skills/tree/v1.11.0) CLI installs it, and needs Node.js 22.20 or later.
The commands pin it to 1.11.0, the version they are checked against,
since a bare `npx skills` runs whatever is the latest on npm.
In a project on [mise](https://mise.jdx.dev),
pin `"npm:skills" = "1.11.0"` under `[tools]` instead, and run `skills` in place of `npx skills@1.11.0`.

### For every project

`-g` installs it globally, into `skills/` of Claude Code's config directory:

```shell
npx skills@1.11.0 add \
    petr-korobeinikov/f0-claude-remote \
    --skill f0-remote-layout \
    --copy -g -a claude-code
```

### For one project

Without `-g`, run in the project's folder, it goes into that project's `.claude/skills/`:

```shell
npx skills@1.11.0 add \
    petr-korobeinikov/f0-claude-remote \
    --skill f0-remote-layout \
    --copy -a claude-code
```

### From `skills-lock.json`

An install for one project writes the skill's commit and hash to the project's `skills-lock.json`.
Commit that file, and this restores the same version in another clone:

```shell
npx skills@1.11.0 install \
    --frozen-lockfile -a claude-code
```

It restores every skill the file names, and fails if one does not match its hash.
A global install has no such file in the project, so it cannot be restored this way.

## Run

In Claude Code, type `/f0-remote-layout`. It asks:

1. whether it may read your `keybindings.json`;
2. where to put its files: a temporary folder or one you name;
3. which terminal multiplexer you use, as its prefix never reaches Claude Code;
4. how to choose the layout: by the commands you used over the last 30 days, by your own words,
   or from `Default`, `OpenSpec`, `Read` or an empty one.

It then proposes a layout, and you change it until it fits.

To count commands, a script reads `history.jsonl` in Claude Code's config directory, on your computer.
That file holds your prompts. The script gives Claude the names of commands and the number of calls,
and no prompt or argument. It runs only if you choose this way.

## What you get

- A layout file.
- A copy of your `keybindings.json` with the new lines, and what each of them runs.
- A command that installs the copy, keeping a backup, and one that undoes it.
  Neither overwrites a file that has changed since.

If you do not let it read `keybindings.json`, you get the lines to add by hand, not checked against your own.

## Put the file on the SD card

1. In qFlipper's File manager, open `apps_data/f0_claude_remote/layout/` on the SD card, or make it.
2. Copy the layout file there.
3. Exit the app and open it again.
4. If another layout opens, move on by `next layout`, on Right's hold in the examples,
   or [from the options](layouts.md#from-the-options).

## Update and remove

A global install is updated by the command that installed it, run again:
`skills update -g` of 1.11.0 fails on this skill, as it does on any skill with a symbolic link inside.
To remove it:

```shell
npx skills@1.11.0 remove \
    f0-remote-layout -g
```

For one project, in its folder:

```shell
npx skills@1.11.0 update \
    f0-remote-layout -p
npx skills@1.11.0 remove \
    f0-remote-layout
```

Your layout files and `keybindings.json` stay as they are.
