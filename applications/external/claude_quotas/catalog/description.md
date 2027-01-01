See how much of your Claude plan is left in the current 5-hour session and for the week. When your plan has weekly limits for single models, such as Opus or Sonnet, they get their own page.

- **Left / Right**: change page, or remaining and used when there is only one page
- **OK**: remaining, used, then time until each limit resets
- **Hold OK**: English or French
- **Up**: USB or Wi-Fi
- **Down**: ask for a new reading over Wi-Fi or USB
- **Back**: exit

When the connection is lost, the last values stay on screen, in grey, with their age and the cause of the problem.

## What you need

The app shows values sent by a small open source relay that you run yourself. The relay needs Python 3 and Claude Code, signed in with a Claude plan that has usage limits. It asks Claude Code for the data of its own usage screen: it sends no prompt, uses none of your allowance and never opens your credentials.

- **USB**: a computer and a data cable. Close qFlipper before you open the app.
- **Wi-Fi** (optional): the official Wi-Fi Devboard with the firmware of this project, and the relay on a computer or home server of your network.

The same Devboard firmware also serves [Codex Quotas](https://github.com/MrOlim7/codex-quotas-flipper), so one board is enough for both apps.

Read the [installation guide](https://github.com/MrOlim7/claude-quotas-flipper) to set it up.

Unofficial community app, not affiliated with or endorsed by Anthropic.
