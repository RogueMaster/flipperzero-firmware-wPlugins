# Buzzes

Back to [[Claude Viewer]]

| When | Buzz | Length |
|---|---|---|
| A limit reaches 80 % | Two pulses | About 0.3 s: 0.1 on, 0.1 off, 0.1 on |
| A limit starts over | One pulse | About 0.1 s |

The lengths come from general knowledge of the firmware's standard patterns. They have not been measured.

- Buzzes only happen while the app is open.
- The motor is only on or off, so its strength cannot be changed. Longer or extra pulses would be easier to notice.
- Vibration must be turned on in the Flipper's settings.
- The 80 % buzz comes when a limit goes from below 80 to 80 or more, not at every update.

## In the code

See `check_alerts` in `claude_viewer.c`. The threshold is `WARN_PERCENT`, and the patterns are `sequence_double_vibro` and `sequence_single_vibro`.

## Test on 2026-12-25

Made-up numbers were sent while the app was open:

| Time | 5-hour limit | Expected |
|---|---|---|
| 17:25:34 | 50 % | Starting value |
| 17:25:49 | 85 % | Two pulses |
| 17:26:00 | 0 % | One pulse |

All three were sent, and the real numbers were put back afterwards.

- [x] Both buzzes were felt
- [x] They are strong enough

The test was repeated from Windows the same day: 50, 85, 0, 85, 0 %. All four buzzes were felt, and they were strong enough.
