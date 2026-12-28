# Changelog

## [Unreleased]

## [1.0.19] - 2026-12-28

- The screenshots in `fap/catalog/screenshots/` use the Flipper Apps Catalog's orange (254, 138, 44). The catalog accepts only that orange and black.
- A test checks the size and the two colours of every catalog screenshot.

## [1.0.18] - 2026-12-28

- The Flipper app is ready for the Flipper Apps Catalog: its own version (1.0), 1-bit icons, and a description, changelog and screenshots in `fap/catalog/`.

## [1.0.17] - 2026-12-13

- CODEOWNERS: every pull request asks the maintainer for a review.
- First tagged release on GitHub.

## [1.0.16] - 2026-12-13

- Use it is a full reference: every screen, tab and field in tables.
- Headings in plain English on every page and on the homepage.

## [1.0.15] - 2026-12-13

- Docs read from the user's view: install is one block and done, Use it says there is nothing to set up, optional features say so.
- How it works explains each diagram; diagrams use the site's neutral theme.
- README: the requirements are one line.

## [1.0.14] - 2026-12-13

- Docs: last review fixes (settings wording, bold keys, problem tables, Contributing steps).
- Security fallback asks for a private channel with no details; the bug form requires the version.

## [1.0.13] - 2026-12-13

- Docs: one command per code block, every Flipper and command-line message explained, status lines, headless launch limits, and fixes from review.
- Changelog entries for 1.0.6 to 1.0.12.

## [1.0.12] - 2026-12-13

- Every user page explains each feature in its own section, with commands in code blocks and framed screenshots.
- New Contributing page: bug reports, feature requests, security reports and pull requests.

## [1.0.11] - 2026-12-13

- The docs are rebuilt around using the bridge: Install, Use it, How it works, Settings, Extras and Help. Internals move under For developers.
- The docs site reads its version from pyproject.toml.

## [1.0.10] - 2026-12-13

- The version is written in one place, pyproject.toml. The command, the Flipper app and the tests read it from there.

## [1.0.9] - 2026-12-13

- The permission hook never holds a subagent's request.

## [1.0.8] - 2026-12-12

- New command: flipper-bridge reset clears every row.

## [1.0.7] - 2026-12-12

- A question or a plan never gets Allow / Deny on the Flipper.

## [1.0.6] - 2026-12-12

- A Cursor subagent shows under its parent, not as its own row.

## [1.0.5] - 2026-12-12

First public release.

### Sessions on the Flipper

- One row per agent session on the home list, up to eight: a state badge (idle, working, needs you, done, failed), the agent's mark and the project name. Rows are keyed by session, so two sessions in one folder get two rows.
- Seven tabs inside a session: Feed (the tool that runs now, the last four tool calls, then the answer), Stats (context, plan usage, cost, model, turns), Subs (running and finished subagents), Queue (send one of your canned messages to the agent), Files and Diff (the session folder and its git changes, read-only), Info.
- The daemon remembers the rows. They come back after the Flipper reconnects, after the app restarts and after the daemon restarts. A row with no update for `session_ttl_s` is removed.

### Questions

- An agent can ask a question with one to four options. You answer with the Flipper's buttons, and the answer goes back to the agent that asked.
- A Claude Code permission prompt shows as Allow / Deny on the Flipper and in the terminal at the same time, and an answer in either place ends the question in the other. The buttons stay on the Flipper until you answer, for at most `permission_wait_s` seconds (600 by default).
- A permission request raised inside a subagent shows on the Flipper as Allow / Deny. Claude Code has no terminal prompt for a background subagent, so the Flipper is the place to answer it.
- A question reminder: the LED blinks and the Flipper buzzes again while a question waits.

### Agents

- Claude Code: hooks for every session event and a status line command that feeds plan usage and cost. `flipper-bridge hooks install`, `flipper-bridge statusline install`.
- Cursor: a hooks adapter. `python -m bridge.hooks_cursor install`. The hooks only watch: a tool call shows on the Flipper after it has run (`postToolUse`), and the bridge installs no hook that decides a tool call.
- pi coding agent: an extension and the MCP registration. `flipper-bridge pi install`.
- Any MCP client: the daemon serves MCP over streamable HTTP at `http://127.0.0.1:8420/mcp`; `python -m bridge.mcp_server` is a stdio proxy to it.
- `flipper-bridge setup` installs or updates all of the above, the daemon login service and the app on the Flipper in one run.
- `flipper-bridge uninstall` is the reverse: it removes the hooks, status line, MCP entries, login service and the app, and stops the daemon. `--purge` also deletes the bridge's settings and logs, `--keep-app` leaves the app on the Flipper (`uninstall [--purge] [--keep-app]`). Entries of other tools are never touched, a file with no entry of the bridge's is not rewritten, and each edited file gets a `.bak`. The daemon deletes the app over its own link, so a terminal without Bluetooth permission can uninstall. It leaves a marker (`uninstalled`) so that open agent sessions cannot start the daemon again; `flipper-bridge setup`, `flipper-bridge daemon install` and `flipper-bridge connect` end it, `flipper-bridge daemon start` does not. After `uninstall --purge`, a Cursor session that is still open does not make the bridge's folder again, so it cannot start a daemon.
- Hook, status line and Cursor commands run Python with `-P`, so a project with its own `bridge` folder cannot shadow the package.

### MCP tools

- Sessions: `flipper_notify`, `flipper_ask`, `flipper_end_session`, `flipper_status`, `flipper_ping`, `flipper_alert`.
- Drive the Flipper's own apps: `flipper_open_app`, `flipper_press`, `flipper_screenshot`, `flipper_close_app`.
- The SD card and the app's log: `flipper_ls`, `flipper_read_file`, `flipper_write_file`, `flipper_device_log`.
- Launch, infrared and NFC: `flipper_launch_list`, `flipper_launch_run`, `flipper_ir_send`, `flipper_ir_remotes`, `flipper_nfc_wait_tap`, `flipper_tags`.

### Alerts and settings on the device

- Eleven events, each with its own level (off, light, buzz, light+buzz, all), LED colour and sound. Profiles (Loud, Normal, Quiet, Silent) set all of them in one step.
- A Silence switch, a Night mode switch, and a host night mode (`night_mode` in `config.json`) that mutes sound between two hours.
- An alert banner names each alert on whatever screen is open. Settings for list order, what happens when the link is lost, and which alerts open their session.
- Settings are saved on the SD card in `settings.txt`. `flipper-bridge settings` reads and changes them from the computer.

### Launch and schedule

- Launch templates in `launch.json` start a new agent session in a folder: from the Flipper's Launch row, from `flipper-bridge launch run`, from the `flipper_launch_run` tool, or on a cron schedule kept by the daemon.

### Infrared and NFC

- An infrared status light: session events send buttons of a remote saved on the Flipper. An infrared clicker: a learned remote key answers the open question.
- NFC: a tag starts a launch template; a badge approves a permission question that a rule marks as risky.
- All of it is off until you map it in `ir.json` and `tags.json` and turn on the device setting.

### The computer side

- One daemon owns the Bluetooth link. It starts on demand or as a macOS login service, drops the link after `idle_disconnect_s` idle seconds (0 keeps it), and reconnects on the next call.
- The command is `flipper-bridge`, installed from a clone with `uv tool install .`. The built Flipper app ships inside the repository, so you need no ufbt. Update with `git pull`, `uv tool install --reinstall .` and `flipper-bridge setup`; remove with `flipper-bridge uninstall` and `uv tool uninstall flipper-agent-bridge`. In a clone, `./flipper-bridge` runs the same commands.
- Python is fixed at 3.12. uv fetches it by itself, so the Python on your machine does not matter.
- `flipper-bridge setup` shows a numbered header with a progress bar for each step. It ends with what happened, the test command, what to check when something is wrong, and the documentation links.
- `flipper-bridge test` shows "Hello" on the Flipper for 6 seconds and takes the row off again.
- `flipper-bridge --help`, `flipper-bridge help` and the bare `flipper-bridge` list every command in groups.
- The command line: `scan`, `ping`, `info`, `setup`, `uninstall`, `status`, `log`, `connect`, `disconnect`, `test`, `notify`, `ask`, `remove`, `daemon`, `hooks`, `statusline`, `pi`, `settings`, `messages`, `launch`, `ir`, `nfc`, `screen`, `device-log` and the direct device commands.
- `flipper-bridge status` is short (three lines; `--json` prints everything; with no daemon it says `daemon: not running`) and `flipper-bridge log` prints the end of the daemon log (`-n LINES`, `-f` to follow).
- `flipper-bridge disconnect` closes the app on the Flipper and turns the Bluetooth link off, and keeps it off, also across a daemon restart and a restart of the computer, until `flipper-bridge connect` (which tries at once). The same on the Flipper: Settings > General > Disconnect, with a confirm screen. While it is off the hooks still run and nothing is sent, a question goes to the terminal's own prompt, and the MCP tools, `ir send`, `ir learn` and `nfc learn` answer with "the link is off". The direct commands (`ping`, `ls`, `send`, ...) then work without `--force`.
- On macOS the login service starts the daemon at login. With the default settings the daemon does not connect to the Flipper by itself after a restart: the next agent message connects.
- Host settings in `~/.config/flipper-agent-bridge/config.json`: `idle_disconnect_s`, `session_ttl_s`, `permission_wait_s`, `night_mode`, `night_start_h`, `night_end_h`.

### The Flipper app

- A C app for official firmware 1.5.x (`fap/`, built with ufbt). The built app is in `fap/dist/agent_bridge.fap` and in each GitHub release.
- The message parser, the session table, the settings file and the hardware debounce are firmware-free C, tested on the host under ASan and UBSan with fuzz passes.
- The app writes its own log on the SD card. `flipper-bridge device-log` and `flipper_device_log` read it.

### Project

- Documentation: `docs/` and a documentation site (`website/`), with usage, architecture and reference sections.
- Tests: a Python suite with a fake Flipper (no Bluetooth needed) and C host tests. CI runs both, the linter, the app build and the docs site build.
- Dependency updates: Dependabot opens one grouped pull request per week (Python) or month (docs site, actions), and CI merges it when every check passes.

### Security

- The MCP port listens on `127.0.0.1` only and refuses a request whose `Host` or `Origin` header is not the local machine, so a web page cannot reach it through the browser.
- An MCP client cannot answer a question: while a question is open, `flipper_press`, `flipper_open_app` and `flipper_close_app` are refused.
- `flipper_write_file` and the other SD-card tools work under `/ext` only, and cannot write the app's own folders (`/ext/apps`, `/ext/apps_data/agent_bridge`, `/ext/update`).
- The daemon's socket, its log, its saved rows, the launch run logs and Cursor's kept answers are readable by your user only (a `0700` folder, `0600` files).
- A badge rule is matched against a permission request's whole command. A request too long to send whole (over 48 KiB) is never asked on the Flipper: the terminal asks.
- The hook, status line and login service installers quote every path for the shell and for XML, write settings files in one step, keep their mode, and remove only the bridge's own entries on uninstall.
- See [SECURITY.md](SECURITY.md) for what the bridge trusts and what it does not.

### Known limitations

- macOS only is tested. Linux and Windows are untested.
- Official firmware 1.5.x is the one tested.
- A Flipper accepts one Bluetooth connection, so the Flipper phone app must be closed while the daemon holds the link.
- One question is on the screen at a time.
- A queued message reaches a Claude Code session when its turn ends; the bridge never types into a terminal.

[Unreleased]: https://github.com/nikheal25/flipper-agent-bridge/compare/v1.0.19...HEAD
[1.0.19]: https://github.com/nikheal25/flipper-agent-bridge/releases/tag/v1.0.19
[1.0.18]: https://github.com/nikheal25/flipper-agent-bridge/releases/tag/v1.0.18
[1.0.17]: https://github.com/nikheal25/flipper-agent-bridge/releases/tag/v1.0.17
[1.0.16]: https://github.com/nikheal25/flipper-agent-bridge/commit/f4183ec
[1.0.15]: https://github.com/nikheal25/flipper-agent-bridge/commit/ed9cb5a
[1.0.14]: https://github.com/nikheal25/flipper-agent-bridge/commit/2def607
[1.0.13]: https://github.com/nikheal25/flipper-agent-bridge/commit/1f3174c
[1.0.12]: https://github.com/nikheal25/flipper-agent-bridge/commit/a34077d
[1.0.11]: https://github.com/nikheal25/flipper-agent-bridge/commit/325d39e
[1.0.10]: https://github.com/nikheal25/flipper-agent-bridge/commit/06b9c48
[1.0.9]: https://github.com/nikheal25/flipper-agent-bridge/commit/c01b755
[1.0.8]: https://github.com/nikheal25/flipper-agent-bridge/commit/87e55bf
[1.0.7]: https://github.com/nikheal25/flipper-agent-bridge/commit/d189cb2
[1.0.6]: https://github.com/nikheal25/flipper-agent-bridge/commit/9666229
[1.0.5]: https://github.com/nikheal25/flipper-agent-bridge/commit/44a6705
