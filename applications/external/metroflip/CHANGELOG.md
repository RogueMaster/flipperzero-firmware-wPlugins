## Unreleased

## New cards

More than 60 cards, all read without internet. Their formats come from other open source projects, mostly
Metrodroid (see CREDITS.md). Those with a * were checked with the data of a real card, the others only with
made-up cards: please report how they work.

- Calypso: Movilidad Integrada (Mexico City)*, MOBIB (Belgium)*, Lisboa Viva, Venezia Unica, Carta Mobile
  (Pisa), and Envibus, KorriGo, OuRA, Pass Pass, TaM, Tisseo and TransGironde in France. Any other card with a
  purse shows its balance, last top-up and last payments
- Calypso cards of Lyon, Nice, Orleans, Reims, Strasbourg and Porto have a name now. It is from the list of the
  Proxmark project, and was not checked with a card
- MIFARE Classic: OV-chipkaart*, Gautrain (South Africa), Podorozhnik, Kazan, Moscow Social Card, SZPPK, SevPPK,
  SKPPK, Umarsh (ten cities), Zolotaya Korona, Touch 'n Go, RicaricaMi, METRO Q, Warsaw City Card, the first Oyster
  cards, Bilhete Unico and the Bonobus of Cadiz
- MIFARE DESFire: HSL (Helsinki)*, Waltti (39 regions of Finland), the first ORCA cards (Seattle)*, metroCARD
  (Adelaide) and Hafilat (Abu Dhabi)
- MIFARE DESFire, only the number: Istanbulkart, AT HOP, PRESTO, Hop Fastpass*, HOLO*, Nortic, and the cards of
  Vancouver, Atlanta, Miami and Philadelphia
- FeliCa: Kartu Multi Trip (#96) and MRT Jakarta
- Cards with a processor: China T-Union* with the names of 5,500 metro stations, City Union and Shenzhen Tong with
  those of Shanghai, Shenzhen, Hangzhou, Shaoxing and Jiaxing, Beijing, Wuhan, Suzhou, Chengdu, Lingnan Pass, Macau
  Pass, EZ-Link* and NETS FlashPay*, Cashbee (only its trips and payments*), Rail+, NAMANE, MOIBA, K-Cash,
  Snapper, U-Money, and the number of Astana's Transcard* (#107)
- Paper tickets: Compass (#84)*, Ventra*, HSL*, Moscow*, Clipper, Venice and Pisa. The one of Atlanta is
  recognised, but its data is not understood (#100)

## More data of the cards that were supported

- Navigo: gate, device, mission and vehicle of special events too, and the names of seven more stations in the list of
  the metro
- Rav-Kav: all contracts and events, the trips left, and the names of the stations and operators
- go card: whole trips and top-ups with the names of the stations, and the travel pass
- ITSO: tickets, passes, purse, prices, zones and the last trips, with the names of the railway stations. The
  name, number and birthday of the holder stay hidden
- T-Money: last trips with entry, exit, station or stop, distance, fare and the balance after it, last top-ups,
  number, type, issuer and dates. It can be saved now
- Clipper: top-ups (also of a card at the antenna, see below), kind of transport, letters of the vehicles, expiry
  date, and the local time
- CharlieCard: second number (the one with an A). SmartRider: whole trips with start, end, fare and zones, names of
  the train stations, issue date, concession and autoload. Bip!: metro or bus, personal or anonymous
- Troika: name of the ticket, last top-up, and the dates of the layouts 8, C, D, E2 and E4
- Two Cities: all of the card is read, both halves have the same data as a Troika and a Podorozhnik

## Fixes

- Navigo: the zones were mirrored, a pass for the zones 2-3 was shown as 3-4 and one for 4-5 as 1-2
- Navigo: the station Boulogne Pont de Saint-Cloud was called Antony, and La Defense was called Levallois
- ITSO: about one card in ten had a wrong number and expiry date
- SmartRider: the balance was often the older one of two, and "Total Cost" was not the price of the card
- CharlieCard: a balance below zero had no sign, and unused parts of the history were shown as transactions of 2003
- Metromoney: a balance below one lari was shown as 42949671 GEL
- Bip!: top-ups of more than 16,383 pesos were wrong, and empty records were shown as $0 on 00.00.0000
- Troika: some balances were a hundred times too high
- CharlieCard: taps of the same minute could be in the wrong order
- SmartRider: the fare of a trip is the one of both taps
- RENFE Suma 10: most zones had no name. The zone of a MOBILIS 30 was made of a byte that is the same on all of them,
  so it is gone
- Rav-Kav: routes of Egged had the number of the company in front, and a free transfer was shown as paid
- Opus: the date of birth of the holder is not shown any more
- Calypso: cards that insist on the exact length of a record could not be read, and the contracts of the second file
  were left out
- A card of which only some blocks could be read showed zeros as if they were data, like 65535 trips on a CharlieCard
- Opal: a card that was never used had a trip in 1980. Navigo and Opus: no more dates like 00.00.0000 or 01.01.1997
- Saved cards: the number of the chip was missing, so CharlieCard had the number 5-0, Metromoney 0, and Intertic and
  Santo Domingo no number
- RENFE Regular: the region was guessed from the price and is gone
- Calypso: after "Card lost" the card is read again, it did nothing until Back was pressed
- Navigo, Opus and Rav-Kav: some fields came out blank or wrong, like the dates and the tickets left of Navigo
  contracts, the sales agent of Opus and the times of Rav-Kav
- Saved Bip! and Two Cities cards were shown as unknown, and saved Santo Domingo cards as RENFE Regular
- DESFire: a card that was moved during the scan could crash the app, or was shown as locked or without its data. And
  after a failed attempt it had to be lifted twice, holding it still did not help
- No crash any more with ITSO, myki, Opal and nol cards that could not be read completely, with empty key files, and
  when a card answers after the scan was left
- Leaving the app could crash it, if the screen was drawn at that very moment

## Reading cards

- MIFARE DESFire files with records are read. The firmware can not do it, so the top-ups of Clipper and the trips and
  payments of ORCA, HSL and Waltti would be missing
- MIFARE Classic cards that were saved in the NFC app are read with the keys that it has found on them (#106, #108).
  If some are missing, the app names the card and explains how to get them. OK opens the NFC app, and when you leave it,
  Metroflip comes back and scans
- Cards with 2 KB (MIFARE Plus) are read completely if their keys are known
- Calypso: the purse and the number of the card are found on every kind of chip, also on those that only open their
  applications by name
- A card that is moved during the scan is scanned again, it is no longer "unsupported"
- A card that misses one question of the Flipper, or whose answer gets lost, is read anyway. Before, Intertic tickets,
  Calypso cards and those with a processor had to be lifted and put back, and a MIFARE Classic card could be taken for
  another one
- Unknown cards with a processor can be saved with all their answers, to attach them to an issue
- The page for unsupported cards shows the protocol, and the applications of a DESFire card
- A saved card is only deleted after a question. One OK too many in the list of files was enough before
- The first card could not be saved on a new installation
- If a card can not be saved, for example because the SD card is full, it is not lost, the app goes back to its name

## Memory

- Calypso plugin: 30.6 KB of RAM instead of 54.8 KB, although it reads twelve more networks. This should also end the
  crash with Opus cards (#74)
- Main app: 28.9 KB of RAM instead of 29.1 KB. The lists of stations and the credits stay on the SD card
- Every card is read only once, and saved cards are opened with far fewer reads of the SD card
- Most plugins only show the data now, what they had in common is in scenes/plugins/common

## v2.1-beta

## Santo Domingo Parser (Dominican Republic)

- Added Santo Domingo parser for MetroSD / SDGO MIFARE Classic 1K cards
  (Metro, OMSA buses, Teleferico) - dumps and system notes by @DIVIADAR
  - Cash purse balance in Dominican pesos, plus how many Metro rides it buys
  - Metro trip bundles: trips remaining and bundle size (10/20/30)
  - Fare reference for the three modes
  - Recent taps are listed by sequence number only; the per-tap log is not
    fully decoded, so its remaining field is shown raw rather than guessed at
- Card detection works on every card including the hardened SDGO batch, since
  sector 0 carries a shared issuer signature. Reading the purse and trips still
  needs a key file recovered for that UID, as with SmartRider

## BIP Piemonte (GTT) Parser

- Added BIP GTT parser (Turin / Piedmont, Italy) - contributed by @filippo-ferrando
  - Reads up to 4 contracts and 3 recent trips, with load/travel timestamps
  - Handles the card's CET-without-DST clock, converting to local Italian time
  - Contract type and code are shown as raw values - the layout is reverse
    engineered from a single card and only the timestamps are confirmed
  - Trips are matched back to the contract that paid for them
- Unknown Calypso networks now dump the standard ticketing files (contracts,
  events, special events, counters) into the saved file, so a parser can be
  written from a capture without owning the card

## Memory

- Suica icons (~150 images) moved out of the main app into the Suica plugin's
  own asset bundle: 142 fewer entries in the plugin API table, and the image
  data is only resident when a Suica card is actually being read
- Main app no longer compiles plugin sources into the FAP

## v2

## UI Overhaul

- Custom Main Menu - Canvas-based menu with per-item icons and animated selection highlights (NFC pulse, save arrow, ticket slide, info pulse, sparkle)
- Card View System - New multi-page scrollable card result display replacing plain text scroll
  - Inverted header bar with card title, animated icon, and page indicator
  - Full-width field rendering with auto line-split for long values
  - Left/Right page navigation, Up/Down scrolling with scrollbar
  - OK=Save / OK=Delete button in footer
  - Random animated icon (train, wallet, ticket, card) assigned per scan
- Scan Animation - Dolphin NFC scan screen with progressive wave animation and animated "Scanning..." text
- Supported Cards - Converted from plain text to scrollable submenu list with 20 cards by name and city
- Unsupported Card Scene - Card view UI with animated X icon, protocol/lock info, and GitHub reporting link
- Loading Screen - "Parsing card data..." popup when loading saved files (no more menu flash)

## Plugin Migrations (17/19 plugins)

All plugins migrated to the new card view system with structured field display:
Clipper, Opal, myki, ITSO, Nol, Bip!, CharlieCard, GoCard, MetroMoney, SmartRider, Troika, Two Cities, RENFE Suma 10, RENFE Regular, Intertic, T-Mobilitat, TRT

Suica and Calypso excluded (already have custom UIs).

## Custom Icons

- 13 static icons: CardGeneric, Wallet, Calendar, Ticket, Train, Check, Cross, Lock, NfcScan, Save, Info, ArrowLeft, ArrowRight
- 39 animation frames across 13 icon sets for menu and parser animations
- 3 DolphinScan frames (progressive NFC waves from original dolphin image)

## RENFE Regular Parser Rewrite (beta.3)

- Proper date decoding using LSB-first 15-bit DMY format (year+2000 | month | day)
- Card Dates page: card start date, card expiry, price, and tariff from Block 8/12
- Title / Charge page: title start (Block 13), last charge date/time and terminal ID (Block 61)
- Sale History page: sale date/time, terminal, and tariff from Block 57
- Trip history time-of-day decoding from byte5 + (byte6 & 0x07) << 8 formula
- Broader history entry detection (byte2 A6/DE + byte7 0x10) instead of only 4 hardcoded headers
- Transaction classification using byte 2 (A6=entry/check, DE=exit/transfer) and byte 0 bit 0
- Gate direction (IN/OUT) and zone display on trip pages
- Removed bogus region detection patterns that matched random data
- Cleaned up dead code and overly broad bono history scanning

## Bug Fixes (beta.2)

- Suica/FeliCa crash fix - Fixed crash when reading Suica cards with many services. The FeliCa poller was traversing all 60+ services on the card, exhausting memory. Now reads only the needed history blocks directly, avoiding the full traversal.
- Navigo/Calypso AID selection - Fixed newer Navigo cards that reject the legacy CLA 0x94 class byte. Now performs an upfront ISO 7816 SELECT APPLICATION by AID before falling back to Calypso native commands.
- Unknown card scene - Added tick event handling for card view animation on the unsupported card screen.

## Memory Safety and Stability

- Fixed null pointer dereference in main menu draw callback (model freed while view active)
- Fixed card view cleanup order - card view freed by parse scene AFTER plugin unload
- Fixed double nfc_device_alloc leak in metroflip_alloc
- Fixed storage file handle leaks in manage_keyfiles
- Fixed plugin_manager leak when plugin load fails
- Fixed ATR/T-Money fall-through to plugin load after sending WrongCard event
- Fixed unguarded plugin_on_event calls when plugin_manager is NULL
- Replaced all FuriTimer usage with view_dispatcher tick callback to prevent usagefault on app exit
- Added null guards to all draw callbacks
- Cleared view callbacks before freeing in metroflip_free to prevent dangling function pointers
- OV-Chipkaart removed from main menu (still parseable from saved files)
- Show actionable error when plugin fails to load

## Previous Fixes

- Orca changes (FatherDivine)
  - Added Orca AID variant 0xF013F2 based on user testing
  - Fixed array size from 89 to 90 to accommodate new AID entry

- Ventra/Ultralight File Loading Fix (FatherDivine)
  - Added "NTAG/Ultralight" device type string
  - Now loads any Ultralight card even without Ventra signature
  - Files saved by Metroflip now load properly

- Buffer Size Verification (FatherDivine)
  - Verified all static buffer sizes are sufficient for their data formats
  - Fixed get_navigo_service_provider() buffer from 8 to 12 bytes

- Memory Leak Fixes (FatherDivine)
  - read_calypso_data() - Fixed memory leak when data not found
  - get_country_string() - Changed from malloc to static buffer
  - Unused nfc_scanner_alloc() calls - Removed from 8 plugins
  - Transit display functions - Converted to static buffers

- Memory Safety Improvements (FatherDivine)
  - CalypsoCardData initialization - Initialize pointers to NULL for safe cleanup
  - Allocation failure handling - Added NULL checks for malloc returns
  - Cleanup on failure - Added proper cleanup path for card data on early exit
  - NULL checks in cleanup - Added check for ctx->card in calypso_on_exit

- Suica/Octopus Fix
  - Fixed broken FelicaData vs FelicaSystem struct access in suica parser
  - Restored system-code matching for Suica (0x0003) and Octopus (0x8008)

- T-Mobilitat Fix
  - Fixed crash on card read caused by stack overflow from deep scene nesting
  - ATR plugin now defers scene transition via custom event
  - Removed erroneous poller cleanup from tmobilitat_on_exit
  - Card number now displays formatted as XXX XXX XXXCC with control characters

- Calypso/Navigo Stack and Memory Fixes
  - Replaced 11 variable-length arrays with fixed-size buffers to prevent stack overflow on 2KB stack
  - Fixed 3 memory leak paths in navigo.c station lookup
  - Reduced get_token() static buffer from 512 to 64 bytes
  - Added NULL check for CalypsoContext allocation in poller callback

- Allocation Safety (intercode, opus, ravkav)
  - Added NULL checks for cascading malloc calls in all structure-building functions
  - If a nested malloc fails, parent allocations are now properly freed

- calypso_util.c
  - Added NULL checks in get_calypso_node_offset() and get_calypso_node_size()

## v1.0
- Suica Fixes
- New Cards:
- Intertic disposable ST25TB cards adding 21 French cities and companies
- T-Mobilitat can parse card number from historical bytes
- TRT
- Fix a lot of bugs relating mifare classic and stuff

## v0.9

- Fix unsupported card crash
- RENFE Suma 10 support ADDED
- GEG Connect AID added to DESfire list.
- Top Up log parsing and animations.
- 16 new rail lines, including JR lines like Chuo, Negishi, Joban, and Yamanote; and all of Tokyu's operating lines.
- Added support for parsing area codes for future expansion on non-Tokyo areas.
- Added saving function for Suica/Japan Rail IC readings.
- Various bug fixes and safer memory manegements improvements.

## v0.8

- Added 80+ card AIDs (most may not be fully parsed)
- Added more AIDs for DESFire
- Added Calypso card saving support
- Fixed DESFire parsing
- Fixed Navigo crash
- Fixed crash when opening Navigo files after exit
- Fixed Clipper timestamp epoch conversion
- Fixed Calypso file saving

## v0.7

- Fixed the stuck-in-app loop
- Added balance to Rav-Kav
- Added Suica parser
- Stylization updates

## v0.6

- Added a load mode and a save mode to store card info
- Fixed a major bug due to API symbol not existing

## v0.5

Big update!

- Custom API Added: A custom API for Metroflip has been introduced for smoother operation and better scalability
- Parsers Moved to Plugins: All parsers have been moved to individual plugins, loaded from the SD card as '.fal' files
- Scene Optimization: All scenes merged into 'metroflip_scene_parse.c' for simplification
- RAM Usage Reduced: Over 45% reduction in RAM usage
- Navigo Station List: Moved to 'apps_assets'
- Unified Calypso Parser: Thanks to DocSystem
- Rav-Kav Moved to Calypso Parser: Credit to luu176

## v0.4

- Updated Navigo parser (thanks to DocSystem)
  - Now uses a global Calypso parser with defined structures
  - Fixes BusFault and NULL pointer dereferences
- Updated all Desfire parsers (Opal, ITSO, Myki, etc.)
  - Fixed crash when pressing back button while reading
- Fix Charliecard parser

## v0.3

- Added Clipper parser (San Francisco, CA, USA)
- Added Troika parser (Moscow, Russia)
- Added Myki parser (Melbourne, VIC, Australia)
- Added Opal parser (Sydney, NSW, Australia)
- Added ITSO parser (United Kingdom)

## v0.2

- Updated Rav-Kav parsing to show more data like transaction logs
- Added Navigo parser (Paris, France)
- Bug fixes

## v0.1

- Initial release by luu176
