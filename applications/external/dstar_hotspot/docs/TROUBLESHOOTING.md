# Troubleshooting

| Symptom | Fix |
|---|---|
| Your radio stays silent for the test, or only buzzes in FM | Rerun the wizard (Settings → Setup wizard): calibrate, then let the test step search |
| During the test your radio shows only green bars, no callsign | It's too close and overloaded. Move a few metres away (another room is fine) and send the test again |
| It worked, then stopped decoding after a while | The Flipper's crystal drifts as it warms up: rerun the wizard's test step |
| The Flipper flashes red, beeps, buzzes and shows "Signal too strong!" | Your radio is overloading its receiver: nothing decodes. Move it a few metres away (distance matters more than power) or use low power |
| The Flipper hears nothing from your radio | Same frequency? Radio in **DV** (not FM)? Too close at high power overloads the Flipper: use low power and a few metres |
| Pi-Star/WPSD: "Unable to read the firmware version" | Set the Flipper's **Settings → USB** to **Pi-Star**, then restart MMDVMHost (or reboot the Pi) |
| USB is on "Pi-Star" and you need the Flipper's command line (qFlipper, updates) | Exit the app, or set USB back to PC. Without touching it: send `FLIPPER-CLI` + Enter on its serial port, e.g. `printf 'FLIPPER-CLI\r' > /dev/ttyACM0` |
| MMDVMHost: "Unable to read the firmware version" | Exit and restart the app on the Flipper (`./flipper-hotspot` does this for you once) |
| A REF reflector refuses the link (gateway log: `D-Plus reply is OKRO`, then `was refused`) | REF reflectors want a registered callsign with terminal entries; an approved callsign with no terminals still gets OKRO (read-only). Register once at [regist.dstargateway.org](https://regist.dstargateway.org/Dstar). After approval, log back in and add the two terminal entries the [instructions](https://regist.dstargateway.org/instructions/) describe: a single space as the Initial, then `Z` with AccessPoint ticked. [Registration Validation](https://regist.dstargateway.org/regcheck/index.php) shows what's on file. Then restart the hotspot (Ctrl-C and run `./flipper-hotspot` again; on Pi-Star, reboot) so the gateway logs in again. Some REF reflectors accept you within minutes, others take longer. XRF, DCS and XLX need none of this |
| Can't unlink a busy reflector | Key up in the gap between other people's transmissions |
| "Listen only on this freq" | Your firmware won't transmit there. Pick another frequency it allows. With a host connected the host's frequency wins: change it there (the frequency you gave `./flipper-hotspot`, or Pi-Star's Radio Frequency) |
| `./flipper-hotspot` says "Still no answer" | Start the app on the Flipper, close qFlipper, and check your user can open the serial port (`ls -l /dev/ttyACM*`; usually `sudo usermod -aG dialout $USER`, then log in again) |
| The wizard keeps saying "Key again for 3 s to check" | It isn't hearing a clean transmission. Check DV mode and the frequency, keep a few metres away, and key for a full 3 seconds. You can also skip with **>** and set the callsign and frequency in Settings |
