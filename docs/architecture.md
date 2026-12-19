# Architecture

```mermaid
flowchart TB
    PC[PuTTY] <-->|USB CDC| App[Application loop]
    App <-->|UART 115200| Board[fz-wifi board]
    IRQ[UART callback] --> Buffer[Bounded RX queue]
    Buffer --> App
    App --> Lines[Line and prompt parser]
    Lines --> Recorder[Recording state machine]
    Recorder --> Validator[Incremental PCAP validation]
    Validator --> Join[One PCAP and aligned timestamps]
    Join --> Writer[PCAPNG serializer or explicit legacy PCAP]
    Writer --> SD[SD capture with embedded metadata]
    Buttons[Flipper buttons] --> Menu[Portable menu model]
    Menu --> Discovery[Discovery state machine]
    Menu --> Traffic[Bounded traffic controller]
    Traffic --> Recorder
    Lines --> Traffic
    SD --> Observer[Saved-packet EAPOL observer]
    Observer --> Pair[Bounded structural WPA2 validator]
    Pair --> Traffic
    Observer --> Traffic
    Traffic --> GUI
    Lines --> Discovery
    Discovery --> App
    App --> GUI[Menu and status snapshot]
    Menu --> GUI
```

[Open architecture diagram as SVG](diagrams/architecture.svg).

[`app.c`](../src/app.c) integrates Flipper USB/UART, the terminal command
dispatcher and on-device menus. UART callbacks enqueue bytes and flag overruns.
The application loop schedules commands, parses replies and owns recording and
file operations. GUI callbacks read a mutex-protected text snapshot. Button
events enter a bounded queue.

Host tests compile the same parser, recorder and menu code as the device.
They run `sd_store.c` against storage fakes that simulate I/O failures.

## USB terminal

Companion suspends the Flipper CLI and uses a single USB CDC interface while
running. DTR signals that the host has opened the terminal. The application
loop drains a bounded transmit queue asynchronously, so a slow terminal can
lose output without blocking SD writes.

On the first launch after boot, the [Flipper 1.5.1 CLI](https://github.com/flipperdevices/flipperzero-firmware/blob/1.5.1/applications/services/cli/cli_vcp.c#L153-L171)
can restore an empty USB configuration when it gives up the port. A
[USB mode change](https://github.com/flipperdevices/flipperzero-firmware/blob/1.5.1/targets/f7/furi_hal/furi_hal_usb.c#L324-L358)
disconnects the host. When single CDC is already active, Companion briefly
locks mode changes while the CLI detaches its callbacks. It releases that
lock before installing the app callbacks. An existing USB mode lock prevents
startup and stays with its owner.

After a full 64-byte packet completes, `usb_poll` sends the next queued bytes.
If the queue is empty, it sends one zero-length packet to end the transfer.
This lets Windows return a reply whose length is an exact multiple of 64
without waiting for another command. A session reset clears the pending
terminator and queued text. See the [USB boundary test](testing.md#windows-usb-cdc-packet-boundaries).

Session logs use six-digit filenames and exclusive creation. For a contiguous
sequence, the app doubles the candidate number until it finds a free name,
then searches between the last two probes. This takes at most 40 existence
checks when the next number is available. If the last slot is occupied, the
app can walk back over that occupied tail. Gaps may be skipped. The HIL runner
allows five seconds each for log creation and sync.

## Menu actions

`menu.c` defines each visible label and action together. Both `fw_menu_buttons` and `fw_menu_key` resolve this same definition, including empty or stale selections. Unlabelled Left/OK/Right inputs do nothing. The physical Back key handles navigation, cancellation and dismissal without using a footer slot. Up/Down navigate lists or select scan mode. Startup failure and exit cleanup use the same menu model.

`FwMenu` keeps a bounded history of page IDs. Opening a submenu saves its caller. A discovery result replaces the busy screen, and refreshing a list preserves its original caller. Cancelling a replacement picker restores the previous review and row. Selecting a replacement drops the obsolete review and details from history. About steps back through its detail pages to the artwork before returning to Home.

The app refreshes runtime state immediately before input and before display snapshots. `fw_traffic_menu_operation` and `fw_auto_menu_operation` are shared by rendering and dispatch: active jobs offer left Stop, draining/stopping has no actions, completed jobs offer OK Done. Discovery retains left Cancel. Stop routes to the owning controller and suppresses repeat requests; Done only changes pages. Manual results return to review, whose saved caller leads back through the original client/details/list path. Auto review similarly preserves its caller.

`menu_status.c` observes accepted board job replies/status and their known durations, so Terminal/SD status offers Stop only for a recording or an observed active board job. It does not poll the radio or issue commands. The recorder takes precedence over radio activity while draining PCAP; its `user_stopping` UI latch prevents Stop reappearing after the protocol consumes the stop request. That latch resets at the next recorder start. Board activity is cleared by completion/stop/reset replies or the acknowledged job duration. A job first learned from `STATUS` without a duration remains observed until a later status/completion/reset. The terminal keeps its existing stop commands.

## On-device discovery

Back or Cancel during a short board request immediately hides Cancel and
shows `Cancelling...`. The app holds the UART until the existing prompt or
deadline, ignoring the cancelled reply. No further command is sent. A missing
prompt produces one `Cancelled. No board reply.` notice. Transport faults
still report an error. Operations already running on the board retain their
separate stop acknowledgement and timeout checks.

`menu.c` owns navigation and produces a bounded, mutex-protected display snapshot. It has no Flipper dependencies, so tests exercise navigation unchanged on Windows. The GUI callback only draws the snapshot; it does not send commands, parse UART data or access storage. All model mutations happen on the application loop. The display refreshes every 250 ms, including when USB is disconnected. AP rows retain full SSIDs in 33-byte fields. The GUI uses Flipper’s scrollable-text element for an 80-pixel name region and draws channel/RSSI separately. After a one-second pause, only the highlighted name advances; button input and new discovery results restart that pause. Scrolling uses the same snapshots and performs no UART work.

`discovery.c` owns one asynchronous UART transaction at a time. Every job first queries `status` and requires an idle radio. The AP flow is `wifi scan passive` followed by `wifi aps`; completion requires the scan report, complete bounded list and final prompt. Selection uses `target set BSSID CHANNEL`, then `target show` to confirm identity. Client observation verifies the target again, runs `clients watch 30`, and consumes the automatically emitted final list and prompt. It never waits synchronously for scan completion in the application loop.

APs and clients have separate fixed 32-row tables. Headers, contiguous row indices, MACs, duplicate identities, counts, channels, RSSI, SSID hex and integer bounds are checked before a result is published. SSIDs are decoded for display only, with non-ASCII/control bytes replaced; BSSID/channel remain the identity. A target change invalidates the client snapshot. Board startup, UART loss and manual terminal mutations invalidate cached menu data.

Read/select transactions have three-second deadlines, AP scans 30 seconds and client watching 35 seconds. Cancelling an owned radio job sends `stop` and waits up to five seconds for acknowledgement and prompt. Short transactions consume their pending reply before cancellation completes. Timeouts never retry a scan/start automatically. Without a subsequent board prompt, new menu jobs remain blocked; inspect/reset the board before retrying. Preflight failure never sends Stop to someone else's active job.

The recorder and discovery worker cannot own UART simultaneously. Terminal reconnection reports an active menu job without sending a new board command. Terminal `stop`/Ctrl+C cancels it; other board commands are rejected until the menu releases UART. Local SD status/help remain available. On-device AP/client discovery does not open a PCAP file or start the existing request/capture workflow.

Client lists in ordinary discovery and the Deauth picker share the same MAC/RSSI row renderer and client-details screen. The details screen binds the viewed MAC and AP BSSID and offers **Capture + deauth**, routing into the existing review/start action. It preserves the configured duration and remembers both the details caller and review caller for Back navigation. A changed target/list or reused client index cannot silently retarget the action. Merely opening details or review sends no command.

## Traffic controller and observed EAPOL

`traffic.c` owns one open PCAP for the whole menu workflow, including five-second retry pauses. AP/channel/client are frozen and preflight-checked before each board capture. The recorder uses the existing per-capture read/write/sync/ACK/close protocol, but its finish callback records attempt metadata without closing the SD file. Only workflow completion/cancellation publishes the combined capture. Terminal-started `sd capture` keeps its single-session packet/timestamp behavior; an explicit `.pcap` name also retains byte-exact classic serialization.

Passive mode has one attempt. Request mode has at most three, with one bounded targeted burst per board capture, scheduled after the header ACK and a one-second listening period. Status checks capture/request/client identity, count limits, PMF state and driver result. A timed-out attempt without a complete structurally usable exchange may enter cooldown after confirmed burst completion. Errors and uncertain replies cannot retry. Stop cancels queued work and the retry timer, drains the active capture, and publishes once. Stop in cooldown publishes the already-drained attempts. Errors leave one partial file and do not publish earlier attempts separately.

`pcap_join.c` removes subsequent global headers and rebases each attempt's elapsed timestamps by its Flipper capture-start offset (plus the capture UTC anchor, unless elapsed-only mode was selected). It preserves payload/Radiotap bytes and rejects timestamp overflow/regression. The internal stream budget is at most 3 MiB plus a 24-byte header. PCAPNG preflight conservatively reserves 2 MiB per attempt plus 16 KiB for metadata/overhead; explicit PCAP retains the previous budget. Per-board-capture framing/counters are still validated independently before joining.

The joiner relies on the current board's DATA contract: sequence zero is exactly the 24-byte header; subsequent chunks belong to one record and its first chunk includes the complete 16-byte record header. A 2,319-byte packet can span many chunks. Unsupported split headers or chunks spanning records fail before ACK; the app never acknowledges a header fragment held only in RAM. It transforms a bounded copy, writes/syncs, then commits join state and feeds the observer. Duplicate DATA/ACK recovery stays in the recorder. Skipping an identical later global header refers to the already-synced first header. This contract is exercised against the production `capture.c` implementation.

`eapol.c` holds one packet buffer (2,319 bytes) and 32 station masks. It consumes only bytes that passed CRC/framing checks and were written/synchronized. The observer classifies M1–M4 after AP/client, direction, QoS/HT, LLC/EAPOL and length checks. Masks persist across attempts but never combine different stations. A completed-packet callback feeds `validation.c` without a second packet buffer. Targeted mode ignores other stations before consuming validator capacity.

The structural validator stores at most 64 eligible M1/M2/M3 records (less than 6 KiB), including time, record index, attempt, client, replay, nonce and security profile. M2 selects ordinary RSN-PSK with the supported TKIP/CCMP-128/GCMP-128 pairwise/group matrix in the README. Descriptor type/version must agree across a pair; nonzero key lengths must fit the descriptor profile. Conflicting selected M2 profiles sharing replay/type/version within the pairing window are ambiguous. AP-advertised cipher lists do not establish client selection. Captured SSIDs must be unambiguous. An M2 requires an M1 with equal replay before it or an M3 with the next counter after it, within five seconds and the same attempt/client. Candidate ANonces must agree. Overflow fails closed for structural validation while capture continues within existing limits.

The durable EAPOL observer keeps descriptor type/version masks inside each of its 32 client entries. Multiple versions do not consume additional client slots, and one version's indicators cannot complete another version's pair. Indicators remain observations and may span attempts; the selected structural pair and its profile are reported separately. Schema-3 metadata gains an additive `security_profile` object or `null`.

A durable, structurally eligible M1/M2 or M2/M3 pair initiates Stop/drain once; all four indicators are not required. The final drained packets are checked again: a late conflicting ANonce or SSID can invalidate the earlier candidate. If retry conditions still hold, remaining attempts continue in the same file. Result selection checks supported descriptor versions for each observed client, preferring usable pairs over observation-only masks and then the most indicators within that pair's client/version. A complete valid profile wins over partial pairs. Without any pair, the largest observation mask and its diagnostic remain the fallback. The displayed MAC, indicators and sidecar all refer to the selected client/version; a usable two-message pair triggers early stop and counts as Auto/Batch success only after successful file publication. Neither four boxes nor this structural test verifies the MIC; no password guessing or Hashcat serialization runs on Flipper.

`traffic_view.c` renders the cumulative boxes, attempt, time, validation reason and final result. `app.c` owns all scheduling and storage on the existing loop; GUI callbacks only render snapshots. UART remains owned through cooldown. Schema-3 metadata records aggregate counts, attempt IDs/offsets/counts/reasons, observed client/mask and structural pair record indexes. `mic_verified` is false. All error paths close the shared file while preserving partial artifacts; no retry resumes an app/board restart.

## Automatic multi-client workflow

`automation.c` composes the existing discovery and traffic controllers on the app worker. It does not script menu keys or add board commands. AP selection is verified by discovery before the client watch, and the recorder rechecks the target and capabilities before every capture attempt. `auto_view.c` renders controller snapshots; the GUI callback sends no UART commands.

```mermaid
stateDiagram-v2
    [*] --> Watch: Start on selected AP; create reports
    Watch --> Watch: Empty first observation
    Watch --> Next: Freeze sorted MAC snapshot
    Next --> Capture: Board prompt + synced checkpoint
    Capture --> Capture: Existing same-client retries
    Capture --> Next: Three incomplete attempts; next MAC
    Watch --> Report: Empty second observation / error
    Capture --> Report: Valid saved handshake / exhausted list / error
    Watch --> Stopping: Cancel / fault
    Next --> Stopping: Cancel / fault
    Capture --> Stopping: Cancel / fault
    Stopping --> Report: Controllers idle and capture drained
    Report --> [*]
```

UART ownership covers the entire Auto phase, including gaps between clients. Terminal commands cannot mutate target, clocks or recorder state during the run; local help/status/info and whole-run cancellation remain available. Startup/reset, UART overflow and lost-byte handlers fault Auto as well as its child controllers. A child discovery result is consumed by Auto before normal menu navigation can use it. The worker only starts the next capture after a complete prior result and a board prompt.

The controller holds at most 32 client rows with discovery evidence and per-client results. Sorting uses age, 64-bit TX+RX sum, known RSSI and MAC. No client-table index is sent. Each new client resets `FwTraffic`, including its bounded EAPOL/validation tables and PCAP joiner. The existing three-attempt controller supplies request sequencing, PMF/capability checks, durable indicators, structural validation, per-attempt time isolation and shared-PCAP publication. Incomplete early termination, errors and uncertain deauth completion never cause a new client request.

`auto_report.c` creates exclusive AP/UTC-named `.txt.partial` and `.jsonl.partial` files in `reports/`. Stage transitions sync a readable checkpoint and a full JSON snapshot, including untried clients. Completion adds the final snapshot and detailed text rows, checks sync/close, and publishes JSONL followed by text. A failure preserves remaining artifacts and prevents a success claim. Report formatting scratch space is fixed in the heap-resident App, keeping its 4 KiB worker stack free of large serialization arrays. A run-start UTC anchor advances using monotonic elapsed time for each new client's filename; the existing per-client retry timestamp rules remain intact.

Report snapshots are durable stage checkpoints, not a restartable job queue. After power loss, earlier complete JSONL records describe the last known state. There is no automatic resume, no cross-client validation and no cross-client PCAP merging. The two-hour deadline cancels further work and drains/stops the active controller through its normal bounded cleanup paths.

## Batch scheduler (0.16)

`batch.c` wraps the existing single-AP controller without duplicating it. A fixed 32-entry queue snapshots BSSIDs from a generation-checked AP selection. Discovery increments its generation on every scan/invalidation; refresh scans cannot expand the queue. Each entry stores identity, typed outcome, client/saved counts and a bounded per-AP report basename. There is one shared discovery, Auto, traffic, recorder and validator instance. ARM debug types report 5,776 bytes for `FwBatch`, 2,376 for its report buffers, and 31,296 bytes for the full heap-allocated App (excluding stream buffers, handles, code and the worker stack).

```mermaid
stateDiagram-v2
    [*] --> Next
    Next --> Refresh: Sync checkpoint, passive discovery
    Refresh --> Select: Exact BSSID found, supported security
    Refresh --> Drain: Not rediscovered / unsupported
    Select --> Auto: Target verified with refreshed channel
    Auto --> Drain: Per-AP result / budget / stop / fault
    Drain --> CheckIdle: Child controllers finished, prompt present
    CheckIdle --> Next: Fresh idle reply, checkpoint saved, more APs
    CheckIdle --> Final: Complete / cancelled / fault
    Refresh --> Drain: Cancel / fault / deadline
    Select --> Drain: Cancel / fault / deadline
    Next --> Drain: Cancel / fault / deadline
    Final --> [*]
```

Batch ticks before traffic/recorder ticks so a deadline cancels queued retries before they can be launched. It exclusively ticks Auto and consumes discovery results until finished; ordinary menu result routing is suspended. UART ownership includes refresh, selection, client gaps, cleanup and report checkpoints. USB commands are restricted to local help/status/info and whole-queue cancellation during that ownership. Ctrl+C and reconnect handling check Batch before child owners.

Typed phases/outcomes determine continuation; error messages are diagnostic only. The PMF exception requires a structurally checked DEAUTH status with matching capture/request/client, bounded accepted/attempted counts, no driver error, `state=cancelled`, `reason=pmf_required`, and `pmf_ap=required`. Other errors stop the batch. Cleanup never advances until a new `status` transaction reports `radio=idle` and its prompt arrives. No reply, duplicate/malformed status, non-idle radio or missing prompt terminates the queue. Byte-limit/early incomplete results do not retry further clients within that AP but can advance to another AP after idle confirmation.

Per-AP and whole-batch deadlines use wrap-safe monotonic elapsed time. UTC filenames advance from the initial capture anchor. Stop/deadline cleanup retains complete files and partials and records unstarted entries as `not_run`. `batch_report.c` owns separate TXT/JSONL handles alongside the current per-AP report; it syncs queue snapshots before work and between APs. Final publication checks sync/close/rename, preserves conflicts, and never overwrites an existing report. These checkpoints describe completed work rather than a resumable execution queue.

## Recording protocol

At launch the companion sends an empty carriage return before it accepts terminal input. It waits up to 50 ms for the first 64 bytes or a prompt. If the board reports a rejected input line from before the probe, the companion consumes only the exact invalid-line reply followed by a prompt. It preserves the prompt and passes incomplete responses, other diagnostics and all later replies through normally.

Terminal SD requests report `checking` during preflight. The companion opens the output only after the status and target replies pass validation and both prompts arrive. It announces recording only after the board confirms the start. A rejected preflight creates no file. The recorder consumes trailing guidance through the prompt or the remaining response timeout before returning a single failure report and a terminal prompt.

```mermaid
sequenceDiagram
    participant T as Terminal
    participant F as Flipper
    participant W as Wi-Fi board
    participant S as SD card
    T->>F: sd capture 60 example.pcap
    F->>W: status / target show
    F->>S: Create example.pcap.partial exclusively
    F->>W: capture start 60 EPOCH
    W-->>F: OK capture id=N ...
    loop Each sequence, starting at zero
        F->>W: capture read N SEQ
        W-->>F: DATA / WAIT / END
        alt DATA
            Note over F: Validate identity, sequence, CRC and PCAP framing
            F->>S: Write bytes and sync
            F->>W: capture ack N SEQ
            W-->>F: ACK N SEQ
        else WAIT
            Note over F: Wait briefly and retry read
        else END
            Note over F: Leave transfer loop and validate final status
        end
    end
    F->>W: capture status
    Note over F: Verify stopped/drained state and final counts
    F->>W: capture close N
    F->>S: Close PCAP and write/sync metadata
    F->>S: Publish metadata, then PCAP
    F-->>T: Saved PCAP and metadata
```

[Open recording protocol as SVG](diagrams/protocol.svg).

The worker waits for the board's prompt after each transaction so all associated guidance lines are consumed before sending the next request. Read-only operations and ACKs have bounded retries. Start is not retried. A missing ACK reply retries ACK rather than writing the same DATA twice. If a result arrived but its prompt was lost, an empty command requests another prompt without repeating the operation.

The parser retains at most one 1024-byte UART line, a 256-byte decoded chunk and a small PCAP validation state. Records may cross chunk boundaries. The global header, record lengths, timestamp fraction, Radiotap profile and selected channel are validated incrementally before bytes are accepted. A final PCAP must end at a record boundary and match the board's final counters. The board's 1 MiB capture limit remains unchanged.

The sequence above shows an explicit legacy `.pcap` terminal recording. In menu automation, `capture close` ends one board session but leaves the shared SD file open; metadata and PCAP publication occur once at the end of the complete workflow.

## Failure semantics

The initial implementation synchronizes every written chunk before ACK. This favours error detection and durability but may reduce throughput on slow cards. ACKs protect the transfer; they cannot prevent the board's bounded radio queue from dropping newly received packets. Final drops are reported separately from transfer/file validity.

The writer checks free space and existing final/partial/metadata files, opens new files exclusively, and checks write sizes, synchronization, close and rename results. For explicit classic PCAP, metadata is published before the PCAP; publishing two FAT files is not a transaction. PCAPNG embeds metadata and publishes one final capture, as described below. Neither format has an absolute power-loss durability guarantee on FAT. Partial artifacts are retained for diagnosis; there is no resume across app/board resets.

`capture_name.c` supplies bounded filename sanitization and Europe/Vilnius RTC-to-UTC conversion. The app snapshots UTC once at workflow start (RTC by default; `sd epoch` overrides it), then the store freezes the label, anchor and clock source across retries. Invalid/ambiguous local time is rejected before opening a capture. `sd epoch 0` explicitly retains elapsed-only mode and names files `utc-unset`. Automatic paths reserve all final/partial/JSON variants with numeric collision suffixes. Without a menu AP snapshot, an automatically named terminal recording uses an unknown-AP partial after preflight. The store chooses the final BSSID/UTC name when the file closes and renames the partial last. Metadata records filename, UTC start and clock provenance. The menu label is never injected into packet data or used as evidence for validation. Menu files align attempts using Flipper start-command times, with command-delivery uncertainty. EAPOL counters are observations; only the separate structural result identifies an eligible pair, without cryptographic MIC verification. The app neither converts to Hashcat format nor changes radio capture filters.

## Reference implementations

- [Flipper USB-UART bridge](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/applications/main/gpio/usb_uart_bridge.c): USB/CLI ownership and UART APIs.
- [Flipper storage API](https://developer.flipper.net/flipperzero/doxygen/storage_8h.html): file writes, synchronization, directory management.
- [Marauder companion UART](https://github.com/0xchocolate/flipperzero-wifi-marauder/blob/feature_wifi_marauder_app/wifi_marauder_uart.c): an existing example of routing capture data separately from console text. This app implements the fz-wifi read/ACK protocol, not Marauder's marker protocol.

- [hostap/wpa_supplicant EAPOL-Key definitions](https://w1.fi/wpa_supplicant/devel/wpa__common_8h_source.html): key flags, replay counter, nonce and MIC layout.
- The sibling [wifi-cap2hashcat](https://github.com/securecodelabs/wifi-cap2hashcat-public) parser/matcher defines the supported RSN-PSK profiles and five-second pairing rules. The C validator additionally isolates attempts; it does not generate Hashcat records. An independently parsed joined fixture is accepted by that Rust converter.

## PCAPNG storage (0.19)

`pcapng.c` serializes the validated classic stream into one SHB/IDB and EPBs using
bounded headers and direct chunk writes. It holds no full packet or capture.
The board guarantees the complete 24-byte global header as its own chunk and
each 16-byte record header at the beginning of a record's first chunk; payloads
may span chunks. Every input chunk is represented on SD and synced before ACK.
State advances only after successful writes and sync; source/file byte totals
are separate. The observer still receives the original validated packet bytes.

Finalization serializes schema-3 JSON into an exclusive temporary metadata file,
streams it into a bounded final ISB comment, checks read/write/sync/close results,
removes that temporary file and publishes the completed PCAPNG last. Failures
retain diagnostic partials and do not publish success. No two-file final capture
publication is needed for PCAPNG; FAT still cannot guarantee power-loss atomicity.
Auto/Batch reports retain their existing separate publication rules.

The metadata includes original wire-byte counts, attempts and validation; selected
SSID bytes are recorded separately as `selected_ssid_hex` with `menu_scan`
provenance (or null provenance when unknown). They never replace captured SSID
evidence. Timestamp origin and retry alignment keep their previous semantics.
The shared contract is in `fz-wifi-public/docs/pcapng.md`. The final metadata is limited
to 16 KiB. Explicit `.pcap` names retain classic output and the JSON sidecar.
