# Claude Viewer

A small dashboard for your Claude plan limits: how much is used, and how long until each limit resets.

**This app needs a free helper program on your computer.** The Flipper has no internet, so the helper reads your numbers and sends them over USB or Bluetooth.

## Features

- 5-hour limit, weekly limit and, on some plans, a weekly limit for one model
- Countdown to every reset, which goes on after you unplug
- Usage credits spent this month, if you have them turned on
- Buzzes twice when a limit reaches 80 %, and once when a limit starts over, while the app is open
- Never dim: press Down to keep the screen lit while the app is open
- About page: press Left

## What you need

- A paid Claude plan: Pro or higher. **The free plan does not work.**
- A computer with macOS, Linux or Windows, Python 3.9 or newer, and Claude Code, signed in to your plan
- An SD card in the Flipper
- A USB data cable, or Bluetooth on your computer

## How to start

- Get the helper from [github.com/tommfr38/claude-viewer](https://github.com/tommfr38/claude-viewer) and start it
- Close qFlipper and Flipper Lab, because only one program can use the USB port
- Choose USB and plug in the Flipper, or choose Bluetooth
- Open Claude Viewer on the Flipper

Hold Up for 3 seconds to update right away. Press OK in the app to see these steps, and Back to leave.

## Privacy

The helper uses the Claude Code login you already have and never sees your password. Only the plan name, percentages, times and credits spent go to your Flipper. Nothing goes anywhere else.

_Unofficial. Not made or endorsed by Anthropic. Claude is a trademark of Anthropic._
