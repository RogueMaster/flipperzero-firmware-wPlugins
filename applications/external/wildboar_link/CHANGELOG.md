# Changelog

## Unreleased

- Show when USB powers pin 1 and reserve the 5 V toggle for battery operation.

## 1.0.0-rc.1

- Package the current Wi-Fi, Bluetooth LE, Network Tools, microSD storage, UART diagnostics and power controls as the 1.0 release candidate.
- Add source-build profiles for DevKitC-1 N8R8 and XIAO ESP32S3. Let custom ESP32-S3 builds change UART pins and omit LED Identify through build flags.

- Make English the default for the README, release documentation and Link pages on WildBoar Hub.
- Add a branded antenna mark for the README and site. Publish an English wiring diagram and Flipper interface previews.

## 0.9.9-dev

- Join WPA/WPA2 Personal networks using WPA2, with WPA2 or stronger required by the module.
- Explain why a network cannot be joined, including hidden SSID, unsupported security and missing module capabilities.
- Publish the ZIP, standalone FAP and BIN downloads, USB installers, compatibility checks and clean-flash installation guide.
- Add an experimental ESP32-S3 DevKitC-1 N8 build profile.

## 0.9.8-dev

- Open Network Tools with OK from the connected screen. List gateway ping, IP range, DNS, TCP, mDNS and profiles by name.
- Rename the Wi-Fi tab to Wi-Fi Networks and add a new 10 × 10 app icon for Flipper.
- Add a Home shortcut for pin 1 power. Show the output state and confirm before enabling or disabling it.

## 0.9.7-dev

- Start joining open or saved networks when OK is pressed. Open the keyboard for a new password.
- Add Wi-Fi and BLE action menus for channel analysis, device details, services, rescanning and saved passwords.
- Restore scan selection and loaded results on return. Retain loaded records from the first 48 entries when the module clears its scan. GATT browsing requires a fresh BLE scan.
- Add a visible IP Range shortcut and document the built-in network checks.

## 0.9.6-dev

- Allow the UART utility to repeat complete HELLO/PING/SHUTDOWN sessions and report each session separately.
- Add an explicitly confirmed HTTPS POST for a selected endpoint, with the host, path and fixed body shown before sending.
- Add an offline preflight covering the release archive, hardware record, CI and owner approval.
- Show IP Range results as replies arrive. Ignore late replies after cancellation and display a module timeout.
- Add wiring instructions, an editable revision A adapter, an enclosure concept and a compiled DevKitC-1 N8 profile.
- Add the four-wire revision B adapter with a disconnectable +5 V lead. Use Flipper pin 8 for ground in the wiring guides.

## 0.9.5-dev

- Add IP Range to Network Lab. It sends up to 32 sequential ICMP requests in the selected block of the connected IPv4 subnet and shows progress, replies and a cancel action.

## 0.9.4-dev

- Show the full build version on Home and test tab navigation and wraparound.
- Verify GitHub Actions results and owner approval offline against the SHA-256 of the exact archive.
- Add a Text mode to the HTTP path editor, showing up to 96 bytes of plain-text GET output when the response is HTTP 200 with valid headers.
- Add a confirmed Forget action for a saved Wi-Fi network, including its backup record.

## 0.9.3-dev

- Add the Home, Wi-Fi, BLE, Saved and Hardware tab bar. Use Left/Right to highlight, OK to open and Back to return.
- Update Home, tab hints and scan result layouts, including the active tab below the scan controls.

## 0.9.2-dev

- Store successfully used Wi-Fi networks and passwords on microSD. Reuse the password or enter a replacement on a later connection.
- Bind entries to BSSID, SSID and security type. Recover interrupted writes using two format-versioned records with CRC.

## 0.9.1-dev

- Verify the full embedded build version in both FAPs and the ESP32 image while packaging.
- Tie the hardware acceptance record to the archive SHA-256 and verify logs and results separately for ESP32, Official and Momentum.
- Show the server-reported response length for HTTP and HTTPS when Content-Length is valid.
- Add confirmed, read-only BLE characteristic reads. Show up to 22 bytes in hex and close the connection afterward.

## 0.9.0-dev

- Measure a series of UART pings, read ESP32 counters and save self-test results as JSON. Test missing capabilities and failed self-tests in the simulator.
- Show connection activity and clear old capabilities on an incompatible reply before reconnecting.
- Browse UUIDs and properties for up to 12 GATT characteristics per service.
- Add a path editor for HTTP and HTTPS HEAD/GET on a selected server.
- Add offline verification of the ZIP, manifest and checksums. Include ESP32 and WBLP versions in the manifest.

## 0.8.0-dev

- Add Hardware page indicators and Identify, which lights the ESP32 blue for two seconds and returns a UART acknowledgement.
- Add manual HTTP/HTTPS GET checks showing method, status and latency. Keep certificate and hostname verification for HTTPS.
- Add a hardware acceptance template and strengthen artifact validation.
- Discover up to 24 GATT services after confirmation. Show each service's UUID and type.
- Add the native 10 × 10 monochrome FAP icon, ZIP installation guide and draft Flipper Apps Catalog submission.

## 0.7.0-dev

- Add Hardware pages for ESP32 information, UART counters, ping and reset reason.
- Run ESP32 CRC, WBLP codec and RAM self-tests from Flipper.
- Add confirmed 5 V requests. Release power requested by Link on exit.
- Add the original pixel icon and Home mascot.
- Improve recovery for logs, settings, favorites and server profiles when a copy is damaged or uses a newer format.
- Add the test runner, CI for ESP32 and two FAPs, and the archive packager.

## 0.6.0-dev

- Log Wi-Fi, BLE, mDNS, connection, diagnostics and Signal Tracker activity. Add filters, size limits, confirmed deletion and microSD CSV export.
- Save Wi-Fi and BLE favorites with a long OK and reopen Signal Tracker from the list.
- Save log limits, the default tracking interval and feedback mode.
- Add versioned, CRC-checked recovery copies for stored data while preserving the existing server profile format.
- Test full logs, ring deletion, favorites, interrupted writes and CSV export.

## 0.5.6-dev

- Save up to eight TCP, HTTP and HTTPS profiles. Resolve hostnames again when rerunning a profile, and show the latest result.
- Add matching-entry updates and confirmed removal.
- Alternate two versioned copies with generation counters and CRC so interrupted writes leave a readable copy.
- Test interrupted writes, corrupt and full stores and HTTPS profile reuse after a DNS address change.

## 0.5.5-dev

- Browse HTTP, HTTPS, IPP and SSH services advertised through mDNS on the local network.
- Show the instance, host, IPv4 address and port when available, with up to 16 results per query.
- Check that replies come from the current subnet, limit the request time and clear results on stop or disconnect.
- Test PTR/SRV/A records, compressed names, duplicate and truncated responses, and WBLP dispatch.

## 0.5.4-dev

- Add HTTPS HEAD with DNS hostname, SNI and a built-in trusted CA set.
- Check chain validity dates using the Flipper clock in addition to the SDK's trust and hostname checks.
- Distinguish HTTP status, certificate rejection, TLS errors and invalid time. Abort before HTTP if TLS fails.
- Test expired, premature, missing and untrusted certificates and verify that HTTPS does not fall back to HTTP.

## 0.5.3-dev

- Add HTTP/1.1 HEAD for one selected address and port after a successful TCP check. Show the final status and latency.
- Preserve the DNS name in the Host header and display redirects without following them.
- Test cancellation, timeouts, interim responses, redirects, HTTP 204 and malformed status lines.

## 0.5.2-dev

- Check one TCP address and port with cancellation, timeout and connection timing.
- Open TCP from a DNS result or use the numeric keyboard.
- Distinguish refusal, no route, error and timeout. Close the socket on completion, cancellation or link loss.
- Test address parsing, loopback connections, SO_ERROR and WBLP dispatch.

## 0.5.1-dev

- Send up to three ICMP Echo requests to the current IPv4 gateway and show reply count and mean latency.
- Query the network DNS server for A records, with CNAME and no-address handling.
- Cancel diagnostics on timeout, link loss and leaving Network Lab.
- Test incorrect DNS IDs or questions, truncated replies and name compression.

## 0.5.0-dev

- Add Network Lab and join a selected AP by BSSID. Support open, WPA2 Personal, WPA3 Personal and WPA2/WPA3 Personal.
- Add masked password entry with case and punctuation, and keep Wi-Fi driver settings in RAM.
- Show IPv4, gateway and primary DNS after DHCP. Add timeout, cancellation and disconnect on session loss.
- Test request validation, WPA3 configuration, DHCP, link loss and radio cleanup.

## 0.4.1-dev

- Remove the fixed 24-entry limit for full Wi-Fi scans. Store results in PSRAM with internal RAM fallback and report detected and retained totals.
- Use 16-bit indexes. Include secured networks in passive scans and label hidden SSIDs.
- Show partial results and a channel summary. Hold Up/Down to scroll faster.
- Test more than 255 records, hidden secured APs, allocation pressure and backward compatibility.

## 0.4.0-dev

- Track a selected Wi-Fi AP or BLE device. Graph the last 60 cycles, gaps and session min/max/mean/peak.
- Add pause, sample interval settings, sound and vibration, and microSD CSV export.
- Show Wi-Fi results grouped by channel.
- Reuse the 0.3.0-dev module image. Add history tests and a bench procedure.

## 0.3.0-dev

- Passively scan Bluetooth LE and browse up to 24 devices.
- Show advertised name, address, type, RSSI, flags, Company ID and the first advertised service UUID when available.
- Coordinate Wi-Fi/BLE ownership. Stop the previous scan when switching and report radio release failures.
- Sort BLE results by RSSI and show missing values as RSSI n/a.
- Test advertisement decoding, scan transitions, driver errors and UART session timeout.

## 0.2.0-dev

- Passively scan 2.4 GHz Wi-Fi and display up to 24 results per scan.
- Show SSID, BSSID, RSSI, channel and advertised security.
- Extend WBLP with capability discovery and indexed scan results while preserving existing diagnostics.
- Stop scanning on cancel, session closure or link loss.
- Test Wi-Fi frames and scan lifecycle. Build for ESP32-S3, Official 1.5.1 and Momentum mntm-012.

## Foundation · 2026-12-05

- Add the shared WBLP codec, ESP32 UART service and Flipper diagnostics screen.
- Add UART tools for HELLO, PING, module information and session shutdown.
- Add a macOS/Linux simulator with delay, timeout, disconnect, damaged replies, CRC errors and incompatible protocol versions.
- Add C frame compatibility tests, pseudoterminal tests and a standalone ESP32 bench procedure.
