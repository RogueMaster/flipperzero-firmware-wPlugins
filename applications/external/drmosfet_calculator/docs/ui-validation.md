# Version 2.5 verification

- Native calculation regression suite including 33 physics/unit checks: PASS.
- Host-side UI test: all 17 science and 34 laboratory forms in English and Polish, step indicators, keypad input, direction toggle, unit conversion, back-edit, programming modes, R/C decoder, language switch and expressions: PASS.
- Official F7 API 88.2 SDK build: PASS. SHA-256 6B6D77FDE00AE81B596061E78B4FE0FF03531B63856FBBB200BE32DD6CF7DD4E.
- Momentum mntm-012 F7 API 87.1 SDK build: PASS. SHA-256 B7D45CE7439266EFB5F5D85BD0CCB99F6D7BEA5993EB28F95CECE1C6F359A0CC.
- The physical Flipper used Momentum mntm-012. API-compatible FAP completed three hardware calculation runs. The final lifecycle build produced 69 result screens and 97 captured form-entry steps identical pixel-for-pixel to the previous visually verified run.
- Lifecycle hardening: wait for Back release before removing the viewport; remove it from GUI before freeing its state. 24 start/exit cycles via the device RPC, including 12 cycles after dismissing the previous reboot notification, completed without a fresh crash. The 12 clean-start exit LCDs matched the clean desktop below the status bar exactly. The old reboot notification was not proof of a new crash.
- Examples: 433 MHz approaching at 360 km/h yields 433.000144 MHz and +144.433277 Hz; at -360 km/h yields 432.999856 MHz and -144.433229 Hz. Cardano p=24, q=-56 gives Delta=1296, A=64, B=-8, x=2; LED 5 V, 2 V, 15 mA gives 200 ohm.
- Official firmware build was compiled, but the live hardware test was conducted on Momentum only. Firmware was not modified.

The matching firmware SDK should be used for sideloading. Use the catalog build matching the installed firmware.
