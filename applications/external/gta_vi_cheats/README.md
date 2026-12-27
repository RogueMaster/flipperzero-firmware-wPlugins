<p>
  <h1 align="center"><b>Hello, I'm <a href='https://rogue-master.net'><img src="https://raw.githubusercontent.com/RogueMaster/flipperzero-firmware-wPlugins/420/.github/assets/rmlogo.png" width="40%"></a> 👋</b></h1>
</p>
<h1 align="center"><a href='https://discord.gg/gF2bBUzAFe' target='_blank'><img src="https://raw.githubusercontent.com/RogueMaster/flipperzero-firmware-wPlugins/420/.github/assets/Discord.png" alt='Discord' title='Discord'></a>
&nbsp;<a href='https://github.com/RogueMaster/flipperzero-firmware-wPlugins/releases/latest' target='_blank'><img src="https://raw.githubusercontent.com/RogueMaster/flipperzero-firmware-wPlugins/420/.github/assets/Github.png"  alt='Firmware GitHub' title='Firmware GitHub'></a>
&nbsp;<a href='https://www.patreon.com/RogueMaster?filters[tag]=Latest%20Release' target='_blank'><img src="https://raw.githubusercontent.com/RogueMaster/flipperzero-firmware-wPlugins/420/.github/assets/Patreon.png"  alt='Patreon' title='Patreon'></a>
&nbsp;<a href='https://github.com/RogueMaster/awesome-flipperzero-withModules' target='_blank'><img src="https://raw.githubusercontent.com/RogueMaster/flipperzero-firmware-wPlugins/420/.github/assets/Resources.png"  alt='Resources' title='Resources'></a></h1><br>

# GTA VI Companion

**An offline Grand Theft Auto VI Story Mode guide, location reference, and collection tracker for Flipper Zero.**

GTA VI Companion puts collectible checklists, vehicle locations, stunt challenges, optional missions, hidden weapons, bottle messages, property information, cheat inputs, safe and door combinations, and an illustrated loading-screen gallery in a handheld app. It works as a **reference and progress tracker**: it does not connect to the game, enter cheats on your behalf, unlock content, or change an in-game save.

Open **GTA VI Companion** from **Apps → Games** in RM. The guide data and images are packaged with the app; checklist progress and loader preferences are saved to the Flipper's SD card.

## Features

The home screen has 16 icons across two pages. Icons appear in this order, from left to right: **page 1** - Glitches, PS5 Cheats, Xbox Cheats, Collections, Safe & Door Codes, Secret Missions, Randy's Wish List, Moses Drop-Offs; **page 2** - Wyman's Classic Cars, Standout Vehicles, Garages, Houses / Cribs, Dispatch, Mock Loaders, Mock Loader Settings, Quick Guide.

| Menu | What you'll find |
| --- | --- |
| **Glitches** | Stat training, wardrobe and other exploits with patch-specific status. Patched Exploits opens a separate archive. |
| **PS5 Cheats** | PlayStation controller sequences, effects, unlock prerequisites, unverified-input labels, and Patched Exploits. |
| **Xbox Cheats** | Xbox inputs and effects, confidence notes for converted sequences, and Patched Exploits. |
| **Collections** | Individual checklists for collectibles, discoveries, WAiNK scans, special weapons, optional missions, challenges, stunts, activities and wildlife. |
| **Safe & Door Codes** | 74 safe combinations, door codes and puzzle passwords, with location and access clues. |
| **Secret Missions** | 38 checkable optional encounters, hidden weapon finds, cash routes, stat rewards, and Easter eggs, grouped by the earliest known story chapter. Uncertain unlocks appear at the end. |
| **Randy's Wish List** | 22 vehicle requests with pickup clues, access conditions, and delivery progress. |
| **Moses Drop-Offs** | Seven vehicle delivery jobs and their location clues. |
| **Wyman's Classic Cars** | Four restoration checklists with directions to 15 wreck parts, plus a checklist entry for claiming the final car. |
| **Standout Vehicles** | 302 vehicle entries across nine categories, plus alphabetical All Named Standouts (281) and Other Vehicle Pickups (21) checklists. Includes pickup locations, stock storage, access requirements, sale and registration estimates, special liveries and mission rewards. |
| **Garages** | 21 garage entries with location, capacity, acquisition cost, or unlock requirements where known. |
| **Houses / Cribs** | Five story safehouses with locations, chapter access, and facilities. |
| **Dispatch** | Region-based browsing of 988 indexed pickups and activities, with progress tracking and a next-unchecked shortcut. |
| **Mock Loaders** | Gallery of the enabled image sets. The app ships 30 GTA VI and 15 Dungeons & Dolphins images. |
| **Mock Loader Settings** | Enable or disable each image set in the gallery, startup rotation and NFC module transitions. |
| **Quick Guide** | 103 topics covering game versions, patch fixes, mission recovery, stash values, equipment and vehicle issues, app controls, NFC maps, cheat use, live progress, missable rewards, free car registration, randomized safe codes, exploit compatibility, Chapters 1–2 progression and missables, Wyman and Moses progression, relationship and Criminal Profiles, Chapter 3 mission progression, missables, Cartel Heist preparation and outcomes, Chapter 4 progression, VCIA Takedown, Pilot Pete and bank vaults, Chapter 5 progression, finale choices, missables and post-story free roam, individual optional questline guides, all 35 completion requirements, trophy routes, cheat-unlock thresholds, randomized loot, publication and style credit, unique weapon ownership, Standout registration, robbery completion, repeat visits, bank jobs, Stick Ups, Kitty Litter progression, wildlife study, fishing, hunting, race and drone progression, range rewards, stunt credit and sports completion. |

## Using the app

### Menu navigation

Use the **D-pad** to select a menu icon, **OK** to open it, and **Back** to return. The selected feature name appears at the top of the screen.

For collection and vehicle lists:

- **OK** on an item opens its description, location clues, and related notes.
- **Right** in a list, or **OK** in an item detail, checks or unchecks the item.
- **Back** returns to the list; the list header displays the completion count.

All populated entries in these areas have individual **Completed** checkmarks:

| Area | What you can check or uncheck |
| --- | --- |
| **Bridges** | Each **Under the Bridge** crossing, organized by county (202 tracked crossings). |
| **Cars** | Each Randy's Wish List vehicle, Moses drop-off, Wyman's Classic Cars restoration, and Standout Vehicle; garages and houses have their own acquired/visited-style checklists. |
| **Stunts** | Each Stunt Jump, Under the Bridge crossing, Knife Flight, and Base Jump (397 tracked stunts in total). A bridge crossing appears **once** in progress, even when viewed as a stunt. |
| **Collections** | Each cataloged collectible or discovery, plus Special Weapons acquisitions, Optional Missions, Messages in Bottles, and viewed story endings, with individual checkmarks. |

**Right** toggles the selected entry from its list. **OK** opens its details, where the center **Check / Undo** action also toggles completion. An empty category marked *Locations pending* has no entries to check until location data is available. The count in each list header reflects checked entries, and returning to a list updates the checkmark state. All these lists share one persistent tracking system, so checking a bridge or vehicle through a different route does not create a second completion record.

### Installation and memory usage

The app loads its bundled guide data and images as needed to conserve memory. It does not require an internet connection for its built-in checklists or walkthroughs.

Install the Companion FAP with its bundled catalog, collection, image assets, and embedded plugins. The firmware extracts the assets on launch; plugins and gallery images load only when needed.

### NFC source and map links

Press **Right (Emulate)** in a linked collection, vehicle, property, or Dispatch detail to start emulating the best available link immediately. GTA6GPS location pins take priority, followed by GTA6GPS category maps, other interactive maps, map images and guides. Each location or item supports up to four distinct NFC URLs, including category fallbacks. When four item-specific links already exist, no category fallback is added. When multiple distinct URLs are available, press **OK** on the emulation screen to stop NFC and open the scrollable Links list. Use **Up / Down** to browse and **OK** to emulate the selected URL. A single URL emulates directly without a selector. Each option identifies its provider and reference type or location. Bring an unlocked NFC-enabled phone near the Flipper to open the URL.

References may be individual interactive map pins, location-specific guides, map images, or shared category indexes. A text-fragment URL may highlight a named entry in a shared guide. Venue maps and search areas are identified in the link labels.

Wyman’s restoration projects use the same Links list for individual wreck markers and component guides. The restoration retains its own checkmark. Opening Links from NFC highlights the currently emulated link.

The NFC plugin loads on demand, with a mock loading screen when enabled. The active URL appears on the emulation screen and scrolls if necessary. Press **Back** to stop emulation and return directly to the originating vehicle or collection checklist with the same item highlighted. Back from the Links list also returns to that checklist. Dispatch returns to its detail screen instead. Hold **Back** during emulation to exit to the firmware.

The app emulates a temporary firmware-generated NTAG215 NDEF URI and blinks the magenta LED during emulation; it does not write a physical tag, download images, require a Flipper internet connection, or change collection progress. The phone needs internet access to load the source page or its map/images. All Collections and vehicle/property checklist details, including Regional Dispatch, offer a source link. If a pickup-specific reference is unavailable, the link opens a shared guide or category index; use the item directions to identify the target.

Checklist progress is saved automatically to the Flipper Zero SD card. See **Saved progress and backups** for file locations.

For **Secret Missions**, press **OK** to read the walkthrough, **Right** to check or uncheck an entry in the list, or choose **Check / Uncheck** with **OK** in its detail view. The menu shows the number completed out of 38, and completion is restored when the app restarts.

### Saved progress and backups

Collection and Dispatch checkmarks are saved in **`/ext/apps_data/gta_vi_cheats/`** using alternating `progress3.a` and `progress3.b` files (8,192 progress bits). If neither new-format slot is valid, the app imports the newest valid save from `progress2.a` / `progress2.b` (4,096 bits) or, if neither is valid, `progress.a` / `progress.b` (2,048 bits). Both older pairs remain untouched; new checkmarks are saved in the new format. Older app builds cannot read new-format checkmarks.

**Secret Missions** use `secrets.a` and `secrets.b`. **Mock Loader Settings** use `mock_loaders.a` and `mock_loaders.b`. Back up the app’s SD-card data directory before replacing firmware or formatting the card.

### Region-aware Dispatch

Dispatch groups **988 location stops** into **Vice City**, **Leonida Keys**, **Grassrivers**, **Port Gellhorn**, **Ambrosia**, **Mount Kalaga**, **Other areas**, and **All regions**.

Choose a region to open its first unchecked stop. Press **OK** to toggle its checkmark, **Left (Next)** to advance to the next unchecked stop, **Right (Emulate)** to open its location reference, or **Back** to choose another region. Checkmarks are shared with the corresponding collection or vehicle entry.

**Other areas** includes places outside the six main regions and locations without an established region. Alternate spawns can appear under more than one region. Dispatch covers all seven Moses drop-offs and all 22 Randy requests. The home menu has the complete in-app vehicle lists and Standout catalog.

## Completion, trophies and challenges

Quick Guide separates the 35 in-game completion requirements from collection checkmarks, the 55 PS5 trophies (54 Xbox achievements) and individual cheat unlocks. Progress > Stats > 100% Completion appears after the story; eligible earlier progress counts. The completion goals include 200 of 277 base vehicle models, 50 of 66 standard-issue weapons, 100 of 255 animals studied, 100 of 108 WAiNK locations, 15 of 18 card sets, 30 of 40 race wins and 70 of 80 challenges. Standout variants, unique weapon variants, alternate map pins and repeat sightings are not substitutes for distinct game credit. Finish all 42 shooting-range golds and drone trials, all 15 Bret Target Decks and all 33 underwater discoveries. The eight Strangers & Freaks finales are a separate trophy; Fair Game requires one unique hunt for Bret. Keep a clean save before using cheats.

[100% checklist](https://www.powerpyx.com/gta-6-100-completion-checklist-guide/) · [Trophy routes](https://www.powerpyx.com/gta-6-grand-theft-auto-vi-trophy-guide-roadmap/) · [Achievement list](https://www.pcgamer.com/games/grand-theft-auto/gta-6-achievements-list/) · [Cheat unlocks](https://www.powerpyx.com/gta-6-all-cheats/) · [Additional cheat thresholds](https://www.pcgamer.com/games/grand-theft-auto/gta-6-cheats-list/) · [Completion thresholds](https://gtaside.com/tips/gta6/100-percent-completion/).

## GTA VI updates and mission recovery

In Companion **v2.9**, open **Quick Guide → Game versions and updates** on page 1. The latest GTA VI update verified through December 27, 2026 is December 8. The game can show build `930.087.019` even though the [support article](https://support.rockstargames.com/articles/2Xfk96a8GyQSMKFrogTzNL/gtavi-title-update-930-087-001-notes-ps5-xbox-series-x-or-s) keeps the November 30 heading `930.087.001`. Check the date within the article and match your console version.

| Update | PS5 | Xbox Series X/S | In-game fixes |
| --- | --- | --- | --- |
| December 8 | `01.003.001` | `1.0.3.1` | Fully Catered appearing twice or crashing, Power Play photos and whiteboard, and missing explosives after dying in The Cartel Heist. Also covers autosaves, Joey’s Mod Shop, Wanted levels, phone clipping, graphics, store links and text. |
| November 30 | `01.003.000` | `1.0.3.0` | Character switching after Missing Tourists, the It’s a Date marker, the Chapter 2 clock, BuckMe interest, Stunt Jump credit, GPS, partner behavior, activities, weather and Xbox resume speed. |
| [November 23](https://support.rockstargames.com/articles/sN5pEdFYZdlvijKXd6xpJ/grand-theft-auto-vi-launch-updates-ps5-xbox-series-x-or-s) | `01.002.002` | `1.0.2.2` | Story calls, autosaves, crashes, stalled weather, persistent Wanted levels, the deadlift bar and bag handoffs for fencing. |

**Mission fixes and save recovery** explains when to restart, retry a checkpoint or use an earlier manual save. Keep the last working slot intact. The December fix restores explosives lost on a retry. You still need to protect the cargo during Company Property.

**Story workarounds** covers Boobie Time, Caught Slipping, Raul’s call to Lucia, the bank van and the empty wardrobe in Bird in the Hand. **Gear and vehicle issues** covers Scooter Bros icons and missing upgrades, bag sales, body armor and the Xbox lure prompt. These player workarounds can fail on some saves. See [patch and gameplay references](more_sources.md#december-2026-updates-and-workarounds).

## Glitches

Open the Glitches icon on the first home page. The menu contains 28 gameplay guides followed by **Patched Exploits**. The same archive is the final item in both PS5 Cheats and Xbox Cheats. Removed entries begin with `[Removed version X]`, using the PS5 game version; Xbox versions are included in their descriptions. Methods that have not been separately retested use an Unconfirmed label instead.

### Current exploit compatibility

See **Quick Guide → Exploit compatibility** for the game build and individual status summaries. The December 8, 2026 update is PS5 **01.003.001** / Xbox **1.0.3.1**. No built-in D-pad cheat removal has been established; all 61 entries remain.

- **Removed in 01.003.001:** Original stationary crouch/drop/pickup bag value loop (tested on PS5 and Xbox Series X) and phone-induced map clipping (official fix), including the early Thrax garage shortcut. The Nude Bottoms wardrobe method also stopped working in player tests.
- **Removed in 01.003.000:** Original phone first-person camera, Xbox Quick Resume frame-rate trick and mission Zombix. The Hamlet loot reset and armor-based Nude Top method also stopped working in player tests.
- **After the December 8 patch** — Solo ladder, partner cover and the Balsero drone interruption have December 21 gameplay tests. The partner crouch handoff remains the preferred two-character variation. The December 11 street-level Yasmani test and December 19 rooftop variation use different setups.
- **Mixed or limited evidence** — The News app garage exit is timing-sensitive. The Belpoint truck can disappear and the Cottonmouth trunk can lock. Repeat Scooter Bros sales on a specific build, ground duck/drop, capped-bag trunk duplication, three-bag multiplication, Key Cloner bypass and Euroform Semi-God Mode still lack consistent tests.

[Rockstar patch notes](https://support.rockstargames.com/articles/2Xfk96a8GyQSMKFrogTzNL/gtavi-title-update-930-087-001-notes-ps5-xbox-series-x-or-s) · [PS5 stash bag test](https://www.gamesradar.com/games/grand-theft-auto/it-took-19-days-but-rockstar-has-finally-killed-gta-6s-stash-bag-money-exploit/) · [Xbox stash bag test](https://insider-gaming.com/gta-6-glitch-quietly-patched-rockstar-games-seems/) · [Phone clipping fix](https://insider-gaming.com/gta-6-update-fixes-notorious-wall-clipping-glitch/).

### New Glitches guides in v2.9

| Guide | What to do | What to check |
| --- | --- | --- |
| **Hot Dog Stand - Triangle Area** | Buy two hot dogs at Emerald Springs and leave both uneaten. Inside the fenced triangle, select Camera 3. Drop and retrieve the **loaded stash bag**. | Compare the bag value and the actual sale. The December 27 payout claim has no independent confirmation. |
| **10-Slot Sports Car** | Leave two tracker-free, unregistered cars outside your safehouse. Register one ten-slot van per character. Separate them, stand beside the vans and switch characters until a parked car replaces a van. | Check the trunk, registered owner and Scooter Bros delivery. Keep a spare save. |
| **Peacock Bay Card Box** | Enter Fleeca through the garage staff door. Loot the black box beside the copier, then return after an in-game day. | Only mark a new card when its exact name and color match an undiscovered slot. |
| **Solo Ladder Bag Duplication** | Stand with the ladder at your right shoulder. Drop the bag, pick it up and start climbing as the strap swings up. | Compare the value after each climb. Stop when gains slow. Another attempt can erase gains. |
| **Yasmani Rooftop Resale** | Use the ladder on Yasmani’s roof, drop the bag again and look for a sale while the physical bag stays upstairs. | One demonstration. Check the deposit and recover the original before repeating. |
| **Cottonmouth Lake Trunk** | Loot the rusty wreck in the marsh, run east into the trees and return. | Take available goods before leaving. The trunk may stay locked after a trip to a fence. |
| **Gellhorn Church Trucks** | Check the pickup beds by the Center of Praise & Purpose. Drive out of sight and return. | Check for new cases. Cash and goods are separate. |
| **Belpoint Bobcat Loot** | Leave the red Flamingo Bobcat at the ranger station. Drive another vehicle to the pond and back. | Scan the truck first. The loot can respawn or the truck can vanish. The scan counts once. |

See **Quick Guide → Stash bag values and payouts** for examples by loot mix. The displayed value, the buyer’s offer and the amount credited to BuckMe can all differ. Save in a spare slot before testing. [Gameplay references](more_sources.md#december-2026-updates-and-workarounds)

### Emerald Springs hot dog stand

From the Sky Ride marker, walk about 25 m north-northwest to the fork at the water. Look for the red and yellow umbrella near the wooden seats. Buy two hot dogs and keep both uneaten. Enter the triangular corner by the fence. Hold D-pad Down and tap Square/X to select Camera 3. Release the D-pad, open Items with L1/LB then R1/RB, select the loaded stash bag and hold Circle/B to drop it. Retrieve it with Triangle/Y while still in the corner. Stop if the value fails to increase. The exact timing and claimed return remain uncertain.

### Ten-slot sports car

1. Save separately. After Coffee Break, scan two replaceable sports cars with WAiNK. Check both are tracker-free and park them outside your safehouse without registering them.
2. Check two empty cargo vans for ten slots each. Register one to Jason and one to Lucia. Take the vans far apart and leave both characters on foot beside their own van.
3. Hold D-pad Right and press R1/RB to switch. Repeat until a sports car takes a van’s place. Check after every switch. Player tests range from about ten to forty swaps.
4. Inspect the trunk and registration. Request the corresponding van in Scooter Bros and check that the sports car arrives with all ten slots. Test with low-value cargo. Reload the earlier save if ownership or stored vehicles change unexpectedly.

### Free registration and other gameplay methods

- **Free car registration:** Chapter 2 Moses tutorial grants one free registration/respray for an eligible tracker-free car with available storage. Use Find Another to preserve the waiver until the desired car is selected. The early Thrax phone-clipping route is removed; use the normal Chapter 3 route. No reproducible method for unlimited free registrations was established. Standard trackers become eligible at Pay n Spray early in Chapter 3; [PowerPyx confirms](https://www.powerpyx.com/gta-6-how-to-register-advanced-tracker-cars/) that Advanced tracker registration follows Randy's Wish List and Dale Mamba. [Moses registration guide](https://allthings.how/gta-6-how-to-register-a-car/) and [Chapter 2 Thrax walkthrough](https://finalboss.io/gta-6-truffade-thrax-starfish-island).
- **Overfill stash bags / stuck trunk counter:** Unconfirmed on the current build. Do not rely on the patched Hamlet reset or original stationary bag value loop.

- **Max Focus glitch (accelerated gain unconfirmed):** Repeat Market Range Beginner at Rodgers Ranch, fully quitting the result screen before starting again; check the Focus stat of each character. [PowerPyx stat guide](https://www.powerpyx.com/gta-6-how-to-increase-character-stats-health-cardio-focus/) covers basic stat training; [ViceVaulted](https://www.vicevaulted.com/d/gta6-focus-shooting-range-quit-farm) gives an estimate of 5% per exit. This is stat training, not the Unlimited Focus cheat.

- **Police Truck Registration Glitch:** Search for a trailer-towing sheriff or undercover Bison 1800 near Tola Bay or Forest Mill Rd; registration at Pay n Spray is Unconfirmed on the current build. [Guide](https://gta6wiki.eu/guides/gta-6-keep-police-car/).

- **Easy Relationship Boost:** Share drinks and repeat the positive interaction, alternating characters; check whether the actual relationship rating increases. Unconfirmed on the current build. [Guide](https://www.reddit.com/r/gtaglitches/comments/1y6zzrr/gta_6_easy_relationship_boost/).

- **Partner Magazine Refill Glitch:** Give a weapon to your partner and retrieve it; check whether the loaded magazine refills. Reserve ammunition does not increase through this method. Unconfirmed on the current build. [Guide](https://www.reddit.com/r/gtaglitches/comments/1y4y7gj/gta_6_infiniteish_ammo_glitch/).

- **Personal Garage First-Person** — Leave another registered car visible outside a full garage. Open News in the stored car and tap Circle/B while driving out. The timing differs from the earlier open-phone exit. Results vary. [News app timing](https://www.reddit.com/r/gtaglitches/comments/1yjo7db/gta_6_a_new_working_first_person_mode_glitch/) · [Xbox Series X demonstration](https://www.youtube.com/watch?v=up6DtwW3MfI) · [Earlier garage route](https://www.gta6walk.com/news/gta-6-first-person-glitch/).

- **Scooter Bros Vehicle Duplication:** Use two garages, two registered cars and both protagonists. Open the phone in the target car, drive out and request the other car without leaving the seat. Check for the original inside and the copy outside; sell only the outside copy. A December 9 Emerus sale credited $30,000; additional December 9 footage shows the two-garage method after the bag patch. Exact build, repeatability and other sale values remain Unconfirmed. [Steps and sale footage](https://gta6cheatshq.com/news/gta-6-car-duplication-glitch-scooter-bros) · [Additional December 9 footage index](https://heistlounge.com/tools/money-methods).

- **Scooter Bros Remote Bag Sale (Unconfirmed):** Store a loaded bag in one registered car, request another and check the fence sale prompt without retrieving the bag. Confirm actual payment and original bag retention; separate from vehicle duplication and the Yasmani ground-drop method.

- **Key Cloner Bypass Glitch (Unconfirmed):** Tow a locked vehicle with a winch, enter through the Smash Window prompt and switch protagonists twice. Move off Starfish Island first if switching is blocked. Tracker and registration restrictions still apply. Last shown before the December 8 update. [Guide](https://missedingame.com/gta6/guides/key-cloner-bypass).

- **Partner Crouch Bag Duplication:** Preferred method; no cover or nearby object needed. With both protagonists together, select Hand Over Bag (hold D-pad Right, Circle/B), release the D-pad and immediately crouch (Circle/B), then select Hand Over Bag again for the same bag before the first transfer ends. Switch characters if needed to inspect the new value; repeat only while it increases. December 10–11 player demonstrations; sequence clarified December 12. [Crouch timing and values](https://sixstash.com/n/265) · [No-cover demonstrations](https://vicepulse.org/t/gta-6-stash-bag-dupe-glitch-without-a-wall-hand-over-bag).

- **Partner Cover Bag Duplication:** Working on 01.003.001 / 1.0.3.1. Stand near a car or wall with both protagonists. Hand over the bag (hold D-pad Right, Circle/B), immediately enter cover (R1/RB), then repeat the handoff before the first transfer completes. Inspect the recipient’s bag and repeat only while its value increases. [Hands-on test](https://www.gamesradar.com/games/grand-theft-auto/gta-6-fans-discover-new-stash-bag-money-glitch-just-2-days-after-rockstar-killed-the-last-one-ive-tried-it-but-its-harder-to-pull-off/) · [Cover timing](https://www.vice.com/en/article/gta-6-money-glitch-after-patch/).

- **Duck/Drop Bag Duplication:** A separate ground-drop timing variation remains Unconfirmed. The original stationary crouch/drop/pickup method remains in Patched Exploits with its historical instructions. The December 10 controller sequence corresponds to the partner cover handoff controls, not an established solo ground-drop method.

- **Yasmani Ghost Bag Sell:** Drop/walk/drop and pickup/drop variations worked in a December 11 player test. Drop the physical bag outside Yasmani’s shop, check the remaining carried value, sell it if offered, then retrieve and drop the original again. Exact timing, platform and build display were not supplied; use a separate save and confirm actual payment. This is now an active Glitches guide. [Older ghost bag method](https://www.vicehunters.com/find/invisible-bag-resell) · [Remote drop-off payment issue](https://gta6bugs.com/bugs/gta-6-yasmanis-drop-off-doesnt-pay-for-the-bags-551).

- **Drone Trial God Mode:** December 10 and 21 tests show the Balsero drone launch interruption still works. Ordinary fences, weapon wheel and saving may be blocked. Use gas-station Repair, quit the resumed drone race, then check controls and fence loot. Reload the separate save if still blocked. [Activation and recovery](https://www.gamesradar.com/games/grand-theft-auto/gta-6-money-glitch/) · [Xbox test](https://www.reddit.com/r/GTA6unmoderated/comments/1yhrfrf/gta_god_mode_glitch_still_works_after_update/).

- **Euroform Semi-God Mode (Unconfirmed):** The December 11 mod-shop/character-switch method may suppress NPC targeting while retaining more controls than the drone method. Damage and Wanted levels can still occur. Saving and reloading is described as ending the effect, not preserving it. [Gameplay steps](https://www.reddit.com/r/gtaglitches/comments/1yhy1mj/gta_6_new_invisibilitysemi_godmode_glitch_that/).

- **Quick Buck Relationship Glitch (Unconfirmed):** Repeat the La Perle back-room entry after completing the robbery together. Check the relationship rating and avoid unnecessary Criminal Profile damage. [December 7 guide](https://www.vice.com/en/article/gta-6-relationship-glitch/). Normal alternative: [Old Goliath carving](https://www.gta6-creatorlab.com/actualites/gta-vi-arbre-old-goliath-ambrosia-initiales-quick-buck-la-perle-relation?lang=en).

**Additional glitch guides (unconfirmed on the current build):** [illegal operation reset](https://www.vicevaulted.com/d/gta6-illegal-operation-raid-reset-death-glitch), [store cooldown reset](https://www.vicevaulted.com/d/gta6-store-robbery-reset-restart-mission-glitch). Keep a separate manual save.

- **Nude Bottoms Glitch:** Removed in 01.003.001; see Patched Exploits. [December 9 compatibility](https://stupiddope.com/2026/12/gta-vi-bottomless-lucia-glitch-patched-in-december-8-update-1-003-001/).

For mission blockers and autosave recovery, see [GTA VI updates and mission recovery](#gta-vi-updates-and-mission-recovery).

## Secret Missions and Easter eggs

Frampton Island bunker: `3612` is shown in The Final Flush lab; inspect the changed scene after the mission. The Belville simulation garage contains Illuminaughty (Purple) and a meteorite. Both unique playlists have individual poster checklists. The planet-room black hole remains Unconfirmed.

The Four Horsemen puzzle includes both photographed emails, the four-landmark clue order, the sixth (Evergreen) cabin and the upstairs code 7304. [Clue walkthrough](https://games.gg/grand-theft-auto-vi/guides/four-horses-monument-puzzle-solution-rewards-grand-theft-auto-6/). The Cherry Popper T-shirt route identifies the ice cream truck pickup. The red-and-white DriveShaft Devanity is also the [Christine Easter egg](https://gtaculture.com/guides/gta-6-movie-tv-references), not a separate vehicle variant.

**Secret Missions** is a guide to 38 optional activities, hidden weapon pickups, cash opportunities, and Easter eggs. Entries are organized by the **earliest known chapter or prerequisite**: Chapter 1 (with missable opportunities first), later Chapter 1 unlocks, Chapter 2 and its follow-ups, then locations with **unknown story requirements**. Within a chapter, exploration activities can usually be attempted in different orders. Check off activities as you finish them; you can uncheck any entry later. This is a discovery guide, **not** a required mission sequence. The menu uses `C1`, `C1+`, `C2`, `C2+`, and `C3` for approximate story windows; `?` means the chapter requirement has not been established.

| Earliest access | Hidden activity | Location / how to start | Outcome |
| --- | --- | --- | --- |
| Chapter 1 | **Three Sheets talking parrot** | Behind Three Sheets Liquor in Key Lento during Shirley's rum errand | Hidden cash near generator and in safe |
| Chapter 1 only | **Cal's lost drugs** | Follow Cal's text and search the Recreation Area, Burned Houses, Pelican Valley, and Thorpe Adventures circles | Sellable packages; buyer payouts vary (Unconfirmed); missable |
| Chapter 1, *Don Gone* | **Donnie's hidden revolver** | Open Donnie's Blista trunk before destruction | Unique H&L .38; missable |
| Chapter 1 | **Hamlet loot route** | Apollo Aggregates east of Hamlet; check for remaining one-time loot only | Teddy-bear van reset: Patched (community tests); current loot and payout unconfirmed |
| Any chapter | **The Final Flush** | Scan `#NOFLUSHERS` QR poster on Corsair Key; meet Dr. Merle at night in Tequesta | **Permanent stamina increase**, not health |
| Chapter 1 start, Chapter 2 finish | **Kirk's Skunk Ape hunt** | Read a flyer, meet Kirk in the swamp at night, follow his multi-part quest | Cash and unique rifle during the line |
| Chapter 1 / boat | **Derelict Spy Vessel** | Southern Permit Keys, deck hatch in wreck | Suppressed Assassin Nipper .38 pistol |
| Chapter 1 / boat | **Smuggler's boat** | Northern Permit Keys island, shotgun on beach | Smuggler Gorse 425 |
| Chapter 1 | **Crabshack outpost** | Pelican Valley swamps, power box and safe clues | Crabshack VF5 and cash; codes `0072` and `0212` (Unconfirmed) |
| Chapter 1 after *Building a Life* | **Satellite-dish RV bunker** | Balsero junkyard, concealed RV hatch | Type 9 SMG and H-AT launcher |
| Chapter 2 night | **UFO abduction** | Abandoned flashing car on a Kelly County rural road, near Starlet Motel | Hidden encounter and trophy (Unconfirmed) |
| After UFO abduction/dream | **Alien rescue at South Point Airfield** | Dream clue, roof hatch, variable keypad, light puzzle and alien extraction | **Permanent max health, stamina and Focus increases** |
| Any chapter; Jason or Lucia | **Hyde Island Manhunt** | Visit Hyde Island or trigger the Vice City couch-loading encounter; survive and collect gear at boathouse | **Island Poacher FF-50** and total $30,000 (Unconfirmed); no confirmed suppressor |
| Port Gellhorn access, chapter uncertain | **Satan / Circles of Hell** | Open garage in northern Port Gellhorn from midnight to 4 AM, choose *Rock On* | Hellspawn Comshot 12, tattoo and shirt; **no verified health increase** |
| Vice City access, chapter uncertain | **Secret radio stations** | WAiNK poster scans at The Vault and four La Perle/Crosstown shops | Hidden stations |
| Vice City access, tower uncertain | **Literal Easter egg** | Nest atop a high broadcast tower | Short secret scene; no verified material reward |
| Any chapter; Jason or Lucia | **The Backrooms** | Orange container at a dig site on east bank of Lake Tallaloko, north of Millport. | Permanent max stamina increase for the active character; Mind Maze Left Leg Award tattoo unlocked for purchase. |
| Lucia, Chapter 2; potentially missable | **Arthur Morgan Hat** | Southern Port Gellhorn yard sale. | Genuine Cowboy Hat in wardrobe. |
| Chapter 3 No Flusher route; early phone clip removed | **Andrew Node's Thrax** | Ocean Beach headquarters; southern Starfish Island, Sabal Circle. | Tracker-free Thrax; $70,000 registration. |
| Return after the Chapter 1 fire; police zone clears around Chapter 3 | **Dolores the Snake** | Burned house, Key Lento. | Hidden encounter; no new reward established. |
| Jason; chapter unknown | **Backyard Wrestling** | Backyard American Mania ring behind a trailer in Hamlet. | Luchador Mask, Adrenaline and other stat items; card identity not established. |
| Jason; after access to all substations | **Vice City Portal** | Badger R&D tower, Key Lento; Reactor 2, Turtle Head Power Station east of Hamlet. | Tommy Vercetti shirt and Malibu Zombie Bobber (see Standout Vehicles). |
| Boat and diving access; chapter unknown | **Burg Industries Mystery** | Yellow platform east of Key Lento; second station west of Mile Zero Air Station. | Six meteorite pickups; five named facilities are in Underwater Discoveries. |
| Free roam; chapter unknown | **Ride Em Chihuahua** | Frontier Adventure Golf, south Waning Sands. | Animal log entry. |
| Diving access | **Kraken Shipwreck** | Seabed southeast of Gloriana Key. | Easter egg; no confirmed collectible counter or reward. |
| Free roam; chapter unknown | **Immortal Man** | Southern Key Lento, residential decks near Donnie's trailer. | No verified reward. |
| Free roam; chapter unknown | **Deep Roots Memorial** | Deep Roots Memorial Sanctuary northeast of Hamlet, between town and airport. | Developer memorial; no reward. |
| After police zone clears, around mid Chapter 3 | **Key Lento Rainy-Day Fund** | Jason's burned house, Key Lento. | $5,000 regardless of earlier stash amount (Unconfirmed). |
| After Clonin Keys, Makin GS; either protagonist | **Capital Offense** | Glass-fronted showroom in south Vice City; blue Banshee on display. | Capital Offense trophy. |
| Lucia alone after Credit Check | **Bad Luck, I Guess** | Payday Loans store in Little Cuba from the opening mission. | Bad Luck, I Guess trophy. |
| Night; around 1:30 AM (Unconfirmed) | **Lighthouse Ghost Ship** | St. Lucia Lighthouse, Little Hardin Island. | Cursed Knife (Special Weapons); possible ghost scene. |
| Boat access; chapter unknown | **SOS Island Phone** | Tiny island south of Bobcat Key, north of military air base, Leonida Bay. | Hidden video and two meteorites; no separate reward for the mystery. |
| IAA Black Site access; exact story gate not established | **Brainwashed** | North Mariana County, second President bunker. Hatch 085355. | Permanent Focus increase, Brainwashed Right Arm tattoo and Brainwasher 1922 pistol. |
| Free roam; story gate unknown | **Plumber Hats** | Ruins in southwest Moreau, Lummox County; near the old paper mill (Unconfirmed). | Red J and green L hats for Jason and Lucia. |
| Free roam; story requirement not established | **Marbelle Hotel Fog** | NW 8th Street, Crosstown; rear entrance, roof note and ground-floor safe `955214`. | Crowex Ambassador Breakfast watch and $234 (Unconfirmed). |
| Free roam; story gate unknown | **Haymarket Clown** | Haymarket building, Ocean Beach. | Easter egg only; no reward established. |

The in-app entries contain the detailed steps and specific location clues. For Kyle's chemical delivery, see [the FarmFix negotiation and stamina reward](https://getvicekeys.com/guides/gta-6-collect-chemicals-for-kyle). The Hamlet cash route is no longer a dependable farming method; current one-time loot is unconfirmed. The original stationary stash bag value loop was also removed on December 8; see Patched Exploits. The separate partner handoff method does not restore warehouse loot. Some activities have a spoiler-heavy outcome, and certain Chapter 1 opportunities cannot be revisited after the story advances.

Use **Collections → Easter Eggs** for mapped secret references and **Collections → Vice City Portal Route** for the ordered substation maps. Supported Secret Missions include a **Maps** shortcut to the related location detail. Back from NFC restores the map checklist; Back again restores the original Secret Missions list and focus.

**Source confidence:** Gameplay sources and player tests are distinguished from unconfirmed methods; the companion does not execute or test exploits. Names, spawns, unlock chapters, puzzle combinations and rewards can vary or differ between guides. Unknown requirements are explicitly labeled rather than inferred from their location.

### Chapters 1–2 progression and permanent rewards

**Quick Guide** covers both early chapters, optional deadlines, Chapter 1 finances, Wyman and Moses, and relationship and Criminal Profile mechanics, including the Old Goliath carving interaction. Finish Shirley’s two errands before *Tourist Trap*, respond promptly to Lucia’s *Clock Out* invitation, and take Cal’s Rusty Anchor detour before meeting Brian in *Swamped*. During *Don Gone*, collect the aviators in the trailer and the unique revolver from the Blista trunk. Move available savings into BuckMe Family Savings before *Tourist Trap*; ordinary cash, checking and the house stash do not survive the transition.

In Chapter 2, pay Linda $900 during *Behind on Payments* to reclaim Lucia’s pendant if it was taken as collateral. Collect the motel publications and desired cards before *Checking Out*. Wyman’s parking-lot encounter is optional and his restoration strand can continue later. Moses’s tutorial provides the Slim Jim, Scooter Bros and one free eligible registration. Keep separate saves at both chapter cutoffs; aim for both characters to be Professional and the relationship to be Hot Together before the finale.

Walkthroughs: [Mission order](https://www.powerpyx.com/gta-6-full-walkthrough-all-missions/), [Shirley’s rum](https://rarethief.com/gta-vi-get-shirleys-rum-walkthrough/), [Steal the Scooter](https://rarethief.com/gta-vi-steal-the-scooter-walkthrough/), [Cal’s invitation](https://www.gtabase.com/gta-6/missions/ring-the-bell), [Chapter 1 money](https://rarethief.com/do-you-lose-your-money-after-chapter-1-in-gta-vi/), [Linda’s bill](https://www.powerpyx.com/gta-6-behind-on-payments-walkthrough/), [Wyman’s cars](https://rarethief.com/gta-vi-find-cars-for-wyman-guide/), [Moses](https://www.powerpyx.com/gta-6-moses-take-a-vehicle-to-moses-walkthrough/), [Relationship](https://rarethief.com/gta-vi-relationship-levels-how-to-improve-jason-and-lucias-relationship/), [Criminal Profiles](https://www.powerpyx.com/gta-6-criminal-profile-explained/).

### Chapter 3 progression and permanent rewards

**Quick Guide** includes Chapter 3 mission progression, Cartel Heist preparation, Perfect Cartel Heist and Chapter 3 missables. Story objectives can unlock concurrently; the guide uses a representative mission order rather than a mandatory sequence.

| Mission / cutoff | Important reward or decision |
| --- | --- |
| Dealer’s Choice | Choose Pure for the straightforward deal; resolve the payment peacefully for Professional credit. |
| Meet the Heders | Brian’s container job unlocks the Cut-off Tool for both characters. |
| Dubious Provenance | Accept Halifax’s appraisal for his Crowex watch, trust him at the motel, finish Evelyn’s follow-up and spare him for the Professional approach. Collect about $2,500 in valuables and the ’32 Hustler. If initially refused, call before the chapter ends; the first watch may be missed. |
| Credit Check | Unlock the Dye Pack Jammer and bank/payday robbery targets. |
| Clonin’ Keys, Makin’ Gs | Deliver the Zorrusso to Randy in Balsero to unlock his Wish List and retain the Key Cloner. |
| Security Expert | Pick up the B&G Ark Royal Ashore watch from the bedroom dresser in Nicole’s house. Exact variant and separate collection credit are Unconfirmed. |
| Company Property | Preserve all three crates to retain three explosives. Keep a separate pre-mission save. |
| Safe Word | Open the practice safe for Gil’s Kalinga .50 and $1,500; repeat vault practice until Nicole acknowledges a perfect run. |
| The Missing Link | Collect Monty’s pistol from the photo room; obtain all interrogation answers without killing him prematurely. |
| Hidden Charges | Place all three charges on the marked towers. |
| The Cartel Heist | Collect all ten large cash stacks before the alarm for the perfect escape and Nicole’s survival. Finish the Bayside publications, Vanessa’s laptop and garage, and any active timed objectives first. |

**Nicole’s survival:** The perfect escape brings Felipe’s getaway truck. In the emergency escape, Nicole’s death is scripted even if Jason gets her out of the bank initially. Preparation helps maximize available time but does not guarantee the result. Keep separate saves before Company Property and the finale. Exact payouts and whether Halifax’s final choice changes loot are not consistent across walkthroughs.

Walkthroughs: [Chapter 3 mission order](https://gta6helphub.com/guides/gta-6-chapter-3-missions/), [Cut-off Tool](https://www.powerpyx.com/gta-6-meet-the-heders-walkthrough/), [Randy and Key Cloner](https://www.powerpyx.com/gta-6-clonin-keys-makin-gs-steal-the-zorrusso-for-randy-walkthrough/), [Halifax choices](https://www.videogameschronicle.com/guide/gta-6-dubious-provenance-walkthrough-should-you-trust-halifax/), [Security Expert watch](https://www.gtaboom.com/gta-6-security-expert-walkthrough-d1e7/), [The Missing Link](https://www.powerpyx.com/gta-6-the-missing-link-meet-andrea-walkthrough/), [Perfect Cartel Heist](https://www.videogameschronicle.com/guide/gta-6-the-cartel-heist-walkthrough-save-nicole-perfect-ending/), [Heist preparation](https://beebom.com/how-to-save-nicole-in-gta-6-and-complete-the-perfect-cartel-heist/).

### Chapter 4 progression and permanent rewards

**Quick Guide** covers Chapter 4 mission progression, VCIA Takedown preparation and rewards, Chapter 4 missables, and Pilot Pete and bank vaults. Objectives can unlock concurrently; complete timed jobs when they appear.

| Mission / cutoff | Important reward or decision |
| --- | --- |
| Pool Day | Speak to Eddie at the pool bar; ignoring him can prevent his party invitation. Attend solo later and refuse his payment. |
| Company Cars | Santino arranges one personal car per protagonist and unlocks Thompson Court Garage. |
| Party Hard | Pay Abe’s mandatory $75,000 fee via BuckMe. Andrea may offer Bad Driver! on the imperfect Cartel Heist branch. |
| Bad Driver! | Finish before Power Play; spare Felipe for the tracker-free black ’80 Impaler near Lost Heaven Cemetery, or kill him for $20,000 and lose the gift. |
| Making Gainz / Watch It | Finish desired partner activities before the undercover assignment. Choose Jason’s Nola outfit during Watch It. |
| This is a Free Call From… | Respond immediately as Lucia near Hamlet; search Raph’s house and choose the encounter outcome. |
| Power Play | Kordell’s mission follows Child’s Play; photograph the plans on the reverse of the whiteboard. |
| VCIA Takedown | Complete the preparations and Headliners; save before the finale, spare Omar for Professional credit and collect Francisco’s LMG 6 before boarding the van. |
| That’s Where the Money Is… | Finish earlier optional Yasmani tips first. The vault tutorial unlocks eight large-bank jobs and repeatable $10,000 security-van tips. |
| Sunset | Save before the Y Hotel front-desk note. Finish timed objectives and collect unique rewards first. |

**Additional rewards:** Claim KD’s SFB 1000 after Photo/Shoot. Collect Pete’s KZ-59 during Passing the Torch and complete all five flights for Strangers & Freaks credit. If Nate sends Lucia a gift message after VCIA Takedown, check her wardrobe. Eddie’s exact payment demand, Pete’s later rifle availability and the precise conditions for Nate’s gift remain uncertain. Felipe’s branch may be absent after the perfect Chapter 3 escape.

Walkthroughs: [Mission order](https://www.powerpyx.com/gta-6-full-walkthrough-all-missions/), [Chapter 4 missables](https://www.gtavl.com/news/gta-6-chapter-4-missables/), [Felipe and optional jobs](https://gtanswers.com/guides/chapter-4-optional-jobs/), [Power Play](https://www.powerpyx.com/gta-6-power-play-help-kordells-crew-walkthrough/), [VCIA Takedown](https://www.powerpyx.com/gta-6-vcia-takedown-walkthrough/), [Shayna](https://www.powerpyx.com/gta-6-this-is-a-free-call-from-pick-up-shayna-walkthrough/), [Vault tutorial](https://www.powerpyx.com/gta-6-thats-where-the-money-is-wait-at-the-cafe-walkthrough/).

### Optional Missions checklist

**Strangers & Freaks trophy:** The eight qualifying questlines are Merle, Freddie, Kirk, Kyle, Alvan, Yago, Papa Audacity and Pilot Pete. Finish each finale for trophy credit. Yasmani’s ATM tip expires after one in-game day; the Gold Blammer and small-bank tips may be missed by advancing to the Chapter 4 vault tutorial.

The Quick Guide includes individual Merle, Kirk, Alvan, Kyle, Freddie, Yago, Papa Audacity, Billy and Andy routes plus the qualifying trophy roster. Pete’s five flights remain in the Chapter 4 guide. The No Flusher poster mission is separate from the 15 pavement tags. The eight qualifying finales are distinct from the 100 optional tasks for 100% completion. [Questline index](https://www.powerpyx.com/gta-6-all-strangers-freaks-side-missions/) · [Kyle’s chemical delivery](https://rarethief.com/gta-vi-hazardous-materials-walkthrough/) · [Kyle’s finale](https://rarethief.com/gta-vi-buddy-walkthrough/) · [Freddie’s bunker](https://rarethief.com/how-to-unlock-the-hurricane-in-gta-vi/) · [November 30 title update](https://support.rockstargames.com/articles/2Xfk96a8GyQSMKFrogTzNL/gtavi-title-update-930-087-001-notes-ps5-xbox-series-x-or-s).

**Randy’s Wish List:** The 22 tracked names are listed in the [GTA Town roster](https://gtatown.com/garage/randy-wish-list); the [November 27 core-board guide](https://www.gta6walk.com/side-missions/randys-wish-list/) distinguishes 15 board cars plus Zorrusso from later missions and crossed-out candidates. The 22 entries include alternate requests; they are not a mandatory delivery quota. [Delivery Day](https://www.powerpyx.com/gta-6-delivery-day-meet-randy-walkthrough/) awards Supply & Demand, followed by [Collect the Tempesta](https://www.powerpyx.com/gta-6-collect-the-tempesta-walkthrough/).

The **Collections → Optional Missions** checklist tracks **58 mission and side-activity entries**, including Freddie, Dodos Rising, Papa Audacity, Billy, Andy, Yasmani, Tyrone, Dunk, Cal, Eddie, Shayna, Yago, Scarlet Sun, and the bank-vault tutorial. Includes the five pre-release errands for Lucia, Clock Out, vehicle recovery, the Courtyard Bar date, Bad Driver!, Find the Lost Drugs, Hit Avery Pawn, Hit Kingpin Bowling and Dre’Quan’s Gift. Entries describe chapter requirements, missable objectives, and rewards. This checklist is distinct from the Secret Missions home-menu guide.

| Mission strand | Access and location | Important notes |
| --- | --- | --- |
| **Retest Freddie's Defenses** | Freddie's compound north of Lake Leonida, Leonard County. Either character. | Reach Freddie's intercom on the first visit, then wait for his text to start the retest. Completes Strangers & Freaks credit and unlocks hurricanes. Leaving during the hurricane also permits the Dubsta reward; staying is not required. Cash amounts vary. [Walkthrough](https://www.powerpyx.com/gta-6-retest-freddies-defenses-walkthrough/) |
| **Dodos Rising** | Meet Noah near the airport or Rosebud outside the Catalan Key Oceanarium. | Complete *Bring Out the Chimp* and *Sisters of the Sea*, then use Lucia for *Twin Flames* in Watson Bay and *Dodo, Rise!* at Emerald Springs. [Mission index](https://www.powerpyx.com/gta-6-all-strangers-freaks-side-missions/) |
| **Papa Audacity** | Chapter 3. Start *The Unknown Stuntman* at the park on the south end of Ocean Beach. | Six checklist entries cover the stunt tests, AudaCity Sandking reward (Unconfirmed), and the launch party in Tequesta. [First mission](https://www.powerpyx.com/gta-6-the-unknown-stuntman-walkthrough/) |
| **Get Shirley's Rum** | Chapter 1, Key Lento; collect rum from the Three Sheets Liquor clerk for Shirley. | **Missable before Tourist Trap.** Buy the rum before investigating strange bird noises: the shootout may close the shop. |
| **Ring the Bell!** | Chapter 1; Cal's invitation to the Rusty Anchor after *Day Release*. | Visit the bar before meeting Brian for *Swamped*, go for drinks and drive Cal home. The Rusty Anchor shirt and cap become **purchasable**, rather than free mission rewards. |
| **Steal the Scooter** | Chapter 1; Shirley's follow-up call, Peggy's driveway across the water in Key Lento. | Bring the scooter back to Shirley; unavailable after *Tourist Trap*. |
| **Pick Up a Gun** | Chapter 2; Lucia at Gellhorn Outfitters in Port Gellhorn after *Girls' Trip*. | Retrieve locker weapons or purchase a gun; no separate cash reward established. |
| **Kyle / McKittrick Farm** | Lucia; flyer near Starlet Motel, then McKittrick Farm; Chapter 2 start and Chapter 3 follow-ups. | Multi-stage crop-duster, chemical-recovery, and standoff strand; rewards vary by choices. At FarmFix, negotiate a reduced price or offer Kyle's plane as collateral; eat the offered strawberry for the max stamina increase. |
| **Bret Vogel Hunting** | Jason alone, northern Lummox County after *Coffee Break*. | Hunting follow-ups; the **Killtelligence SM-69** is a possible weapon reward (Unconfirmed) and has its own acquisition checkmark. |
| **Yago Limited Race** | Jason; Salton, Vice City, after *Bumper to Bumper*. | Watch for the **limited-time hourglass marker**; $3,800 for first place. |
| **Pilot Pete's Flights** | Jason; Sundown Private Airfield in Chapter 4 after *Pool Day*. | Start *Passing the Torch*; **Pete's KZ-59** lies on the hangar backroom **table**, while safe `3718` is separate loot. Four timed delivery jobs follow, each paying $20,000 for seven on-time drops. The complete five-flight strand pays up to $92,000. The checklist includes aircraft, supplier and deadline details. |

Check mission windows and rewards in the game. Check the in-game phone, map, and mission state for availability; do not assume an optional activity is still accessible after its chapter cutoff. Sources: [PowerPyx optional-missions list](https://www.powerpyx.com/gta-6-all-strangers-freaks-side-missions/) and [Nexzy optional-missions guide](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/gta-6-optional-missions).

**Additional unlockable garages:** Southside Storage (1010 murals), Domestic Timbers (Randy), McClane Garage (post-story Ganado recovery), Scuttlebutt Drive (Cal fishing), and Diablo Roofing (112 AHOL scans). Purchased garages show standard and discounted prices. [Garage acquisition guide](https://www.keengamer.com/articles/guides/gta-6-all-garage-locations-and-prices/).

## Safe & Door Codes

An offline catalog of **74 codes and passwords**. Choose **All codes**, **Mission safes**, **Operations**, **Doors / garages**, **Puzzles / other**, or **Browse by area**. See **Quick Guide → Randomized safe codes** for variable combinations and clue-finding instructions. The area browser groups codes into Vice-Dale / Balsero, Keys / islands, Port Gellhorn, Swamps / Grassrivers, Mariana County, Inland / north, and Other areas. Each entry shows the combination, area, landmark or access instructions, story context when known, and a confidence label. Codes appear at the start of list rows so they are visible on the Flipper's small display.

**Weapon access:** Black Eagle's Balsero warehouse office uses `789987`, and the safe inside uses `031462` to obtain the Kalinga .50. The Pelican Valley research outpost uses password `CLEAVES`, safe `0072`, and boathouse keypad `0212` for the Crabshack VF5. Bunker clues connect the island door (`010317`) and safe (`2975`) to the IAA Black Site hatch (`085355`), reportedly holding the Cold War 556. The Marbelle Hotel safe (`955214`) is reported to contain a collectible watch. Royal Bay Marina uses a variable code: the last four digits of the phone number displayed on the warehouse sign unlock the office safe for Leroy Rook (Bronze). See [KeenGamer - card pickups](https://www.keengamer.com/articles/guides/all-collectible-cards-in-gta-6-locations-sets-prices-and-rewards/). These combinations are also listed in the relevant weapon details. The Black Eagle M306 TMR has a separate reported access route through the stacked boxes and fence.

| Category | Entries | Examples |
| --- | ---: | --- |
| **Mission safes** | **8** | Delights Cabaret `2008`; Donovan Banks & Co. `0104`. |
| **Illegal Operations** | **17** | Nova Auto Junkyard `7777`; Kingpin Bowling `0300`; check the Brooks Boatworks map. |
| **Doors / garages** | **21** | Brian's Lockup `7700`; Key Lento Party House `092319`; Mount Kalaga Tower `69185` (conflicting report). |
| **Puzzles / other** | **28** | Pelican Valley research codes and two text passwords. |
| **Total** | **74** | PINs, text passwords and variable robbery examples. |

At **Father Scrumpy's Red Apple Orchard**, enter `360782` at the farmhouse garage to claim the **Applesauce Bobcat**. At **Southside Storage**, enter `1010` after photographing all five **1010 Murals** to claim the **1010 Cheetah**. Both vehicles have entries in Standout Vehicles.

At **Kingpin Bowling** in Port Gellhorn, the **Gutterball Moreland 850 shotgun is on the northeast pool table**. The **northeast office safe** (reported `0300`, with `0330` in a conflicting guide) holds cash and the southeast room holds the **Crowex Octane 'Orca'** luxury watch. At the **Cottonmouth Lake trailer** on the southwest spit, collectible **Laki Maivia (Bronze)** is in the **safe beneath the kitchen microwave**, opened with `44017`. The highlighted bedroom-wall photos/postcards give the clue. The card and cash are collected together from the microwave safe. [Kingpin Bowling watch](https://gta6.house/library/items/crowex-octane-orca-luxury-watch)

**Vanessa's pink Pfister Growler:** Before **Chapter 3 ends**, inspect the memorial photo (**Muffins**), vanity sketch (**Queen**), and number **15** in the Bayside Apartment, enter `MuffinsQueen15`, and **read the WhatsUp message**. Then find the pink-bow garage on **Del Rio Blvd, La Perle**, through the run-down motel lot past Aline's Thrift Store near Auntie's Place; enter `92665` to claim the car. The garage keypad may not activate before reading the message. The unopened keypad becomes unavailable after Chapter 3; the vehicle has its own existing Standout checklist entry, and the free Del Rio Boulevard Garage is separately tracked (5217). Read Vanessa’s social posts and claim the garage before the chapter ends.

**Leading zeros matter.** Kingpin Bowling uses `0300` (`0330` Unconfirmed). Saber Shipping Facility uses `1122`; Casa Guardia uses `1965`; the Shipping Yard uses `8046`. Mount Kalaga Tower has conflicting codes `69185` and `691865`. South Point Airfield `2341` is also disputed. Certain robbery safes may randomize their combinations; Avery Pawn has reported codes `6499`, `4768` and `4248`. Search the back office, whiteboard, computer or guards; press both sticks (`L3 + R3`) for Focus Mode, use the “Safe Code?” prompt when available, or check Notes on the keypad. The Cigar Import Front door at Palmis Liquor uses `1426`; the cash safe inside is separate. The alien rescue lab code `2314` is a reported example: count the groups of lines in your dream to obtain the applicable code.

**Confidence labels:** *Guide-tested* means the linked guide includes a gameplay test, not that the companion author tested it; *Multiple reports* means more than one source; *Reported* means limited confirmation; *Variable* means the result may differ by session or replay; and *Conflicting* means sources disagree. A `?` beside a code signals uncertainty.

## Special Weapons

The named weapon map guide includes alternate locations and shared pins. A shared pin does not merge two acquisition checkmarks.

Mission and encounter pickups include DWNPLY’s K17 in Headliners, Brian’s 1922 at McClane Garage, the Dumpster Lawyer’s K17 MCD, the Copperheads W-14 in Millport and the Midlife Crisis VF5 during the nighttime airstrip event.

Under **Collections → Special Weapons**, browse **137 weapon pickups, variants and search leads** covering rifles, pistols, SMGs, shotguns, launchers, a knife, and a speargun lead. Each row has a name, location or access clue, and acquisition notes. Many variants also include visual identifiers, such as finishes, engravings, or distinctive markings. Several entries share a location but have independent checkmarks. Some pickup locations are search leads. The 130-name variant roster matches 130 existing app IDs by name or spelling alias. Seven additional ordinary pickups or unidentified leads retain their own checkmarks (IDs 400, 406, 407, 411, 416, 418 and 3770); they are not part of that reference roster. Verify variant ownership in the in-game locker. Keep the separate checklist IDs and compare the gold name in the weapon locker. Map markers may represent alternate locations, approximate mission areas or ordinary pickups; they do not necessarily represent distinct variants. Named retail and mission-area maps are labeled separately from physical weapon pickups. Raul’s two Sunset rifles have separate entries; Monty’s 1922 has an alternate post-mission pool pickup.

**Mark acquired:** select a weapon and press **Right** to check or uncheck it. Press **OK** for details and choose **Check/Undo**. The status reads **Acquired**, the list shows progress, and checkmarks are saved to the app's SD-card progress files. Acquiring one of a paired set does not mark the other.

Example searches include the **Assassin Nipper .38** on a Permit Keys wreck, the **Unpacked Comshot 12** inside a Key Lento house, the **Drug Mule KZ-59** near a sunken Riquezas Keys speedboat, and the **Deever Tech GLR40** plus **Cockroach Xtreme 556** at the Sunrise Motel in Tequesta. Treat these as search areas rather than guaranteed spawns.

The catalog includes **Kingfishers Akulus** (Sunrise RV Park), **Chromium W-10** (La Perle Trap House), **Zodiac Nipper .38** (Ocean Beach Lab), **Quarter Mile ES9** (Chatfield Storage on Waxman Island), **Killtelligence SM-69** (Bret Vogel's hunting strand), **Shark Knife** (a shark cage north of Saint Attaway Islands), **The Patriarch DRX** (submerged vehicle southwest of Kalaga Reservoir), **Deadringer 1922** and **Money Bag 1922** (Moreau River mobile-home area), **Cargo H&L .38** (yellow Scoop container at Port Vice City), **Couch Potato Mustang .357** (suspended couch off Tanglewood Lane), and **Pete's KZ-59 Assault Rifle** (Sundown Private Airfield hangar). These named variants are **guide-reported leads**. Some have broad search areas, conflicting variant names, or limited independent verification; not every entry is a confirmed free pickup.

**Pickup directions:** The **Couch Potato Mustang .357** is hidden in a hanging couch by a mobile home off Tanglewood Ln in Port Gellhorn. Shoot the supporting ropes, then sit on the fallen couch to claim the revolver. The *Bombazo!* publication also has a copy at the Formosa Ave apartments in Hamlet, inside the second ground-floor unit from the right (on the toilet).

**Keep rewards and codes distinct:** The Clunker 556 is in the smaller Brooks Boatworks building near the code map; safe `6823` is in the warehouse pool-table room. The Scrapper VF5C is beside the La Cascara Motel safe room, not inside safe `6969`. The San4San KZ-59 is by the TV in JanJak's adjoining office, and the Marabunta Grande KZ-59 is near the blue container at Nova Auto Junkyard. The Eris Fresh DSG is reported as an Ultimate Edition operation reward.  The **Gutterball Moreland 850** is on the northeast **pool table**, not in the Kingpin Bowling office safe. **Pete's KZ-59** is on the hangar backroom **table**, not in the `3718` safe. **Killtelligence SM-69** is described as a hunting-quest reward, not an Ammu-Nation purchase. Named shop-exclusive variants should not be mistaken for world pickups.

A weapon's detail includes any required combination when known. For example, the Kalinga .50 gives both the office and safe codes; the Crabshack VF5 gives the dock code and optional puzzle chain; and Russo's Pistol and the Cold War 556 list their bunker combinations. Individual acquisition checkmarks are independent even when weapons share a building or puzzle.

Unique weapons use yellow icons, are shared across both protagonists after acquisition, and have fixed configurations. Store-specific variants list the purchase price where known. Donnie's H&L .38 may be permanently missable in Don Gone. The Dazzler DQ-9 is also listed as DW-9; the Jack Sheepe H&L .38 edition requirement is disputed.

**Griffin Shooting Range:** Earn all 18 Griffin golds to unlock the Pocketblast DSG for $2,840. All 24 Rodgers Ranch golds unlock the Nightmare KZ-59 for $2,630; all 42 unlock the Hillinger M306 TMR for $2,550. The Quarter Mile ES9 is in the Chatfield office desk case; the yard safe holds reported $9,000-$10,000 (code `5800`). The Purple Drank Emerus is in the second open waterfront container; open the exit with the security-cabin button. Reported registration $29,900; scan value $32,945-$33,000, with a separate $30,000 Randy offer reported.

**Additional weapon pickups:** Gun Nut SMS-01 (Key Lento), Gil's Kalinga .50 (Safe Word), Monty's 1992 (The Missing Link), Caminos Signature K17 (Ultimate Edition), and Mahi Nipper .38 (conflicting store/mine reports). Save before the two Chapter 3 missions to avoid missing their pickups.

**Tyrone’s W-10:** Finish Spin On This, wait for Collect Tyrone’s Gift and collect the gold SMG as Jason from the kitchen counter beside the arcade cabinet in Tyrone’s La Perle apartment. [Gift walkthrough](https://grandsix.gg/missions/collect-tyrones-gift/).

**Additional weapon variants:** Marabunta Grande Hobo (Hamlet Storage), Shack Attack W-14 (Richardson Hunting Supplies), Donnie's Knife (Big Pine farm) and Candy Suxxx Bat (Peacock Estates mansion). Russo's pistol is a Duke 1922 variant; the alternate 1992 name is Unconfirmed.

**Weapon sublists:** World Finds & Leads, Operation Weapons, and Shops & Rewards each have their own checklist. The catalog includes unique variants and ordinary weapon leads; its 137 entries are not the game's 130 unique-variant counter. In the weapon locker, select the base gun and open Variants to reclaim acquired unique weapons. Personal Ultimate Edition weapons may be character-specific. The Convict Kalinga .50 is reported in a collapsed prison escape tunnel; the Mister Mangrove Laird 350 is awarded during Kirk's final hunt. Other reported weapons have uncertain access requirements, as indicated in their entries.

Named variant map references include GTA6GPS and alternate GTA6 Maps pins. Shared venues and conflicting retailer or acquisition reports remain labeled; a map reference alone does not establish a unique pickup or mission unlock.

**Weapon variants:** The checklist includes unique variants and ordinary weapon pickups. Some variant names, store restrictions and acquisition routes remain uncertain. The game lists 130 variants; naming and acquisition details differ between guides. Verify the weapon name in your inventory before checking an entry.

### Chapter 5 progression and finale preparation

**Quick Guide** includes the Chapter 5 mission sequence, Operation Savage Glory, Protective Custody choices, finale preparation, missable rewards and post-story free roam. Doggie Bag and VC Baby can be completed in either order after Taking Liberties; both are required for Operation Savage Glory. Vinny and Liz have fixed story deaths. During Protective Custody, the warehouse encounter can determine whether Fitzroy survives.

After Honest Abe, pay the separate $150,000 fee from BuckMe checking and wait for his call. Save before returning to the law office; Postpone preserves free roam. Aim for both Professional profiles, Hot Together and $2M in Family Savings. The $2.5M epilogue payment is not the pre-finale savings target. After the credits, free roam returns with cash and balances intact; the relationship is locked, but Criminal Profiles and savings can still change. Previously expired opportunities do not automatically return.

Walkthroughs: [Chapter 5 mission order](https://gta6wiki.eu/missions/chapter-5/), [Operation Savage Glory](https://rarethief.com/gta-vi-operation-savage-glory-walkthrough/), [Protective Custody](https://rarethief.com/gta-vi-protective-custody-walkthrough/), [Best ending](https://rarethief.com/how-to-get-the-best-ending-in-gta-vi/), [Family Savings and post-story access](https://rarethief.com/do-you-lose-your-money-at-the-end-of-gta-vi/), [Raul’s Coquette Classic](https://www.gtabase.com/gta-6/vehicles/rauls-coquette-classic).

## Endings

**Major story spoilers.** Collections → Endings tracks 14 finale routes and scene variations, including a bridge variation whose exact trigger is still unknown. These are checklist labels, not an official count of distinct endings. Keep a manual save before Meet Abe in Chapter 5; Postpone leaves time to prepare. Relationship, both Criminal Profiles, Family Savings and the Méndez choice affect the finale. After the credits, free roam resumes before the final missions. The relationship remains fixed; preserve an earlier save for different relationship outcomes.

Press **Right** to toggle an ending's checkmark or **OK** to view requirements and use Check / Undo.

| Ending | Preparation and choice |
| --- | --- |
| **The Swamp** | Together; Take Deal. Exact profile and savings limits unknown. |
| **The Sacrifice** | Broken up, Hardened, below $2M is one documented setup; rooftop → Stay Down. Méndez route uncertain. |
| **Defend Jason** | Below $2M; rooftop → Defend Jason. Exact route and profile thresholds unknown. |
| **No Surrender** | Together; below $2M; shoot Méndez → No Surrender. |
| **No Surrender + 2 Years** | Together; $2M; Professional is a documented setup; shoot Méndez → No Surrender. |
| **Swim for It - Armed** | Together; Psycho/Irredeemable; below $2M; shoot → Swim for It. |
| **Armed Swim + 2 Years** | Same armed route, with $2M saved. |
| **Swim for It - Unarmed** | Hot Together; Professional/Hardened; below $2M; shoot → Swim for It → Exit. |
| **Happily Ever After** | Aim for Hot Together (3/4 has also worked); both Professional; $2M; shoot → Swim for It → Exit. |
| **Jason Escapes with Rocco** | Break up; both Professional; $500K–$1M is one setup. Try Take Deal or Shoot from separate saves; route uncertain. |
| **Sacrifice + Savings** | Broken up, both Psycho, $2M is one setup; rooftop → Stay Down. Méndez route and custody outcome uncertain. |
| **Defend Jason + Savings** | Broken up, both Psycho, $2M is one setup; rooftop → Defend Jason. Méndez route uncertain. |
| **Separated - Both Survive** | Break up; both Professional; $2M; shoot Méndez. |
| **No Surrender - Breakthrough (?)** | Together; below $2M; shoot → No Surrender; try to pass the initial blockade. Precise scene trigger unknown. |

[Ending walkthrough](https://www.powerpyx.com/gta-6-all-endings-guide/) · [Additional variations](https://beebom.com/gta-6-endings/) · [Ending outcomes](https://www.pcgamer.com/games/grand-theft-auto/gta-6-endings/).

## Collections and exploration

Select **Collections** to browse categories and individual sets. Each entry provides the available location, landmark, chapter, or activity clue and a checkmark for tracking completion.

| Collection or activity | Content |
| --- | --- |
| **Collectible Cards** | **480 cards across 18 sets**, organized by card set with pickup clues. Random Card Pickups covers 52 container locations; these are not additional card identities. The [GTA6GPS yellow loot box directory](https://gta6gps.com/map/game/loot-boxes) supplements Random Card Pickups and Location Search Leads (Marbles). Contents vary, and the Hamlet marker may overlap another reported pickup. John Morgan (Dusty Pink) may be on a floor-level poster at the back of the cream villa's garage on Casanova Island. All 480 named entries have individual map or targeted pickup guide references; some pickups have approximate or conflicting locations. Blake Balls (Bronze) and Anthony Herndon (Bronze) include alternate named maps and illustrated pickup guides; compare the landmarks before marking the card. Individual GTA6GPS links are available where the card identity and location match; uncertain card variants are labeled Unconfirmed. All 90 entries across the three dancer sets (36 Jack of Hearts, 36 NINE1NINE and 18 Delights) include individual timestamped pickup walkthroughs in the NFC selector. The [Jack of Hearts walkthrough](https://www.youtube.com/watch?v=LTbw8B0DQHA) and [location guide](https://gta6vcity.com/en/guides/gta6-jack-of-hearts-cards/) supplement the individual maps. Additional screenshot-derived [GTA6Direct card maps](https://gta6direct.com/shared/collectibles/collectible-cards) and [Cavaliers Gaming pickup walkthroughs](https://www.cavaliersgaming.com/games/gta-6/collectible-cards/) supplement the named entries. Progress-menu slot numbers are included for the complete Vice City Flamingos, Club De Fútbol, Nine1Nine, Legends of Ratface and Right Wing sets, in addition to the other numbered sets. Individual non-dancer pickup videos are also available; source color discrepancies are noted. The Dominant card includes an approximate community map and landmark guide. Wokester (Blue) and Side Effect (Light Blue) have named marker references; verify variant labels in-game. |
| **WAiNK** | **31 landmarks**, **35 curiosities**, **23 sculptures**, and **all 15 No Flusher tags**, with identifying landmarks and scan instructions where available. |
| **Peewees Billboards** | **4 roadside billboards** with approach directions, the correct face to scan, and instructions for claiming the Belville clothing reward. |
| **AHOL Street Art** | **112 art scans** organized by art type, including an option to mark a whole type complete. Each piece has an individual named guide reference and a numbered map or photographic location reference. Landmark maps are labeled separately. The [GTA6GPS street art directory](https://gta6gps.com/map/game/street-art) also provides a numbered Cone 246 map and probable alternate maps for Mattress 72 and Buckets 274. |
| **1010 Murals** | **5 photo locations**, marked viewpoints, camera instructions and the free 1010 Cheetah and garage at Southside Storage, code `1010`. |
| **Kenton’s Treasures** | **7 named treasure sets**, with relic lists, dive-site directions, and individual search clues for the five named wreck sets. |
| **Underwater Discoveries** | **33 named discoveries**: six existing wrecks, five numbered Burg facilities, the Underwater Hotel and other seabed sites. Includes location-specific map references for all 33 discoveries, numbered guide maps, and separate alternate lab locations. Screenshot-based locations are approximate; unresolved locations are labeled Unconfirmed. |
| **Magazines, Books & Comics** | **27 reading entries**, including *Law & Litigation in Leonida*. That Hamlet copy has a location and an unconfirmed contribution to the game's 27-title counter. |
| **Book Swaps** | **7 Little Library locations**. The eighth marker in one community directory is a second listing of Killer Prom in Key Lento, not an established eighth library. |
| **Meditations** | **18 character-specific completions** across **10 places**, with separate Jason and Lucia entries when applicable. |
| **Cocaine Flamingos** | **125 numbered destruction targets**, grouped by geographic area. Matched entries include numbered references to the [complete 125-location illustrated route](https://www.powerpyx.com/gta-6-all-cocaine-flamingo-locations/) and [interactive route map](https://gta6direct.com/shared/collectibles/cocaine-flamingos). The 53 alternate search locations are under Flamingo Search Leads and do not count toward the 125 destruction targets. Check the in-game counter. Numbered [GTA Culture maps](https://gtaculture.com/map/cocaine-flamingos) include shared sites for closely grouped figures. |
| **Unique Playlists** | **2 playlists** and **5 related poster locations**. |
| **Discovered Styles** | **84 entries**: 13 Jason magazine styles, 15 Lucia magazine styles, 22 tattoo checklist records (including paired designs and an unidentified marker), and 34 luxury watches. Alternate watch locations are under Location Search Leads. |
| **Optional Missions** | **58 mission and side-activity entries**, with character, earliest chapter, missability, and reward clues. Distinct from the Secret Missions home-menu guide. |
| **Messages in Bottles** | **6 numbered shoreline pickups** around Key Lento and the Shoeless Keys. These have their own checklist and do not count toward publications or Book Swaps. |
| **Missing Persons investigation** | **5 checkable investigation stages**: Starlet Motel poster and warehouse, three missing-tourist reports, and the optional warehouse/mine finale. The guide has **three victims, not five**. |
| **Meteorite Chunks** | **166 locations and search leads** across Keys, Coast & Islands and Mainland & Caves, with terrain, access, and nearby-landmark clues. |
| **Stunt Jumps** | **130 launch points** grouped by county, with approach tips, optional goals and video times. |
| **Under the Bridge** | **202 bridge crossings**, with suggested aircraft, difficulty and crossing details. |
| **Knife Flights** | **40 aircraft gaps** with approach and alignment tips. |
| **Base Jumps** | **25 jump starts** with routes to the parachute, landing landmarks and par times. |
| **Flamingo Search Leads** | **53 alternate search locations**, with separate search checkmarks; these do not count toward the 125 destruction targets. |
| **Location Search Leads** | **405 checkable search areas** for alternate pickups, unidentified items, vehicle sightings, lab and street art locations, hunting regions, roadside encounters and additional map markers. Search checkmarks do not establish unique collectible credit. |
| **Easter Eggs** | 27 optional discoveries and secret-route references, separate from Secret Missions completion. |
| **Vice City Portal Route** | 14 mapped steps: radio tower, 12 substations and Reactor 2. |
| **Endings** | **14 finale routes and scene variations**, with requirements, choices and outcomes. |

**Peewees Chicken Challenge:** Find Mr Enigma’s sponsored Snapmatic post, scan the west faces in Vice-Dale and Mariana and the north faces in Leonard and Lummox. After all four scans, use the Chicken Challenge messages to solve BELVILLE, then visit the restaurant in Belville and select Collect Prize with the manager. Both characters receive the cap and shirt; wearing the set reportedly grants free Peewees meals. See the [billboard walkthrough](https://gta-walkthrough.com/gta-6-peewees-billboards/).

**Collectible card maps:** Named cards and color variants include individual or alternate NFC references from the [GTA6 Maps card directory](https://gta6-maps.net/categories/collectible-cards) and [GTA6GPS card directory](https://gta6gps.com/map/game/collectible-cards). These cover sports, club, dancer and comic card sets. Compare the reported pickup and card color in-game; unspecified colors, the Tusi/Junior Taufua naming discrepancy and conflicting locations remain provisional. Alternate sightings do not create separate collection credit. The [John Morgan marker](https://gta6gps.com/?p=pin-918402) does not identify a color.

**Luxury watches and styles:** [Gene’s encounter](https://gta6.house/library/items/novak-lauret-haute-grandeur-luxury-watch) awards Novak Laurent Haute Grandeur when the player covers for him; consult the [choice guide](https://gta6-help.com/en/gta-6/random-events/gene-naked-man-ocean-beach/). Unidentified watch locations near El Gabeto, Emilio Auto Center, Melody Theater and Fire Rescue Station 35 are search leads, not distinct watch models. The Rockridge and VR Gamer entries include alternate references. The [VR Gamer access guide](https://games.gg/grand-theft-auto-vi/guides/luxury-watch-locations-grand-theft-auto-6-known-finds/) reports Lucia-only access and a safe near the bathroom. The [GTA6GPS style directory](https://gta6gps.com/map/game/style-unlocks), [GTA6 Maps watch directory](https://gta6-maps.net/categories/luxury-watches) and [GTA Base watch map](https://www.gtabase.com/gta-6/map/?feature=luxury-watch) provide candidate locations. The [Kelly County airfield tarot magazine](https://gta6gps.com/?p=pin-918150) and [Hamlet bedroom hairstyle](https://gta6gps.com/?p=pin-918785) do not identify the unlocked designs.

**Street art and hunting:** Numbered artwork and landmark clues are supplemented by [Tildrix artwork maps](https://gtamap.tildrix.dev/en/gta-6/ahol-street-art) and [GTA6GPS street art](https://gta6gps.com/map/game/street-art). Tildrix uses Open GTA 6 Map (fbritoferreira) and GTADB contributors (CC BY 4.0). Named sites include Pawn Stash, Gabriel Wexler, The Shores Poolside Bar and Prestige Firearms; the last is a possible TV 240 match. [GTA Guide hunting](https://gta.guide/gta-6/guides/how-to-hunt) provides regional hunting and delivery maps, not guaranteed animal spawns. All 15 numbered Target Deck requirements are documented in the collection.

**Meteorite Chunks:** Search impact craters, coastal rocks, islands, caves and submerged wrecks. Meteorites are optional sale loot; the game-wide total is not established. Equip scuba gear and a flashlight for Selkie Hole. Follow the five numbered entries and the additional cave search in Location Search Leads (4402); see Quick Guide for rope branches, exits and video stops. Cave walkthroughs disagree on the number of fragments, and the wider Emerald Springs / Emerald River route includes other caves. Belpoint Strait has individual dive markers; the southeast Belpoint wreck, North Leonard water mill and Capri boat party also have shared-site maps. Mark only distinct fragments after collecting them. The [coordinate crosswalk](meteorite_reconciliation.tsv) covers the 300 visible positions in the December 14 directory; 14 indexed positions are not shown, and one trash-labeled marker is excluded pending corroboration. The [GTA6GPS meteorite directory](https://gta6gps.com/map/game/meteorites), [338-marker directory](https://vice-city.app/collectibles/meteorites), [329-marker map](https://www.gtabase.com/gta-6/map/?feature=meteorite), [319-marker directory](https://jeffed.studio/guides/gta-6/meteorite/), [314-marker coordinate index](https://gta6.dexo.gg/collectibles/meteorite) and [327-marker index](https://leonidamapa.com/en/guide/meteorites) differ in coverage. Additional maps and walkthroughs are in [Additional Sources](more_sources.md).

**Unique Race Wins:** Under **Collections → Activities / Robberies → Unique Race Wins**, 40 named events have independent completion IDs, reported payouts, lap counts, field sizes, rating and entry details where available, and NFC source links. Individual course markers are used where matched; otherwise the link is labeled as a shared venue or nearby marker in the notes. The fifth Keep It PG race is the three-lap Rallycross Loop; the introduction is not counted as a separate win. See the [Rallycross Loop guide](https://getvicekeys.com/guides/gta-6-gellhorn-rallycross-loop-dirt-route). Verify first place in Progress > Activities > Racing before checking. Sources: [race guide](https://cutscenewire.com/games/gta-6/side-content/gta-6-all-40-unique-race-locations-and-how-to-unlock-them/), [race terms](https://thegameswiki.com/gta6/wiki/racing), [GTA6GPS](https://gta6gps.com/map/game/races), [Ambrosia venue](https://warppipes.com/en/gta-6/races/racing-ambrosia-raceway).

**Discovered Styles:** The Discovered Styles collections include checklist entries and pickup directions for all 13 Jason and 15 Lucia magazine styles. The two Tattoo magazine roster pages list all 17 named magazine map labels, including paired designs. The lovers-camp pair is tracked as one shared pickup. The tattoo checklist includes Fairyland Forest Gnome at the disused camper beside the railway near SR-37. The [GTA Maps Style Magazines directory](https://www.gta-maps.com/gta-6/leonida) remains a supplemental reference. Fairy Lane and the 11:59 publication are separate collectibles. The game reports 17 tattoo credits. The Magazine Tattoo Entries checklist tracks 22 records, including designs that share one magazine; its checked count tracks catalog entries, not the in-game magazine counter. Scan applicable magazines and inspect luxury-watch pickups. Named tattoo entries include reported character restrictions, body placement and tattoo-parlor prices where established. Scan first, then check the appropriate character and body-part Award tab to purchase and equip the design. A gameplay guide reports Jason can scan Sunset Blush for Lucia; the recipient character is not necessarily required at every pickup. The map’s Style > Tattoos filter lists discovered studios; studio stock and magazine unlocks are separate. Crowex Submerge 'Ratface' is listed in Luxury Watches. The [GTA6 Maps watch directory](https://gta6-maps.net/categories/luxury-watches) adds individual and alternate site maps; repeated names do not establish separate style credit. The [Book Swaps map](https://gta6-maps.net/categories/book-swaps) lists Killer Prom separately from Book Swap 1; [the seven-library guide](https://cutscenewire.com/games/gta-6/collectibles/gta-6-all-book-swap-locations/) identifies only one Key Lento shelf. Entries identify the style or watch where known; unidentified pickups remain labeled as search leads. Approximate named magazine maps and reported pickup guides supplement exact markers where those are unavailable.

**Missing Persons (story spoilers):** Follow the Starlet Motel poster, warehouse clues, three missing-tourist investigations, and the optional warehouse/mine finale. The five checklist stages represent three victims and related investigation tasks. Individual in-game maps are linked for the warehouse and each victim site. Arrive solo for the mine rescue or together to prevent the kidnapping and collect the glasses. Both finish the strand. Update to 930.087.001 or later for the Chapter 3 character-switch fix; keep a separate save before the return.

**Publications:** Read 27 distinct titles and use seven book swaps; 30 combined credits are required. Duplicate copies count once. Early story locations may close, but alternate copies of those titles remain available. See [publication locations](https://www.powerpyx.com/gta-6-all-magazines-books-comics-locations/). Style magazines are scanned separately.

**Card credit and loot:** All 480 card entries include their in-game slot number within the corresponding set. Check the name and color against the Collections screen; duplicate copies and alternate locations share one slot. Selling cards does not remove discovered credit. Random yellow containers may contain non-card loot, so mark the container independently. See [card set locations](https://www.powerpyx.com/gta-6-all-collectible-card-sets-locations/) and the [yellow loot map](https://gta6gps.com/map/game/loot-boxes).

Card details list related variant slots and selected same-area cards by set and slot. Same-area references are separate pickup objectives, not alternate locations for the current card; check each card independently.

**Acquisition and ownership:** Confirm unique weapons in the weapon locker and register eligible Standout Vehicles separately from scanning them. Check the tracker, available garage space and cost before registering. [Vehicle registration](https://www.keengamer.com/articles/guides/gta-6-standout-vehicles-how-to-find-register-and-respawn-rare-cars/) and [weapon ownership](https://thegameswiki.com/gta6/wiki/how-to-keep-weapons).

**Andrew Node's Thrax:** In Chapter 3, scan ten No Flusher tags (the ten Ocean Beach locations provide one route), follow the group chat to headquarters, read the keypad note (`8554013` or `85540133`; Conflicting), and inspect the office for the Sabal Circle address. Use the normal garage unlock and scan the car before registering. Registration costs approximately $70,000. The early phone-clipping shortcut was removed in 01.003.001; its historical instructions are in Patched Exploits. The one-time Moses registration waiver remains a separate feature. The 15-tag collection is separate. See Standout Vehicles and Secret Missions. [December 8 fix](https://www.vice.com/en/article/gta-6-update-1-003-001-money-glitch/).

**No Flusher scans:** Search the *ground-level pavement* with WAiNK rather than scanning walls. The 15 documented sites include street, intersection, and building clues. The in-game category contains 15 tags, all listed with map landmarks. All 15 tags include individual map references; selected entries also include photographs of the markings. A [complete street-by-street route guide](https://gta6.evergamer.com/no-flusher-tag-and-peewees-billboard-locations) is available through NFC for additional tags; this is a shared guide, not an individual map pin. The [15-tag GTA6GPS map](https://gta6gps.com/map/game/no-flusher-tags) includes direct maps for Banana Hole, High Tide Hotel and Hotel Sapphire. All 15 tags have individual location maps through NFC, including a second set of individually matched [WAiNK map images](https://gta6map.io/location/waink). The remaining 12 use individually matched alternate maps. The remaining interactive pin matches are Unconfirmed. See the [street-level location guide](https://thegameswiki.com/gta6/wiki/noflusher-tags), [PowerPyx WAiNK guidance](https://www.powerpyx.com/gta-6-all-no-flusher-tag-utility-markings-locations/), and [WAiNK scan guide](https://game-checklists.com/gta6/waink-scans-checklist/).

**Unique Playlist posters:** Four La Perle/Crosstown posters unlock *The Sniper of La Perle* under **On Demand**; a Downtown nightclub poster unlocks *The Vault* under **Radio**. Track all five poster locations individually.

**Kenton’s Treasures and underwater wrecks:** Use the named wreck routes and individual relic clues to search cargo holds, cabins, debris fields, and surrounding seabeds. For 100% completion, finish five of the seven named sets and all 33 underwater discoveries. Finish the first two sets, sell the relics and complete Check in with Kenton for the next three. Complete Maritime Dispute in Chapter 3 and sell the second batch for the final two. Kenton is temporarily unavailable in Chapter 2; the questline resumes when he contacts Jason and remains available after the story. The *Nuestra Senora del Ocio* wreck in *Island Dreams* yields ten Gold Doubloons and is an underwater discovery, not a separate Kenton set. Unconfirmed offshore wrecks and the Misericordia marker appear under Location Search Leads. The five numbered Burg facilities count as discoveries; legacy unnumbered lab leads remain available for navigation and do not add discoveries. Facility 1 has safe code 80085 and a separate seabed fragment; Facilities 2–5 each have one interior meteorite. Facility 1 is west of Mile Zero, Facility 4 north of Mile Zero, Facility 2 east of Little Hardin Island, Facility 3 west of Wild Hog Point, and Facility 5 east of Key Lento. [Facility maps and dive guide](https://www.pushsquare.com/guides/gta-6-underwater-discoveries-locations-and-kentons-treasures). The alternate GTA6Zero pins are estimates derived from in-game maps, not exact seabed coordinates. For the Huntress or Rugger Fortune, Push Square reports double-tapping Triangle for autopilot and holding Left to access the anchor control. GTABase reports using the detector from the weapon wheel: a green light indicates the direction of a find; stay near the seabed. [Detector guide](https://www.gtabase.com/gta-6/articles/how-to-find-treasures-underwater-for-kenton-in-gta-6).

**Luxury watches:** All 34 roster entries have acquisition directions, finish identifiers and individual map or encounter-area references. Jason and Lucia have separate wardrobes; the Palmer Elite/Bobby Ambrose wearer differs between guides, so check both. Alternate sites for the same variant count once. Collect 10 for Move Time Forward and 20 for Pause Time of Day. Ordinary collectible watches are wardrobe accessories, not standard fence loot; Yasmani’s specific watch jobs use separate mission rewards. For Quantum Red, use Lucia and inspect the VR gamer house safe in Ambrosia, Key Lento or Capri; try Capri at night if the encounter is absent. [Watch locations](https://guiasgta6.com/en/guides/gta-6-luxury-watches-locations/) · [VR gamer encounter](https://www.playstationtrophies.org/game/grand-theft-auto-6/guide/gta-6-all-luxury-watches-locations). The Crowex Submerge is obtained from [Domestobot in Salton](https://www.middleeastgamer.com/gta-6-domestobot-location/) by using the middle-finger gesture with weapons holstered. Yellow-gold/green finish; check the wardrobe.

**Additional watch locations:** The [November 25 watch roundup](https://www.vicecityhustle.com/guides/gta-6-luxury-watches) includes alternate Ashore and Argonaut locations. The named Ambassador Sprunk is listed at Lake Tallaloko; the Belpoint yacht safe and Capri residences are in Luxury Watches. Unconfirmed alternate pickups are under Location Search Leads.

**Cocaine flamingos:** Destroy 100 of 125 for 100% completion; destroying 50 unlocks the Inflatable Flamingo cheat. Shoot figures with black-and-white beaks; collecting packages is optional. Use Focus and check Progress → Collections → Exploration → Cocaine Flamingos. All 125 numbered targets are available in the checklist and Regional Dispatch, including the Permit Keys shack (#2). The 53 alternate search locations are tracked separately under Flamingo Search Leads. At Little Hardin, check both rocky hollows. At Meerwunder, check five figures along the wreck beach, including the container gap (#120) and western shoreline figures (#121–122). Northern Belpoint's dock and red-crate targets share a map. The Washburn Avenue gnome garden matches route #87; the alternate Key Lento yard remains uncertain. Use the [complete numbered route](https://www.powerpyx.com/gta-6-all-cocaine-flamingo-locations/), [individual map directory](https://gtadb.net/articles/gta-6-cocaine-flamingos-locations/) and [GTA6GPS directory](https://gta6gps.com/map/game/flamingos). The game does not identify completed figures individually on its map. Check off each distinct destruction; verify older checkmarks against the numbered route before relying on them. Comparison checkmarks are not transferred automatically.

**Watch and offshore exploration:** Individual dive maps around Abismo Key, Bobcat Key, Capri and Grayson include depth or landmark clues where available. Compare overlapping searches before marking separate fragments. The [cave passage survey](https://www.reddit.com/r/GTA6unmoderated/comments/1yhcd4b/selkie_hole_roughly_100_mapping/) supplements the Selkie Hole entrance map. The [watch walkthrough](https://www.gtahowto.com/gta6/all-luxury-watch-locations-in-gta-6) and [meteorite directory](https://www.wikigtavi.com/map/meteorites) provide additional pickup and dive-site references. Unconfirmed sites are listed under Location Search Leads.

**Collection techniques:** Destroy cocaine flamingos with black-and-white beaks; black-and-yellow beaks identify decorative figures. Use WAiNK for style magazines, artwork, landmarks, and applicable scans. For underwater pickups, equip scuba gear and follow the wreck or cave directions.

**Messages in Bottles:** Follow the numbers on the six shoreline notes around Key Lento and the Shoeless Keys. Each entry provides a landmark and individual location reference; guide numbering may differ.

**Stunts:** The four stunt categories contain **397 listed challenges**. Any 300 completed stunts count toward 100%. Road-jump bonus goals and BASE jump par times are optional; Unlimited Nitrous requires 50 distinct road jumps. Mark each stunt only after the game records completion. Bridge crossings share progress with their regional and stunt views. Crossing and aerial-stunt suggestions group named areas or buildings; road-jump suggestions compare existing map coordinates, not road distances. Use each individual marker to plan an approach.

**Jump video times** refer to [All Stunt Jumps Locations Guide](https://www.youtube.com/watch?v=qBVzHjqIE_0) by HarryNinetyFour. From a jump’s details, press **Right → OK → Down → OK** to emulate the second link. It opens two seconds before the displayed chapter time, or at 0:00 for the first jump. GTA6GPS stays first, followed by the video, the stunt guide and the illustrated route. For the full list, use the [chapter list](https://gridvids.com/harryninetyfour/gta-6-all-stunt-jumps-locations-guide-stunt-spots). For example, Saltrock Bridge West starts at 0:57 and East at 1:23. The app and map lists can order jumps differently, so use the ramp name.

**Flight routes** give a suggested aircraft for each bridge. Difficulty and night recommendations are optional. For a three-gap knife flight, line up **Moon → Rico Huxley Hotels → Shorefront HQ**. Check the marker for each pass. **Quick Guide → Stunt credit and optional goals** on page 3 includes rudder and parachute controls for both consoles.

**Alternate publication copies:** Named community map references include the Hamlet and Emerald Springs Law & Litigation in Leonida sightings, plus alternate book and magazine locations. Read the title to confirm the match; multiple copies share a single checkmark.
**Publication chapter cutoffs:** The five copies in Jason's Key Lento house become unavailable after Chapter 1, the two Starlet Motel copies after Chapter 2, and the two Bayside Apartment copies after Chapter 3. These are **missable copies**, not necessarily permanently missable titles; alternate copies may exist. Check these locations before advancing the story. See [PowerPyx's publication guide](https://www.powerpyx.com/gta-6-all-magazines-books-comics-locations/) and the [Key Lento route](https://www.pushsquare.com/guides/gta-6-key-lento-collectibles-and-secrets-walkthrough).

## Activities / Robberies

**Location guides:** [Bank safe clues](https://www.keyfinder.gg/en/gta-6/bank-jobs), [Palmer Fishing Warehouse](https://insider-gaming.com/gta-6-palmer-fishing-warehouse-all-key-valuables/), [Casa Guardia](https://insider-gaming.com/gta-6-casa-guardia-all-key-valuables/), [Kitty Litter lab entrances](https://www.videogameschronicle.com/guide/gta-6-kitty-litter-lab-locations/), [Stick Up map entries](https://allthings.how/gta-6-stick-up-locations/), [Smash n Grab districts](https://www.gtabase.com/gta-6/map/?feature=smash-n-grab).


The **Collections → Activities / Robberies** group provides individual checklists with location clues, chapter unlocks, and completion requirements. The app tracks manually recorded progress; it cannot read in-game completion.

| Checklist | Tracked entries | Completion requirement |
| --- | ---: | --- |
| Gang Operations | 39 | Clear all 39 by taking every key valuable. Ultimate Edition-only bonus operation is excluded. |
| Small Bank Jobs | 14 | All 14; Chapter 3 *Credit Check* unlock. Take drawer and safe. |
| Large Bank Vaults | 8 | All 8 for both the bank-job total and separate vault-hit counter; unlock after Chapter 4 *That's Where The Money Is...*. Take vault, drawer, and safe. |
| Payday Loan Jobs | 7 | All 7; Chapter 3 *Credit Check* unlock. Take teller cash and back-room safe. |
| Fence Sale Milestones | 4 | Manually mark when in-game cumulative sales reach $100k narcotics, $100k jewelry, $250k marked bills, and $200k vehicles. |
| Challenge Milestones | 19 | Two vehicle-cheat thresholds per challenge family (5/10 and 10/10), plus 50 challenges for a trophy, 70 for 100%, and all 80 for the P-996 Lazer cheat. These are **19 milestone checkboxes**, separate from the **80 individually checkable objectives** listed under Challenge Objectives. |
| Challenge Objectives | 80 | Each named Combat, Criminal, Exploration, Fitness, Shopping, Sports, Survival, and Vehicle objective has its own checkmark and requirement. Complete 70 for the documented 100% target. |
| Smash and Grabs | 35 | At least **34/35** for 100%; pawn shops after *Coffee Break*, jewelry after *Yasmani's Jewelry Jobs*. Check the back room. |
| Stick-Up Store Leads | 107 store leads | The game counts **91** eligible stick-ups, of which **50** are needed. Store positions may be approximate; check the in-game robbery-map filter. 100 leads have individually assigned GTA6GPS venue pins. Four additional numbered Balsero and Buckskin Swamp branches have individual alternate maps; the two Grassrivers records offer both branch maps until the correct branch is identified. The generic liquor store has a reported Little Cuba venue map. All 107 leads offer individual venue maps or paired candidate maps. Venue pins do not establish robbery eligibility. |
| Kitty Litter Labs | 20 mapped lab sites | Follow Tyrone’s Chapter 3 storyline; locate the smoking lab vents and laundry vans. Individual search-area screenshots and timestamped walkthroughs supplement map pins and written directions. The 20-site map roster is represented, including North Crosstown Condo (5191); North Crosstown Lockup is a separate garage from the two condos; its existing GPS reference remains approximate. The Spin On This finale remains tracked in Optional Missions. It can become available after 15 closures; close more labs if the call has not arrived. New named GPS markers cover Zenon, Rockridge apartment, Slator Towing and Safia; the Slinger marker is a comparison lead only. |
| Drone Time Trials | 42 trials at 14 venues | All 42. Beat par on first two trials per venue; finish the third once. Venue-level maps are shared by the three courses; five venues also have individually illustrated map screenshots. |

**Activity progression:** The Swamp Run medal is based on finishing position, not a fixed time. The Gellhorn Introduction is an unlock step, not a separate medal challenge. Drone completion needs 28 par wins and 14 final finishes; Top Fun requires a win at each venue. The two shooting ranges award 18 and 24 golds respectively. See [races](https://www.powerpyx.com/gta-6-all-unique-race-locations-racing-activities/), [race medals](https://gta6-life.com/en/guides/gta-6-race-challenges/), [drone trials](https://www.powerpyx.com/gta-6-all-top-fun-drone-race-time-trial-locations), [range rewards](https://www.gtaboss.gg/gta-6/guides/gta-6-shooting-ranges), [stunt jumps](https://www.powerpyx.com/gta-6-all-stunt-jump-locations/) and [sports](https://gta6wiki.eu/guides/gta-6-pool-mini-golf-arcade-basketball/).
| Shooting Gold Medals | 42 medals at two ranges | All 42 individual gold medals, across 12 courses. |
| Race Challenges | 13 | Gold in at least **10/13**; separate from unique races. |
| Arcade Video Games | 4 | Play all four; simply starting and exiting counts for the guide's 100% target. |
| Pool Opponents | 7 | Beat at least **5/7** different opponents. |
| Golf Courses | 5 total: 3 mini, 2 full | Play **2/3 mini golf** courses. The two regular golf courses are optional reference entries. |
| Unique Race Venues | 13 site leads covering 40 races | **30/40 unique races** needed for 100%; a checked venue means **visited**, not that its races are all won. Individual race wins are tracked separately in Collections > Activities / Robberies > Unique Race Wins. |
| Unique Race Wins | 40 named races | First-place finishes tracked separately; 30/40 needed. Includes the Keep It PG Rallycross Loop. |
| Basketball Hoops | 100 individual GTA6GPS maps | **90/100 hoops** required for 100% completion. Score at each distinct basket you check. |

**Basketball Hoops:** The checklist uses all 100 individual [GTA6GPS hoop markers](https://gta6gps.com/map/game/basketball-hoops), grouped by region and identified by their map pin. Each entry directly emulates its own map. Score at each distinct basket before checking it off. The former numbered guide and duplicate search leads are no longer tracked; only the GTA6GPS checklist contributes to hoop progress.

## Wildlife

Open **Collections → Wildlife** for the following sections.

| Section | Coverage | Details |
| --- | --- | --- |
| Species & Fishing Checklists | 255 animal-log entries across nine app categories | Fishing, hunting animals, birds, cats, dogs, mammals, aquatic animals, reptiles and amphibians, and other animals. Select an individual species for identification, encounter notes and NFC map or habitat links. All 255 have links; 251 have GTA6GPS references, including regional search maps for eight cats and five aquatic species. Ragdoll also has an individual reported sighting pin; repeat spawning remains unconfirmed. The Capri Cat House is a multi-breed study location; select an unresolved breed for its linked guide. All 35 fish have named hotspots in the combined GTA6GPS and GTABase fishing references; Channel Catfish and Great Barracuda retain their GTA6GPS regional links and have individually linked alternate fishing hotspots. Snowbird Raccoon has a reported Key Lento random event. Pretty Pig has an unconfirmed player sighting in a Gellhorn trailer park; Baby Bonnet Cat has a Room 14 bathroom location at El Lado Soleado in Little Cuba; Police Poodle, Bob-cut Maltese, Rainbow Poodle and Star-Spangled Raccoon have mapped search areas; exact repeat spawns are not established. Map links identify reported locations or search areas rather than guaranteed spawns. Use Right in a list to check an item; OK opens details, with Check/Undo and Emulate. Mark fish when the Animals log registers them through a catch or underwater study; mark other animals when studied. Fishing challenges require actual catches. Species checkmarks are separate from Bret’s contracts and legendary hunts. Study the Orca before Sisters of the Sea; later access is uncertain. The Cartoon Labrador may require the late-Chapter-2 party-house world state (traffic cone on the manatee mailbox). |
| Bret's Target Decks | 15 tracked contracts; all 15 requirements documented | All 15 contracts retain separate checkmarks. The checklist includes the numbered sequence, species, weapons, delivery methods and rewards. |
| Legendary Animals | 11 | Nine Bret clue hunts and two rare creatures; separate from Target Decks and the eight-animal challenge counter. Individual habitat-map screenshots are available for all 11; the marked zones and possible spawn clusters are not guaranteed stationary locations. |

**Costumed pets:** Other Animals slot labels follow the documented in-game order; slot 7 is Dodo; the exact registration trigger remains uncertain. The roaming routes now include Koko Blvd (Bob-cut Maltese), Prairie Ct (Pretty Pig), Spruce Ln (Star-Spangled Raccoon), and the Surfside Drive ornament garden (Snowbird Raccoon). The Cartoon Labrador search includes the raised party house at the northeast end of Key Lento; compare the older southeast clue. Five individual [encounter walkthroughs](https://www.gtaboom.com/gta-6-unique-animals-guide-e304) cover the Baby Bonnet Cat, Alien Frenchie, Gertrude, Patriot Cat and Ride em Chihuahua. Gertrude, Patriot Cat and the chihuahua grant Focus when petted; petting and photography are not proof of animal-log Study credit. The [Gomez route](https://www.gtaboom.com/gta-6-gomez-pet-cemetery-easter-egg-dbeb) covers the two Bombay sightings, open Benson Rentals office and nighttime candle ritual. The northwest Capri mansion also contains the Buttermilk Comet Retro.

**Fishing and Cal:** Fish can enter the animal log through underwater study or a catch. Actual catches count toward fishing challenges. Complete Cal’s five increasingly heavy catches as Jason, then visit Joey at Coastal Auto Care for the Blazin’ Phoenix and check Cal’s Scuttlebutt Drive Garage message. See the [fishing log](https://www.powerpyx.com/gta-6-all-fish-fishing/) and [Cal’s five dares](https://gtavillage.com/gta-6/guides/9786-cals-five-fishing-challenges-blazin-phoenix). The Quick Guide includes the lure and location for each dare, zoo study routes and the separate legendary-hunt counters.

**Species heatmaps:** Additional individual heatmaps for hunting animals (including all eight unique targets), reptiles, mammals and coastal crabs are available through NFC alongside the existing GTA6GPS references.

**Rare animal sale values:** Nine wildlife entries include Pristine and Good payout estimates from the [November 25 GTA Zone hunting guide](https://gta-zone.com/news/gta-6-hunting-guide/). These are ordinary rare variants, not Snapmatic rewards.

**Bret’s Target Decks:** Complete *Veteran Hunted* as Jason in Chapter 2. All 15 numbered contracts now have requirements. Collections lists the target species, appropriate weapons, search areas, delivery methods and rewards where known. Complete each deck before moving to the next; mark it after Bret accepts the order. Deck 1 awards the Wartham W-22, Deck 4 the Camo Hunting Outfit and Deck 15 Bret’s Rebel. Hunt in the active purple map zones, study each animal, and aim at vitals for Good or Pristine quality. The last three decks are the Snapmatic Panther, Coyote and White Fox. The [complete hunting walkthrough](https://www.powerpyx.com/gta-6-all-brets-target-decks-locations-brets-hunts/) provides the numbered sequence. If texts or targets fail to appear, try saving and reloading as Jason alone; heavy rain may suppress spawns. Check **Progress → Contacts → Bret Vogel** for the in-game total.

**Legendary Animals:** After *Veteran Hunted*, complete Deck 2 to unlock the first buck clue; wait for Bret’s specific Snapmatic clue before searching for the nine legendary targets. Karkinos and Gang Panther have separate entries and do not require a Snapmatic clue text from Bret. Study and log each animal. Use the carcass photo prompt for large animals; hand-deliver the coyote and white fox. Wait for Bret to finish earlier pickups. Search-area maps describe roaming habitats, not guaranteed stationary spawns. The Leaf Links golf course alligator is the extra clue hunt, not one of the eight Legendary Hunter targets. Verify the eight-animal challenge separately. All 11 animals have individual third-party search-area references and visual identification guides. GTA6GPS now provides ten named animal habitat markers (all except Karkinos); older radar, dairy and golf-course markers remain separate landmarks. All markers are approximate.

**Challenge milestones:** The game lists **80 named Challenges across 8 families of 10**: Combat, Criminal, Exploration, Fitness, Shopping, Sports, Survival, and Vehicle. Their full objectives are under **Progress > Challenges**. The companion tracks **all 80 named objectives** individually in Challenge Objectives, plus the **5/10 and 10/10 milestones for each family** and overall **50/70/80** thresholds. Completing an objective does not automatically check its associated milestone; mark milestones after verifying the game's progress count. Guides associate the family milestones with vehicle cheat unlocks. Cheat use remains gated behind story completion, and the app does not activate cheats. For the full named objectives, see the Challenge sources below.

The **22 Bank Jobs** comprise **14 small banks** and **8 large banks**. All eight large branches count toward both the 22 Bank Jobs and separate eight Vaults Hit requirements. Some banks share names and neighborhoods; refer to the entry notes to distinguish each vault. All 22 bank entries have individual GTA6GPS map links; the Ocean Beach Lombank branches are distinguished by their reported payout ranges. In-game filters: **Map > Robberies** for crime, or **Map > Activities** for racing/sports. Completion thresholds are guide-reported, not official app tracking.

**Related optional missions:** Billy, Andy/Cellerica, Tyrone, Yasmani, Dunk, Eddie Acosta, Shayna, and Yago have individual checklist steps under *Optional Missions*. Shayna's Lucia-only mission and Yago's timed race require prompt attention. Check the *That's Where The Money Is...* optional mission before attempting large vaults. These are not duplicated under *Secret Missions*.

**Bank and racing tips:** Payout ranges are guide estimates, not guaranteed rewards. At small banks, search the drawer and safe; at large vaults, take the vault loot, drawer, and safe, and prepare for a higher wanted level. The 13 Unique Race Venues entries cover access points and unlock requirements. Both Unique Race Venues and Unique Race Wins are under Collections > Activities / Robberies; checking a venue does not mark every race held there as complete, and winning a race does not automatically mark its venue visited.

**Robbery completion:** Check the in-game location marker after collecting its objectives. Gang operations require every listed key valuable; Pest Control needs one completed operation from each of nine groups. Cash and narcotics may return when an operation reopens, but unique collection credit is not duplicated. The 107 Stick Up store leads are candidates for the 91 in-game locations, not 107 guaranteed robbery credits. See [bank job requirements](https://www.powerpyx.com/gta-6-all-bank-jobs-locations-bank-vaults), [operation valuables](https://gta.guide/gta-6/guides/all-gang-hideouts), [safe clues](https://www.gta6heists.com/robberies/safe-codes) and [Kitty Litter walkthrough](https://gtanswers.com/guides/kitty-litter-labs/).

**Gang Operation pickup tips:** The 39 operation entries list rare weapons, Standout Vehicles and watches alongside the other key valuables. Examples include the **Truth & Justice Caracara** at June Warehouse, **Smuggler Caracara** at Brooks Boatworks, **Firebug Dominator** at La Cascara Motel, **Searing Zombie Bobber** at Farm Fix Meth Lab, and **Royal Ruby Emerus** at Vespucci Mansion (small entrance garage; press OPEN left of the vehicle gate). Southside Trap House and Saber Shipping Facility contain different Ashore finishes: Rose Gold & Blue and White Gold & Sapphire Pave respectively. Track them separately. The **M7 Compound** is also called **Nova Auto Junkyard** in some guides. Safe combinations are guide-reported, and the Safe & Door Codes menu retains conflicting combinations where sources disagree. [PowerPyx operations list](https://www.powerpyx.com/gta-6-all-illegal-gang-operations-locations/), [operation key valuables and codes](https://leonidaplayers.com/guides/gta-6-illegal-operations-all-gang-hideout-locations-loot-safe-codes), [Palmer gold KZ-59](https://gta6-japan.com/en/guides/la-polilla-negra-kz-59-palmer-fishing-warehouse/), and [Insider Gaming pickup inventory](https://insider-gaming.com/all-illegal-operations-locations-key-valuables-in-gta-6/).

**Fast Focus leveling (accelerated gain Unconfirmed):** Visit Rodgers Ranch & Shooting Range in Kelly County, northeast of Port Gellhorn. Buy the $5 waiver and select Market Range Beginner. Bring a pistol or rent one (approximately $10). Hit the six targets, then choose **Quit** and back out completely rather than selecting Restart. Start the challenge again and repeat until the purple eye stat reaches Level 4 in the Jason & Lucia character menu. Check whether quitting adds lasting Focus before repeating; gains can vary. Repeat separately for each protagonist once switching is available after Coffee Break (Chapter 2). This is stat training, not the Unlimited Focus cheat; no cheat activation is needed. The method may change with patches.

## Vehicle locations, deliveries, and properties

Vehicle entries describe the pickup area, livery, and story or access requirements. An entry described as a **search area** should not be treated as a guaranteed parking spot.

### Vehicle hunts

**Randy's Wish List has 22 tracked request and follow-up entries.** Each tracked request includes a map, targeted location guide or illustrated spawn reference, including the final Dalton Island mission. Variable vehicle sightings and nearby landmarks are labeled separately from fixed mission pickups; the Cypher, Carbonizzare and Neon can qualify on some active boards even if crossed out on others. Verify the current board and WAiNK delivery prompt. The Leaf Links Mamba has a dedicated mission-area map. Find delivery vehicles using reported streets, buildings, parking areas, and mission hints. Examples include:

- **Windsor Drop:** Status Auto Imports on Caledonia Blvd in Bayside, or luxury residential driveways in northern Capri.
- **Ocelot Jugular:** outside BITE on Atlantic Avenue in Ocean Beach, or the Cellerica garage on Chastity Ave in Belville.
- **Jubilee:** Shore Drive beachfront parking in Ocean Beach; also check northern Capri (Unconfirmed).
- **Itali RSX:** a villa garage on Vespucci Island; also check Capri (Unconfirmed).
- **Dubsta:** check parking opposite **NINE1NINE** on NE 7th St in Downtown, **N-X 94 Vice Car Repair** near VCIA, and hotel parking in Vice Beach or Ocean Beach.
- **Baller ST-D:** beige residential driveways in northern Capri.
- **Übermacht Cypher:** the Übermacht dealer in northern Southside or outside Cirque de Cuisine in Ocean Beach.
- **Grotti Carbonizzare:** beneath Aurum Condominiums in Tequesta, at Status Auto Imports, or in northern Capri public parking.
- **Pfister Neon:** the lakeside mansion north of Belville, Peacock Estates, or northern Capri luxury homes.
- **Truffade Thrax:** a late Randy job at the Dalton Island Club parking area, accessible by ferry from Waxman Island. Its availability is mission-dependent.

Vehicle entries include individual interactive map pins or map screenshots of search areas. The game's **Map > Robberies** may offer more current hints for active jobs.

**Free registration:** During the Chapter 2 Take a Vehicle to Moses job, one eligible vehicle can be registered free at Watkins Auto Parts. Check the tracker and fee before accepting; Bison has six cargo slots, Dominator two, and the Montagne XL is available behind the shop. See [KeenGamer - registration choices](https://www.keengamer.com/articles/guides/gta-6-3-best-cars-to-register-for-free-at-mosess-garage/).

**Moses Drop-Offs has seven deliveries.** The guide covers the Chapter 2 story delivery and six further pickups. After delivering all seven, wait for Moses' text before collecting his **Emperor Sultan** at the Port Gellhorn shop. The reward has its own Standout Vehicle checkmark. [Collect Moses' Gift walkthrough](https://www.powerpyx.com/gta-6-collect-moses-gift-walkthrough/)

**Wyman's Classic Cars has four restoration projects and a fifth checkmark for the final '72 Deviant.** The four restoration entries give directions to 15 wreck parts, with the most useful individual pins or targeted component guides retained in the four-link NFC list. The Mamba GT includes the pond wreck map; the Reynolds Kit Car includes five reported component markers, with two candidate identity matches labeled. Guides identify this as Ultimate Edition content. **Access:** Wyman introduces himself at Coffee Break even if his parking-lot encounter is skipped. Complete Thrillbillies, collect the Dominator Buggy after his text, then follow his restoration requests. The buggy and first restoration remain available after the credits; the early Chapter 3 police search temporarily hides some Port Gellhorn activities. The Reynolds Kit Car's Wild Hog Point container needs the cut-off tool from Chapter 3 *Meet the Heders*. The four rebuilt cars cost $1,500 each after Wyman sends a BuckMe request; the final Deviant is a direct $1,000 offer (no fifth wreck search). [Restored-car ownership guide](https://www.vifieldguide.com/guides/classic-cars/) reports $100 registration or garage storage; abandoned cars return to the scrapyard.

### Standout Vehicles

**Blazin’ Phoenix:** The Chapter 1 impound retrieval does not award Standout credit. Complete Cal’s five fishing dares and claim the reward behind Coastal Auto Care. [Ripped & Shredded walkthrough](https://www.powerpyx.com/gta-6-ripped-shredded-standout-vehicle-locations/).

**Mission and raceway vehicles:** After Billy’s Chapter 2 *Twist Wrist, Smash, Grab*, store the Highwayman Sanchez in a garage and register it at Moses to keep it. The Darkling Dominator is in the left bay of the Gellhorn Raceway infield workshop; the Status RSX is on a recovery truck in the paddock. At Mount Hailes Country Club, check the garage for Celebration Caddy and the clubhouse grounds for Punk Putter. At Swampy Sal’s, the airboat is at the waterfront and the cart is on land. [Billy’s mission](https://www.powerpyx.com/gta-6-twist-wrist-smash-grab-join-billy-on-a-job-walkthrough/) · [Raceway pickups](https://leonidatake.com/secrets/gellhorn-raceway-darkling-dominator-status-rsx/) · [Vehicle maps](https://gtaculture.com/map/standout-vehicles).

The Cellerica Shamal becomes available at Chateau Cellerica after Andy’s final mission, Puff Puff Pass. For the Black Widow Emerus, use the SCOOP container near Crane 7 at Port Vice City; the Burning Cypher is in a separate Port Gellhorn container. The Hornet Growler is on level 2 of the Ocean Beach garage east of Lucciano’s Bar. Use the named vehicle marker when available; older shared pins remain nearby search references. [Private jet guide](https://gtascoop.com/guides/gta-6-free-private-jet/) · [Container locations](https://gta-help.com/en/gta-6-scoop-container-cars/) · [Hornet Growler](https://leonidamotorclub.com/gta-6/cars/hornet-growler/) · [Burning Cypher](https://gtaplaybook.com/gta6/answers/cypher/)

Choose **All Named Standouts** for the 281 named variants or **Other Vehicle Pickups** for 21 additional leads. The nine vehicle categories retain all entries. Checkmarks and NFC links are shared by ID across views; older alias IDs retain independent checkmarks. Each category is loaded independently; the alphabetical views filter the compact cross-file index.

**Stock storage** gives cargo slots before the ten-slot transfer. The Acid Youga has 10 slots, the Bubblegum Growler holds two and the Royal Ruby Emerus has none. Check the exact variant and the current WAiNK quote before a sale or registration. The fee to keep a vehicle and its resale value are separate amounts. See **Quick Guide → Tracker registration stages** for access requirements and **Glitches → 10-Slot Sports Car** for the transfer.

The **302-entry vehicle catalog** covers 281 named variants across 25 sets (271 standard, nine Ultimate Edition, one GTA+), plus 21 alternate or special pickup leads. The 280 non-membership entries include the nine Ultimate Edition variants. The older Street Art Squalo, POUNCE plate and gold Tempesta leads remain in Other Vehicle Pickups with their original checkmarks; use the named Street Art Squalo, Big Cat Furia and Gold Rush Tempesta entries for named discovery credit. Bret’s Rebel, Flipside Enduro and Ambergris Torlan have individual reward or pickup entries. [Standout sets and locations](https://openleonida.com/guides/gta-vi-standout-vehicles/) · [Named vehicle maps](https://gta6gps.com/map/game/unique-vehicles) · [Vehicle protection and registration reference](https://gtacarclub.app/standout-vehicles) · [Vehicle prices and protection](https://gta6gps.com/vehicles) · [Vehicle recovery](https://www.gta6zoom.com/en/guides/gta-6-do-unique-cars-respawn/). Entries cover cars, motorcycles, aircraft, watercraft, liveries and mission or stunt rewards, with pickup landmarks, search areas and unlock requirements. Named community map markers from the [Standout Vehicles directory](https://gta6-maps.net/categories/standout-vehicles) are available through NFC where matched to the catalog. These include reported aircraft locations for Kyle’s Mallard, the named Wyman restoration collection sites, and additional individual land and water vehicle markers. Mission and reward markers do not establish unrestricted free-roam access. 

Compare speed, acceleration, asphalt handling, off-road handling and strength on a 0–10 scale where available. The **GTA Town road composite** is a third-party comparison score, not an in-game statistic or a measured top speed. GTA Scoop scores use a separate 0–1000 scale; Dexerto tiers are relative rankings. [Road comparison and menu ratings](https://gtatown.com/garage/best-cars/standout-car) · [Off-road ratings](https://gtatown.com/garage/best-off-road-standout-vehicles).

Examples:

| Vehicle | Pickup location |
| --- | --- |
| **Imponte Ruiner Turbo** | Surfside Drive, Key Lento; residential driveway by a wooden fence. |
| **Declasse Akane (anime wrap)** | Dolphin Drive, Key Lento; residential garage. |
| **Annis Yago's Elegy (anime wrap)** | Reward from Chapter 3 Yago finale **Brother to Brother**; keep in garage after the mission. This is a different anime-themed car from the Akane. |
| **Bravado Driveshaft Banshee** | Nova Auto Junkyard, Hamlet. |
| **Bravado Revenant Gauntlet** | Barn in Ambrosia. |
| **Maibatsu Penumbra FF** | Villa garage on Vespucci Island. |
| **Vanessa's Pink Pfister Growler** | Del Rio Blvd pink-bow garage near Auntie's Place, La Perle. Before Chapter 3 ends, unlock the laptop with `MuffinsQueen15`, **read WhatsUp**, and enter garage code `92665`; missable. |
| **Peacock Sovereign** | Garage behind a gas station in Capri. |
| **Street Art Squalo** | Boat trailer near the northeast end of Sunset Drive, Key Lento. |
| **BF Muckspreader Bandito** | Yellow container in a junkyard near Boone Speedway, south of Hamlet; use the Chapter 3 Cut-Off Tool. |
| **Maibatsu Cellerica Caddy** | Green branded golf cart outside Conference Hall B, Belville Cellerica campus, during Lucia's *Peach!* initiation. |
| **Vapid Driveshaft Hustler** | Dolphin Drive, near Jeb's Snack Bar in southeastern Key Lento. |
| **Invetero Spiderweb Coquette** | Party-house garage in southeastern Key Lento; keypad code `092319` (Unconfirmed). |
| **Seashark Sedna (Graffiti)** | Key Lento (Not established). |
| **Pfister Hornet Growler** | Middle section on the second level of an Ocean Beach parking garage. |
| **Lapwing Blazing Mallard** | Bobcat Key airfield hangar. Look for the flame livery. |
| **Buckingham Love Fist Shamal** | A hangar at Vice City International Airport. |
| **Dundreary Sal's Chino** | Port Gellhorn reward for helping Sal fight the Kolts. |
| **Calder Mosaic Dibnah** | Dalton Island dock. Look for the mosaic-patterned boat. |
| **Maibatsu Camo Caddy** | Next to a hut in Buckskin Swamp. Look for camouflage and American flags. |
| **Vapid Peppermint Stanier** | Outside a storefront in La Perle. Look for the pearlescent finish and oversized wheels. |
| **Berserker Sanchez, Black Dragon Maverick and Black Dragon Mallard** | Rewards at Sundown Private Airfield for completing all 130 road jumps, 202 bridge flights and 40 knife flights, respectively. |

**Acquisition tips:** If the Street Art Squalo is on its trailer, tow or launch it. An alternate mooring location is Unconfirmed; the two existing entries do not establish separate vehicle credit. Bring the Chapter 3 Cut-Off Tool for the Muckspreader Bandito’s Hamlet junkyard container and the Donk Verus waterfront container in Rockridge. To see the Cellerica Caddy, progress Andy's Lucia-only missions through *Peach!* at the Belville campus.

**Special vehicle rewards:** The catalog includes story, stunt, Ultimate Edition, and GTA+ vehicles alongside ordinary parked variants. The **Seashell Boomazoom** has an approximate Vice-Dale County map reference at X 315, Y 384; exact pickup location is Unconfirmed. [GTA6 GPS — unique vehicle sightings](https://gta6gps.com/map/game/unique-vehicles)

Additional named sightings include the [Anarchist Dominator](https://gta6gps.com/?p=pin-918643) on the top garage level, the [Rocket Slamvan](https://gta6gps.com/?p=pin-918558) near Watson Bay, the [King of Swing Youga](https://gta6gps.com/?p=pin-918470) in Mariana County, and the [Chapter 5 Ultimate Edition Cheetah](https://gta6gps.com/?p=pin-990003) in Pegassi Residences. 

**Alternate pickups, one discovery per vehicle:** Search for Gold Rush Tempesta outside **Cirque de Cuisine (Shore Drive, Ocean Beach)** or on the **upper covered parking deck of Crimson Palms Condominiums (Washington Beach)**; both sites refer to the same named variant. Chapter 3 Key Cloner requirement: Unconfirmed. Venomous Marshall has reported sightings at the **Boone Speedway car show (southwest Hamlet)** and in the **Land of Plenty barn (eastern Mount Kalaga)**; a third map marker lacks directions. Guides mark two sites for **Erotic Journey** in Watson Bay and **Pink Licorice Astron** around Belville, without yet providing a dependable second address for either. The museum/VCPD recruitment display notes for Valiant Tempesta may identify the same location. Alternate locations share the same vehicle checkmark.

**Edition and reward distinction:** Wyman's Classic Cars entries track salvage and restoration tasks; the named restored Standouts track the resulting vehicles. The garage entries for **Paradise Garage** and **GTA+ Crosstown Garage** track property access, while the corresponding unique vehicles are listed by name in Standout Vehicles. Ultimate Edition and GTA+ rewards require the appropriate entitlement, and some unlock only in later chapters.

**Anime vehicle notes:** The Akane on Dolphin Drive may be unlocked and tracker-free (Unconfirmed); a mod-shop replacement livery may permanently remove its anime wrap. Yago's Elegy is not a free roadside pickup: finish his four-part Jason storyline, including the time-sensitive *Race Against Yago* hourglass mission, and keep the final mission car. Bumper to Bumper requires the Custom Street Racing Build and Nitrous Boost (paid by Yago).

### Garages and safehouses

Story Mode guides report no purchasable houses or passive-income businesses; garages are purchased through the real-estate phone app when unlocked. **Garages** covers **21 purchase, story, hidden, reward, and membership/edition entries**, including prices, storage capacity, access conditions, and benefits: eight purchasable garages, four story rewards, one hidden garage, five additional unlockable garages, and three edition or GTA+ benefits. **Houses / Cribs** lists **five story safehouses**, including the Chapter 5 **Pegassi Residences penthouse** on Bayside Dr, Tequesta Retreat. Its three-slot garage has its own entry under Garages. Individual property map links identify the building or reported search area. All five listed safehouses have individual GTA6GPS map pins. The GTA+ Crosstown Garage is reported as Caledonia Boulevard Garage, beside Shunters body shop in Crosstown. Its dedicated [garage map](https://gta-6-map.com/place/caledonia-boulevard-garage) and [pickup guide](https://timesaver.gg/tools/gta-6/cars/free) are included. GTA6GPS provides a nearby Dutch Courage landmark, not a dedicated garage pin; confirm the garage icon in-game.

**Advanced tracker registration:** Deliver the Leaf Links Mamba GT, continue through Chapter 4 Photo/Shoot and wait for Randy’s explicit unlock call. The Key Cloner alone does not unlock registration. [Tracker unlock and Mamba walkthrough](https://rarethief.com/gta-vi-how-to-remove-advanced-trackers-steal-the-declasse-mamba-gt/). Check the active board rather than assuming every tracked request is mandatory. [Wish List locations](https://www.videogameschronicle.com/guide/gta-6-randys-wish-list-car-locations/).

**1010 Cheetah:** Start the Snapmatic collaboration after Dealer’s Choice; the post can disappear by Hidden Charges. Complete the five photographs and claim Southside Storage (1010). The garage is free but the car requires registration. Vanessa’s Growler is already registered when her garage opens. [Mural hunt](https://rarethief.com/gta-vi-1010-murals-and-free-grotti-cheetah-guide/) · [Free garage access](https://rarethief.com/gta-vi-free-garages-guide/) · [Stunt rewards](https://timesaver.gg/blog/gta-6-stunts).

**Randy alternate vehicles:** [Vehicle scan examples](https://gta6gps.com/map/game/randys-wish-list) show accepted models and variants outside the fixed mission pins. The displayed sale value depends on condition and is not the mission payout. Check the active request and scan before delivery.

## PS5 and Xbox Cheats

Choose **PS5 Cheats** or **Xbox Cheats** to browse all **61 cheats with D-pad sequences**, grouped by type. Patched Exploits is the final menu item for historical glitches, separate from built-in codes. Finish the main story and the individual unlock challenge; check **Progress > Cheats**. In free roam open the phone with D-pad Up, hold L1 + R1 (PS5) or LB + RB (Xbox), and enter the sequence. Save before using cheats: saving and trophies or achievements are disabled during the session.

The app displays inputs; it does not send controller commands. The 22 remaining screenshot-based legacy sequences are listed separately under Unverified codes. Matching older inputs have been removed in favor of the D-pad sequences.

Cheat references: [GamesRadar+](https://www.gamesradar.com/games/grand-theft-auto/gta-6-cheats/), [GTA Addict](https://gtaaddict.com/gta-6/cheats/), [GTADB](https://gtadb.net/gta-6/cheats/).

## Mock Loaders

The app includes **45 full-screen images**, with **30 GTA VI** scenes and **15 Dungeons & Dolphins** scenes. The gallery browses the enabled sets. Press **Left** or **Right** to switch images and **Back** to exit.

**Mock Loader Settings** offers separate toggles for the GTA VI and Dungeons & Dolphins sets. Use **Up/Down** to choose a set and **OK** to enable or disable it. The default gallery shows GTA VI. Enable Dungeons & Dolphins to add its 15 images. Disabling both sets displays **No sets enabled** in the gallery.

When the app launches, it shows a **random image from the enabled collection(s) for 0.5 seconds**, then opens the main menu. If both sets are disabled, the main menu appears without a splash. Image files are loaded individually for display. When opening or returning from GTA NFC Link, an animated hourglass overlays one randomly selected image from the enabled sets. Disabling both sets also skips the mock loading screen during module transitions.

## Map and guide coverage

The catalog contains 10,446 distinct item-to-URL references across 3,477 linked entries, with a maximum of four per item. These include individual map locations, shared venue maps and walkthroughs; they do not represent distinct physical pickup sites. All 480 named cards, 397 stunts and 89 WAiNK landmarks, curiosities and sculptures have item-level references.

### Activity and collection details

- Shooting Range: all 42 medal entries include target scores or times.
- Drone Trials: 42 trial entries include prize amounts and par times.
- Race Challenges: all 13 entries include medal targets; Unique Race Wins tracks 40 separate races.
- Wildlife: Collections → Wildlife provides species checklists, Bret’s Target Decks and Legendary Animals. The Quick Guide covers animal study, fishing and hunting delivery mechanics.
- Book Swaps: all seven shelves have visual approach clues and reading controls; the publication guide includes alternate copies during Climbing the Cellerichain.
- Kenton’s Treasures: 41 relics across seven sets, separate from the 33 underwater discoveries.
- Standout Vehicles: includes acquisition instructions, performance ratings, registration costs and tracker conditions where known.
- Alternate locations are included in the watch, meteorite, flamingo and search-lead lists.

## Sources and reference accuracy

Location clues cover pickup landmarks, access requirements and completion instructions.

GTA VI Companion is an **unofficial fan reference** based on linked third-party guides, interactive maps, screenshots, and community discussions. This is not an official Rockstar guide. Codes, collectible positions, vehicle spawns, mission availability, prices, and exploit behavior can depend on story progress, character, time, or game patches. A map pin or general search area does not establish an exact, repeatable spawn.

Collection totals describe the app’s checklist entries. Alternate locations may share a checkmark.

## Project and community

- [GTA VI Companion source repository](https://github.com/RogueMaster/GTA_VI_Companion)
- [Patreon](https://www.patreon.com/RogueMaster)
- [Extended source directory](more_sources.md) — additional maps, walkthroughs and guide references.
- [Changelog](changelog.md) — release history.
- [Additional collection notes](extra.md) — additional location and collection notes.

**Additional collection walkthroughs:** [Vice City Narcos](https://www.powerpyx.com/gta-6-vice-city-narcos-collectible-card-set-locations/), [Vice City Manatees](https://www.powerpyx.com/gta-6-vice-city-manatees-collectible-card-set-locations/), [Jack of Hearts Dancers](https://www.powerpyx.com/gta-6-jack-of-hearts-dancers-collectible-card-set-locations/), [Snapmatic animals](https://www.powerpyx.com/gta-6-all-unique-snapmatic-animal-locations-legendary-animals/) and [Randy’s Wish List](https://alcasthq.com/gta-6-randys-wish-list/).
