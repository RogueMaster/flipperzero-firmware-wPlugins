# StayLit

A flashlight app for the Flipper Zero. It disables the backlight timeout,
and adds variable backlight brightness control while in the app. This turns
the flipper itself into a low-powered flashlight. Good for reading or maybe
finding something dropped in the dark. The 30 second timeout is annoying
when trying to do this with a Flipper, and I made this to solve that.

## How it works

![the splash screen](docs/screenshots/splash.png)

the splash screen is what shows up when the app opens. a tip up top says
holding the middle button hides the hint, and the hint itself runs along the
bottom, the center button to toggle the light on the far left and the up and
down keys to change the brightness on the far right.

![100 percent](docs/screenshots/100percent.png)

the slider on the right at the top of the range, 100 percent. the bar fills
all the way and the number sits beside it.

![50 percent](docs/screenshots/50percent.png)

halfway down, 50 percent. this is where the panel starts to dim in a way
that actually reads.

![20 percent](docs/screenshots/20percent.png)

the low end, 20 percent, starts to get extremely dim.

![the blank flashlight screen](docs/screenshots/flashlight.png)

the full-power flashlight itself in all its glory. hold the middle button to
hide the hint and the whole screen is just light, with nothing else on it.

## Controls

- tap the middle button to toggle the light on and off
- tap up or down to step the brightness one percent
- hold up or down to sweep the brightness, slow at first and faster as it goes
- hold the middle button to hide the hint at the bottom of the screen
- hold back for half a second to leave, any button ends the goodbye note early

The brightness slider on the right shows the level while it changes, and the
startup tip at the top tells you how to hide the hint.

## Brightness

The level is a percentage from 1 to 100, and the backlight uses PWM dimming
to make a visually stable dimmed screen.

## Notes on the notification service

The notification service owns the backlight and fights apps for it. This app
writes its brightness into the service's setting as well as the panel, holds
the backlight lock with the service's own enforce on message, and pokes the
service every ten seconds so its thirty second off timer never fires. The
display setting found on entry is put back when the goodbye note starts.

## Build and install

This RM build uses the notification service header from the firmware tree.
Run these commands from the RogueMaster firmware root.

    ./fbt fap_stay_lit
    ./fbt launch APPSRC=applications/external/stay_lit

The app installs to /ext/apps/Tools/stay_lit.fap. If the launcher reports the app has
to be closed manually, the flipper is still running it, hold back to leave.

## Assistants

Built with DeepSeek-V4.1-Flash-1214 and Qwen4-35B-A3B.

## License

GPL-3.0. See LICENSE.
