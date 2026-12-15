# GTA VI Companion — Catalog maintenance and reconciliation

This document records internal source comparisons, unresolved identity matches, progress-ID decisions and historical research notes. These are not verified gameplay claims.

## November 30 — Collection and capacity reconciliation

- The 125-flamingo route and 116-marker checklist overlap existing entries. New named search areas are not a proof of 118 independently verified destruction slots. Existing generic leads may overlap; do not change existing IDs until matching screenshots and marker coordinates establish identity. The Cash Flow shelter and flea-market tarp were not merged.
- The 139-fragment checklist and 135/144-marker map directories differ. New wreck and inland search areas are separated from existing BURG facility records; shared guide links are not individual GPS pins. No fixed global meteorite total is asserted.
- Hunting deck additions: https://www.powerpyx.com/gta-6-all-brets-target-decks-locations-brets-hunts and https://www.keengamer.com/articles/guides/gta-6-hunting-guide-all-61-hunting-animals-and-locations/ . Added encounter and retrieval advice; deck payouts and requirements preserved.
- Card references: https://gtadb.net/articles/gta-6-los-santos-pounders-trading-card-locations/ ; https://gtadb.net/articles/gta-6-ed-comics-universe-trading-card-locations/ ; https://gtadb.net/articles/gta-6-los-santos-panic-trading-card-locations/ . Existing alternate identities/locations retained.
- Capacity check found four obsolete Dispatch references to watch IDs 2423, 2424, 2529 and 2531 that were moved to Location Search Leads. Removed the stale Dispatch targets only; the active search leads, progress IDs and links remain intact.
- Catalog capacity: 149 TSV files, 10,565 rows, 2,056,865 bytes on SD. Largest file 89,018 bytes (262,144-byte limit); largest record 2,792 bytes including newline (4,096-byte limit); largest file by rows is Dispatch with 981 (4,096-row limit). Collection index uses 4 bytes per row plus a sentinel, and the largest ordinary collection currently needs 1,040 bytes. The 1,024-byte progress bitmap permits IDs 1–8191; highest allocated active ID 5336, leaving 2,855 sequential IDs without reusing historical gaps. No RAM buffer or save-format increase. Host tests of actual gta_catalog_io.c covered all rows, indexed reads, Dispatch streaming, new link lookups, rejection at file/row/record limits, failed allocation, and an added 500-row fixture. Full firmware compilation, FAP packaging and device heap profiling remain separate release checks.
- Research sources and new ID assignments:

- 5300: Oceanarium - Railing — https://leonidaguide.com/guides/gta-6-cocaine-flamingo-locations
- 5301: Oceanarium - Rear of Box — https://leonidaguide.com/guides/gta-6-cocaine-flamingo-locations
- 5302: Oceanarium - Mangroves — https://leonidaguide.com/guides/gta-6-cocaine-flamingo-locations
- 5303: Downtown - Marina Park — https://leonidaguide.com/guides/gta-6-cocaine-flamingo-locations
- 5304: Galina Ballet Opera House — https://leonidaguide.com/guides/gta-6-cocaine-flamingo-locations
- 5305: The Atoll - Garden — https://leonidaguide.com/guides/gta-6-cocaine-flamingo-locations
- 5306: Little Cuba - Workshop — https://leonidaguide.com/guides/gta-6-cocaine-flamingo-locations
- 5307: Bayside - Chess Game — https://www.wikigtavi.com/map/cocaine-flamingos
- 5308: Vice Decor - Nola Roof — https://www.wikigtavi.com/map/cocaine-flamingos
- 5309: Balsero - River Edge — https://www.wikigtavi.com/map/cocaine-flamingos
- 5310: Zotico’s Bar — https://www.wikigtavi.com/map/cocaine-flamingos
- 5311: South Kelly - Restrooms — https://game-checklists.com/gta6/cocaine-flamingos-checklist/
- 5312: Vinewood Beach - Basketball Hoop — https://game-checklists.com/gta6/cocaine-flamingos-checklist/
- 5313: Vinewood Beach - Waterfront — https://game-checklists.com/gta6/cocaine-flamingos-checklist/
- 5314: Little Hardin - South End — https://game-checklists.com/gta6/cocaine-flamingos-checklist/
- 5315: Crude Islands - Selfie Circle — https://game-checklists.com/gta6/meteorites-checklist/
- 5316: Crude Islands - Hovercraft — https://game-checklists.com/gta6/meteorites-checklist/
- 5317: Crude Islands - Offshore — https://game-checklists.com/gta6/meteorites-checklist/
- 5318: Gloriana Key - Kraken — https://game-checklists.com/gta6/meteorites-checklist/
- 5319: Key Lento - Fishing Vessel — https://game-checklists.com/gta6/meteorites-checklist/
- 5320: Key Lento - Freighter — https://game-checklists.com/gta6/meteorites-checklist/
- 5321: Key Lento - Submarine — https://game-checklists.com/gta6/meteorites-checklist/
- 5322: Shoeless Keys - Yacht — https://game-checklists.com/gta6/meteorites-checklist/
- 5323: Shoeless Keys - Sailing Ship — https://game-checklists.com/gta6/meteorites-checklist/
- 5324: Corsair Key - Aircraft Tail — https://game-checklists.com/gta6/meteorites-checklist/
- 5325: Key Lento - Underwater Hotel — https://game-checklists.com/gta6/meteorites-checklist/
- 5326: Bobcat Key - Dive Site — https://game-checklists.com/gta6/meteorites-checklist/
- 5327: Little Hardin - Southeast of Lighthouse — https://game-checklists.com/gta6/meteorites-checklist/
- 5328: Little Hardin - Northwest of Lighthouse — https://game-checklists.com/gta6/meteorites-checklist/
- 5329: Little Hardin - Tree — https://game-checklists.com/gta6/meteorites-checklist/
- 5330: Richard Barebone - Water — https://game-checklists.com/gta6/meteorites-checklist/
- 5331: Millport - Water — https://game-checklists.com/gta6/meteorites-checklist/
- 5332: Grayson - Bridge — https://game-checklists.com/gta6/meteorites-checklist/
- 5333: Bonanza - Bridge — https://game-checklists.com/gta6/meteorites-checklist/
- 5334: Moreau - Cliff Rock — https://game-checklists.com/gta6/meteorites-checklist/
- 5335: Mount Kalaga - Waterfall — https://game-checklists.com/gta6/meteorites-checklist/
- 5336: Emerald Springs - Yellow Cable — https://game-checklists.com/gta6/meteorites-checklist/

## Standout performance and card reconciliation — November 27, 2026

Sources: [GTA Town road comparison](https://gtatown.com/garage/best-cars/standout-car), [GTA Town off-road comparison](https://gtatown.com/garage/best-off-road-standout-vehicles), [FindLeonida card directory](https://findleonida.com/en/collectibles/trading-cards/).

- 525 distinct field-level additions across 237 existing records: 236 vehicle road composites, 225 off-road menu ratings, 63 other menu ratings (12 speed, 16 acceleration, 15 asphalt handling, 20 strength), and one card pickup landmark. A record can have more than one added field. No new checklist slots or GPS links were created.
- GTA Town road composites are site-defined comparison values, not an in-game rating. Menu ratings use a 0–10 scale; GTA Scoop scores use a distinct 0–1000 scale. Existing values and tiers were preserved, and existing numeric off-road ratings were not repeated.
- The four unmatched labels Flipside Enduro, Bret's Rebel, Dubsta (custom), and Elegy (custom) were not forced into other slots. Vanessa's Growler was matched to the existing pink-bow reward (ID 233). Unlisted vehicles, aircraft and watercraft were not assigned inferred ratings.
- FindLeonida's 480-card directory was reviewed as a search aid, not a definitive game checklist. Existing landmark descriptions already covered several candidates. Only the additional Flamingo Parkway shelf-corner clue for Maximus Goldbart (Yellow), ID 873, was added; the conflicting Beverly/Dominant identity remains unresolved.
- Remaining research: exact pickup points for roster-only vehicles, source conflicts on collectible identities and map totals, and individual wildlife encounter locations. No claim of in-game confirmation or hardware testing is made.


## Stunt jump illustrated-route crosswalk — November 27, 2026

Source: [PowerPyx illustrated route](https://www.powerpyx.com/gta-6-all-stunt-jump-locations/). All 130 supplied stunt records matched by name, with one spelling normalization. Two county assignments differ from the archive; the app menu grouping, saved IDs and row order are unchanged. Guide numbers are navigation indexes, not in-game IDs. Text-fragment targets have not been tested on a physical Flipper or in a browser.

| Existing ID | Catalog title | Guide county | Guide stop | Individual link added |
|---:|---|---|---:|---|
| 896 | Mile Zero Air Station South | Mariana | 1 | Yes |
| 897 | Mile Zero Air Station Southeast | Mariana | 2 | Yes |
| 901 | Saltrock Bridge West | Mariana | 3 | Yes |
| 900 | Saltrock Bridge East | Mariana | 4 | Yes |
| 870 | Key Lento Bridge West | Mariana | 5 | Yes |
| 869 | Key Lento Bridge East | Mariana | 6 | Yes |
| 902 | Schlott Construction Key Lento | Mariana | 7 | Yes |
| 899 | Ocean Sound Road | Mariana | 8 | Yes |
| 903 | Southpoint Airfield | Mariana | 9 | Yes |
| 871 | Longneck Trail | Mariana | 10 | Yes |
| 904 | US Route 82 Construction | Mariana | 11 | Yes |
| 867 | Goliath Global Quarry Railroad | Mariana | 12 | Yes |
| 868 | Goliath Global Quarry Storage | Mariana | 13 | Yes |
| 865 | Goliath Global Quarry Heap | Mariana | 14 | Yes |
| 866 | Goliath Global Quarry Lakeside | Mariana | 15 | Yes |
| 864 | Goliath Global Quarry Conveyor | Mariana | 16 | Yes |
| 898 | Nehrling River | Mariana | 17 | Yes |
| 817 | Peregrine Bay Coastal | Vice-Dale | 18 | Yes |
| 776 | Hamlet Backyard | Vice-Dale | 19 | Yes |
| 739 | Anderson Murphy Construction | Vice-Dale | 20 | Yes |
| 740 | Apollo Aggregates Quarry | Vice-Dale | 21 | Yes |
| 750 | Gator Plaza Parking | Vice-Dale | 22 | Yes |
| 816 | Peacock Estate | Vice-Dale | 23 | Yes |
| 823 | Skorpen Brothers Recycling | Vice-Dale | 24 | Yes |
| 744 | Cargo Road Construction | Vice-Dale | 25 | Yes |
| 751 | Go Postal | Vice-Dale | 26 | Yes |
| 947 | West Vice-Dale County Broken Bridge | Vice-Dale | 27 | Yes |
| 820 | Schlott Construction West Vice-Dale County | Vice-Dale | 28 | Yes |
| 779 | Interstate 404 | Vice-Dale | 29 | Yes |
| 863 | West Vice-Dale County Landfill | Vice-Dale | 30 | Yes |
| 828 | VCIA North Central Gate | Vice-Dale | 31 | Yes |
| 827 | VCIA Gator Parking | Vice-Dale | 32 | Yes |
| 826 | VCIA Concourse | Vice-Dale | 33 | Yes |
| 742 | Banner Hotel & Spa Parking | Vice-Dale | 34 | Yes |
| 746 | DTH Depot Parking | Vice-Dale | 35 | Yes |
| 829 | VCIA Storage Facility | Vice-Dale | 36 | Yes |
| 860 | Vice City Parking Department Salton | Vice-Dale | 37 | Yes |
| 861 | Vice City Parking Department Tequesta | Vice-Dale | 38 | Yes |
| 824 | Tequesta MVP Park | Vice-Dale | 39 | Yes |
| 825 | Tequesta Park In | Vice-Dale | 40 | Yes |
| 819 | SW 4th Avenue Construction | Vice-Dale | 41 | Yes |
| 858 | Vice City Parking Department Downtown | Vice-Dale | 42 | Yes |
| 830 | Valdemar on the River Parking North | Vice-Dale | 43 | Yes |
| 831 | Valdemar on the River Parking South | Vice-Dale | 44 | Yes |
| 749 | Downtown MVP Park | Vice-Dale | 45 | Yes |
| 821 | Shoreline Park Amphitheater | Vice-Dale | 46 | Yes |
| 784 | Mariner's Highway | Vice-Dale | 47 | Yes |
| 818 | Port Vice City Plus Parking | Vice-Dale | 48 | Yes |
| 747 | Dalton Island Sculpture Park | Vice-Dale | 49 | Yes |
| 789 | Ocean Beach Marina | Vice-Dale | 50 | Yes |
| 777 | Harrison Harbor Parking | Vice-Dale | 51 | Yes |
| 857 | Vice Beach Police Headquarters | Vice-Dale | 52 | Yes |
| 745 | Cruda Y Asi | Vice-Dale | 53 | Yes |
| 822 | Sixth & Harper Parking | Vice-Dale | 54 | Yes |
| 790 | Ocean Beach Plus Parking | Vice-Dale | 55 | Yes |
| 788 | Ocean Beach MVP Park South | Vice-Dale | 56 | Yes |
| 859 | Vice City Parking Department Ocean Beach | Vice-Dale | 57 | Yes |
| 856 | Vice Beach Park In | Vice-Dale | 58 | Yes |
| 738 | 7777 Ocean Beach Parking | Vice-Dale | 59 | Yes |
| 786 | Nolan Center Parking | Vice-Dale | 60 | Yes |
| 787 | Ocean Beach MVP Park North | Vice-Dale | 61 | Yes |
| 778 | Hoopla Construction | Vice-Dale | 62 | Yes |
| 748 | Dolly and Darrel Zimmermann Parking | Vice-Dale | 63 | Yes |
| 791 | Opulence Construction | Vice-Dale | 64 | Yes |
| 781 | Interstate 97 West | Vice-Dale | 65 | Yes |
| 780 | Interstate 97 East | Vice-Dale | 66 | Yes |
| 785 | Mastodon U.S.A Stunt jump | Vice-Dale | 67 | Yes |
| 743 | Blackwell Sandrock | Vice-Dale | 68 | Yes |
| 782 | La Perle Parking Lot | Vice-Dale | 69 | Yes |
| 862 | Vice-Dale Police Parking | Vice-Dale | 70 | Yes |
| 741 | Apollo Aggregates South | Vice-Dale | 71 | Yes |
| 783 | Leone Street | Vice-Dale | 72 | Yes |
| 931 | Lake Leonida Lock South | Leonard | 73 | Yes |
| 980 | Waste Transfer Services Lake | Leonard | 74 | Yes |
| 982 | Waste Transfer Services Pond | Leonard | 75 | Yes |
| 981 | Waste Transfer Services North | Leonard | 76 | Yes |
| 983 | Waste Transfer Services South | Leonard | 77 | Yes |
| 949 | Lake Bonner Construction East | Leonard | 78 | Yes |
| 950 | Lake Bonner Construction West | Leonard | 79 | Yes |
| 979 | Thundergolf | Leonard | 80 | Yes |
| 951 | Lake Leonida Lock East | Leonard | 81 | Yes |
| 977 | Richard Barebone Overpass South | Leonard | 82 | Yes |
| 976 | Richard Barebone Overpass North | Leonard | 83 | Yes |
| 978 | The Free State of Henry Perculay | Leonard | 84 | Yes |
| 948 | Kalaga River | Leonard | 85 | Yes |
| 946 | The Hog House | Kelly | 86 | Yes |
| 925 | Gellhorn Pylons | Kelly | 87 | Yes |
| 924 | Gellhorn International Raceway | Kelly | 88 | Yes |
| 911 | Gellhorn Hilltop | Kelly | 89 | Yes |
| 909 | Gellhorn Campsite | Kelly | 90 | Yes |
| 905 | Abandoned Radio Station | Kelly | 91 | Yes |
| 906 | Axiom House | Kelly | 92 | Yes |
| 908 | Draper Island | Kelly | 93 | Yes |
| 910 | Gellhorn Drive-In Theatre | Kelly | 94 | Yes |
| 941 | Prairie Court | Kelly | 95 | Yes |
| 940 | Port Gellhorn Center of Praise & Purpose | Kelly | 96 | Yes |
| 927 | Gellhorn Roadworks West | Kelly | 97 | Yes |
| 926 | Gellhorn Roadworks East | Kelly | 98 | Yes |
| 945 | Starlet Motel Construction | Kelly | 99 | Yes |
| 928 | Howe Dairy | Kelly | 100 | Yes |
| 907 | County Route 62 Roadworks | Kelly | 101 | Yes |
| 929 | Kelly River | Kelly | 102 | Yes |
| 943 | South Ambrosia Broken Bridge | Kelly | 103 | Yes |
| 944 | South Ambrosia Water Treatment | Kelly | 104 | Yes |
| 942 | Saputka River | Kelly | 105 | Yes |
| 935 | Manifest Canyon Trail East | Kelly | 106 | Yes |
| 936 | Manifest Canyon Trail West | Kelly | 107 | Yes |
| 939 | North Kelly County Railroad | Kelly | 108 | Yes |
| 938 | North Kelly County Ledge | Kelly | 109 | Yes |
| 937 | Mud Club Pond | Kelly | 110 | Yes |
| 934 | Manifest Canyon | Kelly | 111 | Yes |
| 930 | Lake Leonida Lock Northwest | Kelly | 112 | Yes |
| 933 | Lake Leonida Lock West | Kelly | 113 | Yes |
| 932 | Lake Leonida Lock Southwest | Kelly | 114 | Yes |
| 1013 | Mount Kalaga Lookout Point | Lummox | 115 | Yes |
| 990 | Kalaga Roadside | Lummox | 116 | Yes |
| 1010 | Millport Harbor | Lummox | 117 | Yes |
| 1014 | Mount Kalaga Visitor Center | Lummox | 118 | Yes |
| 1017 | West Kalaga Logging | Lummox | 119 | Yes |
| 987 | Kalaga Pond | Lummox | 120 | Yes |
| 988 | Kalaga Ramp | Lummox | 121 | Yes |
| 989 | Kalaga Ridge | Lummox | 122 | Yes |
| 986 | Grayson Rail Tunnel | Lummox | 123 | Yes |
| 985 | Dock Coal Company Freeway | Lummox | 124 | Yes |
| 1012 | Moreau Coal Mound | Lummox | 125 | Yes |
| 1016 | US Route 628 | Lummox | 126 | Yes |
| 1011 | Moreau Broken Bridge | Lummox | 127 | Yes |
| 1015 | North Moreau Broken Bridge | Lummox | 128 | Yes |
| 984 | Bonanza Harbor | Lummox | 129 | Yes |
| 991 | Macalister Gold Mine | Lummox | 130 | Yes |

County differences:
- ID 931 (Lake Leonida Lock South): archive Kelly; guide Leonard.
- ID 947 (West Vice-Dale County Broken Bridge): archive Kelly; guide Vice-Dale.
- Thundergolf is spelled Thundergulf in the guide; no rename.

## Earlier source crosswalks and internal notes

**Meteorite source reconciliation (November 27):** [GTA6GPS 49-marker directory](https://gta6gps.com/map/game/meteorites) and [GTADB 50-area guide](https://gtadb.net/articles/gta-6-meteorites-locations-guide/) reviewed in full. These overlap, and neither is a verified unique-fragment roster. All 83 existing checklist records and IDs are retained. The following GTA6GPS directory crosswalk distinguishes checklist entries, provisional location leads, shared cave pins and unassigned search markers.

| GTA6GPS marker | Catalog disposition |
|---|---|
| [918960](https://gta6gps.com/?p=pin-918960) | Unassigned — Fresh crater; several fragments reported, compare Kalaga 2512 only after matching the site. |
| [918503](https://gta6gps.com/?p=pin-918503) | Provisional lead: 5020 |
| [918818](https://gta6gps.com/?p=pin-918818) | Shared cave: 1277, 4288 |
| [918819](https://gta6gps.com/?p=pin-918819) | Provisional lead: 4289 |
| [990064](https://gta6gps.com/?p=pin-990064) | Checklist: 2064 |
| [918961](https://gta6gps.com/?p=pin-918961) | Unassigned — Broken bridge by Buck Creek Country Store; possibly random spawn. |
| [918963](https://gta6gps.com/?p=pin-918963) | Unassigned — Path beside Boiled Peanuts Stand; two bicycles. |
| [918966](https://gta6gps.com/?p=pin-918966) | Unassigned — Steel Drop ground pickup; compare next marker. |
| [918968](https://gta6gps.com/?p=pin-918968) | Unassigned — Steel Drop coordinate (-2036, 8283); uniqueness relative to 918966 unknown. |
| [918969](https://gta6gps.com/?p=pin-918969) | Unassigned — Lummox rock area; precise landmark absent. |
| [917861](https://gta6gps.com/?p=pin-917861) | Provisional lead: 4326 |
| [918958](https://gta6gps.com/?p=pin-918958) | Unassigned — Two red fragments at a pool; Lummox label conflicts with Waning Sands pool 3656. |
| [918034](https://gta6gps.com/?p=pin-918034) | Provisional lead: 5014 |
| [918035](https://gta6gps.com/?p=pin-918035) | Checklist: 2056 |
| [918224](https://gta6gps.com/?p=pin-918224) | Provisional lead: 5015 |
| [918225](https://gta6gps.com/?p=pin-918225) | Provisional lead: 5016 |
| [918501](https://gta6gps.com/?p=pin-918501) | Provisional lead: 5017 |
| [918688](https://gta6gps.com/?p=pin-918688) | Provisional lead: 4245 |
| [918815](https://gta6gps.com/?p=pin-918815) | Provisional lead: 4290 |
| [918816](https://gta6gps.com/?p=pin-918816) | Provisional lead: 4348 |
| [918820](https://gta6gps.com/?p=pin-918820) | Provisional lead: 4291 |
| [915726](https://gta6gps.com/?p=pin-915726) | Provisional lead: 5019 |
| [917815](https://gta6gps.com/?p=pin-917815) | Provisional lead: 4350 |
| [917851](https://gta6gps.com/?p=pin-917851) | Checklist: 2513 |
| [917943](https://gta6gps.com/?p=pin-917943) | Checklist: 3592 |
| [917944](https://gta6gps.com/?p=pin-917944) | Checklist: 3590 |
| [918036](https://gta6gps.com/?p=pin-918036) | Checklist: 3655 |
| [918157](https://gta6gps.com/?p=pin-918157) | Provisional lead: 4351 |
| [918967](https://gta6gps.com/?p=pin-918967) | Unassigned — Wonder Whale vicinity; submerged boat toilet, not the helicopter pin. |
| [917873](https://gta6gps.com/?p=pin-917873) | Checklist: 2058 |
| [917878](https://gta6gps.com/?p=pin-917878) | Provisional lead: 5018 |
| [917903](https://gta6gps.com/?p=pin-917903) | Provisional lead: 4399 |
| [917938](https://gta6gps.com/?p=pin-917938) | Provisional lead: 4400 |
| [917945](https://gta6gps.com/?p=pin-917945) | Checklist: 2417 |
| [917946](https://gta6gps.com/?p=pin-917946) | Provisional lead: 5021 |
| [918202](https://gta6gps.com/?p=pin-918202) | Provisional lead: 4349 |
| [918817](https://gta6gps.com/?p=pin-918817) | Provisional lead: 4401 |
| [918156](https://gta6gps.com/?p=pin-918156) | Checklist: 2521 |
| [918502](https://gta6gps.com/?p=pin-918502) | Shared cave: 2050, 2051, 2052, 2053, 2054, 4402 |
| [990060](https://gta6gps.com/?p=pin-990060) | Shared cave: 2050, 2051, 2052, 2053, 2054 |
| [990061](https://gta6gps.com/?p=pin-990061) | Shared cave: 2050, 2051, 2052, 2053, 2054 |
| [990062](https://gta6gps.com/?p=pin-990062) | Shared cave: 2050, 2051, 2052, 2053, 2054 |
| [990063](https://gta6gps.com/?p=pin-990063) | Shared cave: 2050, 2051, 2052, 2053, 2054 |
| [918962](https://gta6gps.com/?p=pin-918962) | Checklist: 2421 |
| [918965](https://gta6gps.com/?p=pin-918965) | Checklist: 2420 |
| [918158](https://gta6gps.com/?p=pin-918158) | Checklist: 2419 |
| [918560](https://gta6gps.com/?p=pin-918560) | Checklist: 3773 |
| [990065](https://gta6gps.com/?p=pin-990065) | Checklist: 2073 |
| [918689](https://gta6gps.com/?p=pin-918689) | Checklist: 3589 |

**GTADB approximate-search coverage:** All 50 marker links are accounted for: 41 in item-level TSV associations, nine below as unassigned comparisons. The latter are not checklist credit.

| GTADB marker | Unassigned comparison |
|---|---|
| [000936](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_000936&type=meteorites) | South Key Lento islet, fallen tree; compare 3592 and 5019. |
| [000938](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_000938&type=meteorites) | South Key Lento shoreline roots; compare 3591 and 3592. |
| [000948](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_000948&type=meteorites) | Long island west of air station, northern trees; no established match. |
| [001371](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_001371&type=meteorites) | Western Keys shoreline dead tree; compare 5016. |
| [001380](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_001380&type=meteorites) | Western Keys mangrove roots; compare 4401. |
| [001381](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_001381&type=meteorites) | Sunken vessel northwest of Key Lento; compare 3655, not the helicopter by the buoy. |
| [001384](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_001384&type=meteorites) | Station beneath western Keys offshore buoy; compare Burg facility entries 3643/3644. |
| [000945](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_000945&type=meteorites) | Grassrivers island carcass; compare 3772, exact island not established. |
| [001372](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_001372&type=meteorites) | Northern islands campfire chair; compare 3660, exact location not established. |

No new progress IDs allocated; the 117-marker GTABase directory is still JavaScript-only in retrieved material. The two source audits are closed as navigation-reference work, not as proof that all unique fragments are known.



**Questline trophy audit (2.0.1):** The eight qualifying strands are Merle, Freddie, Kirk, Kyle, Alvan, Yago, Papa Audacity and Pilot Pete; credit is awarded at the finale. The [PowerPyx index](https://www.powerpyx.com/gta-6-all-strangers-freaks-side-missions/) and [GTABase roster](https://www.gtabase.com/gta-6/strangers-missions/) agree on this list. Timed errands are distinct from trophy requirements. New November 27 walkthroughs identify [three ATM targets](https://www.powerpyx.com/gta-6-yasmanis-atm-jobs-walkthrough/), the optional [Gold Blammer](https://www.powerpyx.com/gta-6-yasmani-steal-the-gold-blammer-walkthrough/) and [small-bank tips](https://www.powerpyx.com/gta-6-yasmanis-bank-jobs-walkthrough/). The latter two may be skipped by progressing to the Chapter 4 vault tutorial; the ATM tip expires after one in-game day. These are documented under existing mission entries, not assigned new progress IDs. The complete game mission roster is broader than the 43-entry checklist.

**Special Weapons reconciliation (2.0.1):** All 94 named entries in the [PowerPyx 130-slot roster](https://www.powerpyx.com/gta-6-all-weapons/) already map to existing IDs; its remaining 36 entries are unnamed, not 36 proven missing variants. All 24 entries in the [GTA Top free-find and mission guide](https://gta-top.com/en/gta-6/unique-weapons) and all 24 items in the [Palm Underworld retailer table](https://www.gtavl.com/news/gta-6-unique-weapons/) match existing catalog records. These bounded roster checks are complete. Targeted guide references are not new GPS pins. The [November 27 GTA6GPS directory](https://gta6gps.com/map/game/weapon-variants) supplies 25 additional named marker URLs after collision checks. The 137 entries include ordinary weapon pickups: PowerPyx lists the H-AT, GLR40 and Hawk & Little Morgan as standard weapons. Unnamed markers, disputed variant spellings, and store restrictions remain provisional. GTABase's JavaScript-rendered 115-marker list is not individually accessible, so that directory is not declared complete. No new IDs were assigned.

## November 26 research follow-up (2.0.1)

- [Delivery Day](https://www.powerpyx.com/gta-6-delivery-day-meet-randy-walkthrough/) and [Collect the Tempesta](https://www.powerpyx.com/gta-6-collect-the-tempesta-walkthrough/): final wishlist sequence, trophy, follow-up garage, registration and resale terms. Domestic Timbers is a reference-only garage lead, not a new checklist identity.
- [Kenton sets](https://www.powerpyx.com/gta-6-all-kenton-sets-locations-search-the-dive-sites/) and [Maritime Dispute](https://www.powerpyx.com/gta-6-maritime-dispute-stop-by-kentons-shop-walkthrough/): batch progression, contact tracker, late dive unlocks and unresolved discovery overlap for Belpoint/Bobcat. [Fish roster](https://www.powerpyx.com/gta-6-all-fish-fishing/): study versus catch credit.
- [Frampton bunker](https://lootradar.net/secrets/frampton-island-bunker-code-3612), [alternate report](https://gta6.house/guides/gta-6-frampton-island-bunker-code), [robot warehouse](https://lootradar.net/easter-eggs/decor-district-robot-doll-warehouse), [Chase rescue](https://lootradar.net/easter-eggs/furry-rescue-chase-fox-furry-dw-9), [alternate Chase cash report](https://gta6.house/library/characters/chase), [Casanova watch](https://lootradar.net/loot/crowex-octane-kaleidoscope-rainbow-watch-casanova-island), [Freddie retest](https://lootradar.net/secrets/unlock-hurricanes-freddie-bunker-north-leonard-county) and [relationship tip](https://lootradar.net/tips/open-car-door-for-lucia-relationship): reported routes and conditions; no independent game verification.
- Nine individual [GTA6GPS Standout maps](https://gta6gps.com/map/game/standout-vehicles) were matched to existing records. Three candidate pins (918847, 918200, 918701) were withheld because the existing catalog already associates them with other identities or locations; no remapping without reconciliation. All progress IDs and ranges retained.

### Additional vehicle and watch reconciliation

- [GTA6GPS unique vehicle directory](https://gta6gps.com/map/game/unique-vehicles): 8 newly matched individual NFC pins, revised acquisition clues and map coordinates. Existing conflicting location leads retained without reassignment.
- [Vice City Hustle watches](https://www.vicecityhustle.com/guides/gta-6-luxury-watches) and [GTA6 Maps watches](https://gta6-maps.net/categories/luxury-watches): alternate pickup reports, wardrobe credit and minimum watch requirement. Named markers are not necessarily distinct collection slots.

### Card identification and pet menu reconciliation

- [AllThingsHow card table](https://allthings.how/gta-6-collectible-cards-list/) (Nov 26): reported printed player positions, baseball AVG, family categories, artwork subjects and contestant years. Player-level metadata applies to existing color variants; no extra card identities or locations implied. Junior/Tusi Taufua and other differing names remain unresolved; no automatic rename.
- [Nexzy Flamingos](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/vice-city-flamingos-cards), [Penetrators](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/liberty-city-penetrators-cards), [Wrath](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/liberty-city-wrath-cards), [Backyard Wrestling](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/bam-backyard-wrestling-cards): selected photo-based access clues and alternate reports. No new progress IDs.
- [PowerPyx Cats & Dogs](https://www.powerpyx.com/gta-6-all-cats-dogs/) (Nov 26): 34 menu positions. Random residential spawns do not resolve the remaining three cat-specific encounter gaps; unusual-animal locations still need independent confirmation.
- Additional PowerPyx menu-order references: [Hunting](https://www.powerpyx.com/gta-6-all-hunting-animals/), [Fishing](https://www.powerpyx.com/gta-6-all-fish-fishing/), [Birds](https://www.powerpyx.com/gta-6-all-birds/), [Mammals](https://www.powerpyx.com/gta-6-all-mammals/), [Aquatic](https://www.powerpyx.com/gta-6-all-aquatic-animals/), [Reptiles and amphibians](https://www.powerpyx.com/gta-6-all-reptiles-amphibians/). Exact name matches only; differences in the roster do not create extra animals. Menu slots locate a missing entry in the game, not its world spawn.

- [FindLeonida card directory](https://findleonida.com/en/collectibles/trading-cards/) (Nov 26): 79 additional item-specific alternate map references, matched by name, variant and pickup clue. The directory marks 391 of its 480 locations as not checked in-game; these are labeled separately. Existing locations and checkmarks are retained.
- [PC Gamer Missing Persons walkthrough](https://www.pcgamer.com/games/grand-theft-auto/gta-6-missing-persons-locations/) and [GTA6Maps.wiki](https://gta6maps.wiki/gta-6-missing-tourists-locations/): Chapter 1 warehouse lead, victim landmarks, Chapter 2 completion and paired-branch glasses reward. [ViceVaulted tracker](https://www.vicevaulted.com/tracker): November 25 exploit recheck; no independent user tests recorded.

Research cross-checks: [GTA6Ops flamingo video routes](https://gta6ops.com/collectibles/cocaine-flamingos/), [WikiGTAVI watch directory](https://www.wikigtavi.com/map/luxury-watches), [GTA6HelpHub watches](https://gta6helphub.com/guides/gta-6-collectible-watches/), and [Output Lag hunting](https://outputlag.com/guides/gta-6-hunting-bret-vogel/).

- [Card Hunt Delights Dancers](https://cardhuntgta.com/cards/delights-dancers): all 18/18 standard-card identities and reported pickup descriptions reconciled; each has its own guide link where link capacity permits. Vicki has player-reported confirmation at Starlet Motel; others remain guide-reported. [Jack of Hearts](https://cardhuntgta.com/cards/jack-of-hearts-dancers) supplies additional precise pickup landmarks.

**Dancer-set reconciliation:** All 90 dancer-card identities have reported pickup directions and individual timestamped video references (Delights 18/18, Jack of Hearts 36/36, Nine1Nine 36/36). [Jack of Hearts](https://cardhuntgta.com/cards/jack-of-hearts-dancers) lists 36 locations; [Nine1Nine](https://cardhuntgta.com/cards/nine1nine-dancers) lists 35, with [Meghan Silver](https://warppipes.com/en/gta-6/nine1nine-cards/n919-meghan-silver) covered independently at Waning Sands. [Jack of Hearts route](https://gta6ops.com/collectibles/jack-of-hearts-dancers-cards/) and [Nine1Nine route](https://gta6ops.com/collectibles/nine1nine-dancers-cards/) clarify safe and variant access. Catalog coverage is complete; conflicting alternate sightings and actual collection credit remain subject to gameplay verification.

**Wildlife encounter follow-up:** [Gomez at the Pet Cemetery](https://gtaculture.com/guides/gta-6-pet-cemetery-grayson) has a reported nighttime ritual route; [Gomez walkthrough comparison](https://gta6ops.com/collectibles/easter-eggs/) identifies the Light prompt. [Mutated gull heatmap](https://gamemapa.com/en/gta-6/tools/animals/mutated-american-herring-gull/) and [mutated pelican heatmap](https://gamemapa.com/en/gta-6/tools/animals/mutated-eastern-brown-pelican/) provide search coverage but no named sites.

**Additional completed card-set coverage (2.0.1):** 132/132 named pickup slots across six sets matched to full directories: [Vice City Flamingos](https://gta6ops.com/collectibles/vice-city-flamingos-cards/) (24), [Vice City Narcos](https://warppipes.com/en/gta-6/vice-city-narcos-cards/) (24), [Los Santos Corkers](https://gta6ops.com/collectibles/los-santos-corkers-cards/) (24), [Los Santos Panic](https://gta6ops.com/collectibles/los-santos-panic-cards/) (24), [Los Santos Pounders](https://gta6ops.com/collectibles/los-santos-pounders-cards/) (24), and [Backyard Wrestling](https://www.pushsquare.com/guides/gta-6-backyard-wrestling-card-locations) (12). The latter has a second [timestamped 12-card video index](https://www.weareplaystation.fr/communautes/gta-vi/astuces/wiki/gta-6-backyard-wrestling-all-12-collectible-card-locations), with individual NFC walkthrough timestamps. Most sports pickup pairings rely on illustrated fan guides, not independent in-game testing. All 90 previously reconciled dancer cards remain covered: nine sets and 222 identities with pickup coverage. Conflicting alternate sites, colors and safe access remain caveats, not separate cards.

**Remaining sports-card roster reconciliation (2.0.1):** All 126 existing slots across the five remaining sports sets have pickup directions: [Vice City Manatees](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/vice-city-manatees-cards) (24), [Vice City Club de Fútbol](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/vice-city-club-de-futbol-cards) (30), [Liberty City Swingers](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/liberty-swingers-cards) (24), [Liberty City Penetrators](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/liberty-city-penetrators-cards) (24), [Liberty City Wrath](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/liberty-city-wrath-cards) (24). This closes reported pickup coverage for all ten sports teams (246 cards). Together with the wrestling and dancer sets, 14 sets (348/480 identities) now have complete pickup rosters. These are guide-reported, not independently tested; Junior/Tusi Taufua naming, John Morgan shared garage variants, Badge Teal (no photo), and several alternate locations retain their caveats. The [new Manatees video](https://youtu.be/4TtMroFZWRc) is advertised as covering all 24; individual timestamps were not accessible. Individual illustrated guide text-fragment references are supplementary, not new GPS pins. 126 new item-level references were added; 0 were withheld due to link capacity.

**Unresolved roster discrepancy:** [America's Next Top Hooker photographed roster](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/americas-next-top-hooker-cards) lists Beverly Gold rather than Dominant (ID 959); [SweatSchool](https://sweatschool.app/gta-6/collectibles/americas-next-top-hooker-cards/) retains Dominant. Neither is silently reassigned. The 23 matching names/grades retain their current IDs; the northern-islet Beverly Gold lead is not allocated an ID or linked to Dominant. The [GTA Town source audit](https://gtatown.com/locations/americas-next-top-hooker-card-beverly-card-americas-next-top-hooker-020) explicitly reports that another dataset labels the chair/jet-ski pickup Dominant. Its position is reported as (-7994, -5403); this does not establish whether the two names are the same card.

**Comic and novelty card reconciliation (2.0.1):** [Legends of Ratface](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/legends-of-ratface-cards), [Right Wing](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/right-wing-americas-hero-cards) and [ED Comics Universe](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/ed-universe-cards) each match all 36 existing identities to illustrated pickup directions. Seventeen of 18 sets (456/480) now have complete reported roster coverage; 23 additional identities match the [novelty guide](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/americas-next-top-hooker-cards), for 479/480 individual identity matches. The unresolved Dominant/Beverly Gold slot (ID 959) is isolated pending readable collection-menu or pickup evidence; [GTA Town’s audit](https://gtatown.com/locations/americas-next-top-hooker-card-beverly-card-americas-next-top-hooker-020) documents competing labels. The illustrated chair-site image does not establish the printed name. New targeted NFC guide references supplement existing maps; they are not new GPS pins. Conflicting locations remain alternatives, not additional progress entries.


**Standout vehicle directory reconciliation (2.0.1):** All 86 entries in the [GTA Best map directory](https://gtabest.com/gta-6/map/standout-vehicles) match 85 existing records; Third Eye Youga is listed twice. Its individual links resolve to a generic map in the reviewed fetches, so no duplicate generic NFC links were inserted. The 282 existing records now each have at least two distinct item-level references (not necessarily independent sources); 167 have a GTA6GPS direct-pin URL. Alpha Bison identity and the Street Art Squalo alias (210/3619) are distinguished. Existing ordinary-spawn leads and progress IDs remain intact. The [GTABase 254-marker map](https://www.gtabase.com/gta-6/map/?feature=standout-vehicle) requires JavaScript; its individual marker data were not accessible, so that source is not fully reconciled.

**Named roster leads:** The [GamesDB 25-set roster](https://gamesdb.gg/gta-6/vehicles/standout) reports 271 named variants. All 17 names also appear in the [Alcast named roster](https://alcasthq.com/gta-6-standout-vehicles/). These are separately named variants now allocated as IDs 5222–5238 after enumerating every progress-bearing record in the complete supplied archive and comparing both progress-range indexes. Targeted variant and mission guides distinguish several previously ambiguous aliases. These leads also appear in Stunts & collections.

- **Lagoon Schafter:** Ocean Beach container; Street Racer; speed 7.6, acceleration 7.5, handling 4.5. Separate from Nightlight.
- **Burning Cypher:** Port Gellhorn container; Stock Car; speed 8, acceleration 8.3, handling 5.2. Separate from Bareback and Pop Art.
- **Status RSX:** Gellhorn Raceway recovery truck; Stock Car; speed 8.7, acceleration 8.7, handling 7; reported registration $40,650, sale $10,655.
- **Highwayman Sanchez:** Billy robbery story bike; Race Bikes; retention not verified.
- **Smokescreen Carbon RS:** Port Gellhorn building-site container; Race Bikes; speed 7, acceleration 8, handling 7.6. Not Hung Carbon RS.
- **Bullion Gauntlet:** Millport cargo container; Ripped & Shredded.
- **Beast Chino:** Lake Tallaloko luxury resort; Retro; exact parking spot not verified.
- **Dogfight FCR:** VCIA flight school; Retro; aviation styling, not Booty FCR 1000.
- **Obsidian Sovereign:** Draper Island shipping container; Retro; not Peacock or Blood Fever.
- **Raul's Coquette Classic:** Ocean Beach marina; Retro; distinct from ordinary 1964 Coquette in variant lists.
- **AudaCity Sanchez:** Chapter 3 Trial by Tire, La Perle parking garage; use during mission, retention not verified.
- **AudaCity Sandking:** Chapter 3 Quit Your Job, Sell Your House; after hospital drop-off keep or sell. Alternate Vice City Sign stunt: Key Cloner, alarm, no tracker. Reported registration $4,400.
- **Interdimensional Youga:** Abandoned in Mount Kalaga National Park; Fine Art; separate from Third Eye at Grayson.
- **Lacewing Maverick:** Crosstown rooftop; Law & Order; exact roof access not verified.
- **Independence Boomazoom:** Bar by Lake Leonida; Americana-style livery; exact bar unverified.
- **Sandblasted Cliffhanger:** Breakwater Quarry container corroborated by GTABase and GTA Town; All-Terrain; distinct from Magma.
- **Chrome Street Blazer:** Roadside cargo crate, Port Gellhorn; All-Terrain; distinct from Azalea and Tormentor.

**Variant source cross-checks:** [Lagoon Schafter](https://gtatown.com/garage/vehicles/lagoon-schafter), [Burning Cypher](https://gtatown.com/garage/vehicles/burning-cypher), [Status RSX](https://gtatown.com/garage/vehicles/status-rsx), [Smokescreen Carbon RS](https://gtatown.com/garage/vehicles/smokescreen-carbon-rs), [Coquette variant comparison](https://gameta.gg/gta6/vehicles/64-invetero-coquette/), [Interdimensional Youga](https://gtatown.com/garage/vehicles/interdimensional-youga), [Sandblasted Cliffhanger](https://www.gtabase.com/gta-6/vehicles/sandblasted-cliffhanger), [AudaCity Sanchez](https://www.gtabase.com/gta-6/vehicles/audacity-sanchez), [Sandking acquisition](https://howtovideogame.com/gta-6-sandking-location/), [Papa mission walkthrough](https://www.powerpyx.com/gta-6-quit-your-job-sell-your-house-help-papa-audacity-walkthrough/). Rosters may share upstream data; repeated listings are not independent gameplay evidence.

**Other Animals reconciliation:** [BattlePass Nov 27 roster and order](https://battlepass.ru/gta6/gaidy/other-animals) supplies 23/23 reported menu positions and Hamlet search regions for the mutant gull and pelican. [Filmed polar bear encounter references](https://getvicekeys.com/guides/gta-6-polar-bear-truck-bret-vogel) identify the eastern Leonard coastal highway near Waning Sands; [alternate highway reports](https://cutscenewire.com/games/gta-6/side-content/should-you-free-the-polar-bear-in-gta-6-and-where-to-find-it/) and [study/photo distinction](https://gta6ops.com/guides/random-encounters/) supplement the guide. [Gertrude player report](https://www.nitter.cf/arielsis/status/2124213435353477557) gives Capri only; no confirmed point. Seven unidentified encounter sites remain: Baby Bonnet Cat, Bob-cut Maltese, Diva Poodle, Police Poodle, Pretty Pig, Snowbird Raccoon, Star-Spangled Raccoon. Patriot Cat and Rainbow Poodle have reported encounter areas (Pass 17).

### Collection reconciliation — additional 2.0.1 research

- AHOL: all 112 numbered artworks cross-checked against the [GTA6Ops roster](https://gta6ops.com/collectibles/ahol-street-art/); collection-area labels can differ from physical pickup locations.
- Stunt jumps: 130 named jumps cross-checked against the [GTA6Ops roster](https://gta6ops.com/collectibles/stunt-jumps/). Two county assignments conflict; existing IDs and menu grouping retained.
- BASE jumps: all 25 named jump/par entries cross-checked; timestamped walkthroughs added where NFC capacity permits. Approximate aerial coordinates are community reports, not real-world GPS.
- Snapmatic: nine clue-gated hunts cross-checked against [Insider Gaming](https://insider-gaming.com/); the two extra rare-animal entries are outside that nine-hunt roster.
- Added Papa mission-specific stunt routes and Randy alternate spawn reports. Targeted text-fragment references are directory navigation, not independent GPS markers. Video playback, browser scrolling and actual game progression have not been independently tested.

### Bridge, knife flight and restoration reconciliation (2.0.1)

- [PowerPyx bridge route](https://www.powerpyx.com/gta-6-all-under-the-bridges-locations/): 201 of 202 names reconcile (including the Tish/Tisha spelling); ID 1798 remains North vs South in [Sweat School's source comparison](https://sweatschool.app/gta-6/collectibles/under-the-bridges/). All 202 slots audited, 15 county classifications differ. Guide county counts: Mariana 35, Vice-Dale 67, Leonard 32, Kelly 51, Lummox 17. Existing menu grouping and IDs retained.
- [PowerPyx knife flight route](https://www.powerpyx.com/gta-6-all-knife-flight-locations/) and [GTA Town video index](https://gtatown.com/collectibles/knife-flights): 40/40 named gaps, timestamps added; Aurum/Aurium and Dock of the Bay title differences noted. Video timestamps not independently played.
- [Wyman GPS directory](https://gta6gps.com/map/game/wyman-cars) and [restoration walkthrough](https://gta6ops.com/walkthrough/find-cars-for-wyman/): all 15 component descriptions accounted for; 14 named or location-matched pins, one Emerald Springs Mamba marker not conclusively tied to the prison-area farmhouse. All five Reynolds markers named; linked Ambrosia pin from existing lead ID 4167; not a separate collectible. $7,000 total restoration labor including the Deviant.
- [Moses delivery footage report](https://playtheorymedia.com/gta-6-moses-vehicle-jobs-payouts-condition-bonus/) and [updated recovery guide](https://gta6ops.com/walkthrough/steal-vehicles-for-moses/): all seven requests and Sultan reward audited; payments vary and $500 condition bonuses are separate, with no reliable lost-target respawn established.
- [Push Square illustrated styles](https://www.pushsquare.com/guides/gta-6-magazine-style-locations): five scan sites, six cosmetic identities; added prices, body-part restrictions and purchase menus. This guide is incomplete and does not establish the entire 79-style catalog.

**Reading and challenge reconciliation (2.0.1):** All 27 existing publication titles match the [Warp Pipes illustrated roster](https://warppipes.com/en/gta-6/magazines-books-comics/) and [Raider King walkthrough](https://raiderking.com/gta-vi-all-magazines-books-and-comics-locations/). Alternate copies remain single title credit; nine early copies have chapter cutoffs. All seven [Book Swaps](https://gtatown.com/collectibles/book-swaps) and six [bottled notes](https://gta6bugs.com/easter-eggs/messages-in-bottles-shoeless-keys) match locations; route numbering is not the note number. The sunken boat is not located. All 80 [challenge names and requirements](https://www.powerpyx.com/gta-6-all-challenges-guide/) and 19 [milestones](https://alcasthq.com/gta-6-challenges/) have been compared; 50 trophy, 70 completion, 80 final cheat. [Lucia Pixie Cut](https://www.dexerto.com/wikis/gta-6/hairstyles/pixie-cut/) is an unallocated reported style lead. [Un Extraño Rescate](https://gtatown.com/locations/un-extra-o-rescate-hamlet) is an unassigned reading lead; unique counter credit not established. Rosters are reconciled, not independently game-tested.

### Collection reconciliation — Pass 14 (2.0.1)

- Stick Ups: the [November 26 map-menu report](https://allthings.how/gta-6-stick-up-locations/) describes 33 displayed targets after Girls’ Trip. Thirty-two match existing saved records; the unnumbered Grassrivers Xero cannot be assigned to either branch. Two displayed cards lack security/take figures. The [107-venue directory](https://game-checklists.com/gta6/stick-ups-checklist/) is not a verified 91-target roster. Added reported card positions, ranges, store-specific landmarks and related pickup clues; actual receipts and collection eligibility remain gameplay-dependent.
- Basketball: all 100 GPS records are retained. The [illustrated 100-hoop route](https://game-checklists.com/gta6/basketball-hoops-checklist/) refines 29 existing records, including prison, underpass, rooftop and four-hoop court clusters. Route numbers and individual GPS pins are not interchangeable; cluster matches are explicitly marked as comparisons.
- Meteorites: 28 existing records have named landmark comparisons against the [89-marker WikiGTAVI directory](https://www.wikigtavi.com/map/meteorites). The [117-marker GTABase listing](https://www.gtabase.com/gta-6/map/?feature=meteorite) requires JavaScript for its detailed map. Neither marker count proves a global collectible total. All 83 existing meteorite records and IDs are retained.
- Styles and wildlife: the [illustrated style guide](https://game-checklists.com/gta6/styles-checklist/) refines six magazine records and the Kingpin Bowling watch route. [IGN-derived wildlife location comparison](https://sixsourced.com/q/all-animals-in-gta-6/) supplies more precise mutant search areas and an alternate koi pond. Conflicting clues remain visible; nine special-animal encounter locations are still undocumented.
- Outstanding research: individual card identity Dominant/Beverly Gold; remaining unique flamingos (103 dedicated records plus 48 overlapping provisional leads); missing Jason/Lucia styles and watch identities (50 total style records including provisional/alternate watch leads against 79 expected unlocks); nine Other Animals sites; exact 91-store roster; precise basketball route-to-pin assignments; unmatched meteorite markers; 17 unallocated Standout vehicle names. No new progress IDs were allocated. NFC text-fragment references are guide navigation rather than newly verified map pins.

### Collection reconciliation — Pass 15 (2.0.1)

- [87-marker Stick Ups directory](https://maps.tildrix.dev/en/gta-6/stores-to-stick-up): crosswalk against all 107 candidate records; repeated Grassrivers Xero and Balsero RON names remain branch-ambiguous. Directory numbering is not the in-game menu. Unmatched directory names are Hamlet Convenience Store (#9) and The Lock Box Gift Shoppe (#79).
- [Leonidex basketball route](https://leonidex.app/activities/basketball-hoops/): regional route crosswalk and Key Lento nearby landmarks; individual pin identity remains uncertain unless explicitly matched.
- [Luxury watch directory](https://leonidex.app/collectibles/luxury-watches/): alternate room and model reports, with cross-references to existing IDs rather than additional credit.
- [Open GTA 6 Map](https://fbritoferreira.github.io/gta6/) (fbritoferreira; source map data CC BY 4.0): additional candidate flamingo and helicopter leads, and Vicki card copy.
- Additional flamingo pins: [919088](https://gta6gps.com/?p=pin-919088), [919083](https://gta6gps.com/?p=pin-919083), [919002](https://gta6gps.com/?p=pin-919002), [919085](https://gta6gps.com/?p=pin-919085), [919081](https://gta6gps.com/?p=pin-919081). Additional underwater meteorite: [919075](https://gta6gps.com/?p=pin-919075). These are unassigned search leads, not verified new completion slots.
- [Standout roster comparison](https://allthings.how/gta-6-rare-cars-standout-vehicles-locations/): documented 281 variants (271 base, nine Ultimate Edition, one GTA+); 17 separately named variants added as IDs 5222–5238; the standalone and RM 420 progress manifests both end at 5187, while the newer supplied archive previously ended at 5221. The live full repository tree could not be fetched; verify the new range against any unpublished local edits before merging.
- Four offline Quick Guide topics make candidate routes available without changing saved-progress IDs.

### Collection identity reconciliation — Pass 16 (2.0.1)
- [Nov 27 watch roundup](https://manofmany.com/entertainment/gaming/gta-6-watch-locations-real-world-inspirations) and [25-pin watch map](https://www.wikigtavi.com/map/luxury-watches) distinguish named watch models, copies and conflicting locations; 31 reported map pins do not establish 31 unique models.
- [Pixie Cut](https://www.dexerto.com/wikis/gta-6/hairstyles/pixie-cut/): Washington Beach Y Hotel terrace; [Ambassador Sprunk](https://www.vicecityhustle.com/guides/gta-6-luxury-watches): northern cabin village; [Waning Sands bedroom watch](https://gta6gps.com/?p=pin-918949): model unknown. Search leads remain in the Quick Guide pending authoritative ID allocation.
- [Mariana flamingo pair](https://gta6gps.com/?p=pin-919087): new search lead, not verified independent collection credit; [Flamingo map](https://gta6gps.com/map/game/flamingos), [Meteorite map](https://gta6gps.com/map/game/meteorites), [card map](https://gta6gps.com/map/game/collectible-cards).
- [Stick Ups candidate index](https://gta6school.com/en/stickups/): 25 unverified candidates and approximate normalized area anchors, not a complete or authoritative 91-store roster.
- [WikiGTAVI community map](https://www.wikigtavi.com/map/luxury-watches): underlying map data by GTADB and contributors, CC BY 4.0; alternate model and room references adapted and qualified.
- Shared GPS marker links for Standout Vehicles identify common sites rather than independent variant spawn positions. Preserve existing save IDs, verify the displayed variant and distinguish restored-vehicle collection sites from wrecks.


### Standout roster crosswalk — Pass 16
The [documented 281-name roster](https://allthings.how/gta-6-rare-cars-standout-vehicles-locations/) maps to 278 existing records, including three naming aliases; 21 legacy records are not exact matches to this roster and keep their saved IDs. The three outstanding named vehicles have offline search instructions, without allocating unverified IDs.
- [Ambergris Torlan](https://gtatown.com/garage/vehicles/ambergris-torlan): Waning Sands boathouse, Blinged Up. [GTABase model](https://www.gtabase.com/gta-6/vehicles/ambergris-torlan).
- [Flipside Enduro](https://gtatown.com/garage/vehicles/flipside-enduro): Mount Kalaga shipping container, All-Terrain. [GTADB model](https://gtadb.io/gta-6/vehicles/flipside-enduro).
- [Bret's Rebel](https://www.gtabase.com/gta-6/vehicles/brets-rebel): All-Terrain hunting reward; [GTA Town](https://gtatown.com/garage/vehicles/brets-rebel).

### Collection reconciliation — Pass 17 (2.0.1)
- [Lumberjack](https://www.dexerto.com/wikis/gta-6/hairstyles/lumberjack/), [Rose Buzz Cut](https://www.dexerto.com/wikis/gta-6/hairstyles/rose-buzz-cut/), [Smokey Blue](https://gtatown.com/locations/styling-magazine-smokey-blue-make-up-gtab-003), [Mutton Chops](https://www.dexerto.com/wikis/gta-6/hairstyles/mutton-chops/): offline named style routes and prices; existing Watson Bay motel lead updated, other names remain unallocated. [GTA Town 29-marker style map](https://gtatown.com/collectibles/style-magazines), [Push Square illustrated styles](https://www.pushsquare.com/guides/gta-6-magazine-style-locations), [VicePulse route index](https://vicepulse.org/gta-6/collectibles/completion).
- [Patriot Cat](https://culturedvultures.com/gta-6-where-to-find-the-patriot-cat/) and [Rainbow Poodle](https://paradrew.com/en/gta-6/animals/rainbow-poodle/): two previously undocumented encounter areas; not independently game-tested. Seven Other Animals sites remain undocumented.
- [FindLeonida hoop guide](https://findleonida.com/en/collectibles/basketball-hoops/) and [Heistbook hoop route](https://heistbook.com/map/basketball/): court-level landmarks, ball searches and comparisons; no unsupported individual GPS reassignment.
- [Nov 27 GTA6 Japan](https://gta6-japan.com/en/guides/100-percent-completion-checklist/): Taco Bomb robbery-card report illustrates why 107 candidate stores cannot be assumed to match the 91-target game roster.
- [Card roster comparison](https://gta6encyclopedia.com/en/collectible-cards/americas-next-top-hooker/): Dominant Standard and Beverly Silver separate; ID 959 unchanged. [GTA6GPS flamingos](https://gta6gps.com/map/game/flamingos) and [meteorites](https://gta6gps.com/map/game/meteorites): corrected site clues and coordinate report. No new saved IDs allocated.

### Collection reconciliation — Pass 18 (2.0.1)
- [GTA VI Explorer game-text roster](https://six.mics.dev/completion): Beverly Gold is the best-supported card identity for existing slot 959; older Dominant label and competing pickup sites retained as disputed evidence. Existing checkmarks require verification, not a new slot.
- [Current hoop directory](https://gta6gps.com/map/game/basketball-hoops), [PowerPyx complete hoop route](https://www.powerpyx.com/gta-6-all-basketball-hoop-locations/): exact provider-ID label corrections, county totals, coordinates and regional verification.
- [GTA Town flamingo map and embedded video](https://gtatown.com/collectibles/cocaine-flamingos): 54 mapped of 125 reported; embedded video claims full route but its individual identities were not verified.
- [Style map](https://gtatown.com/collectibles/style-magazines), [Flipside Enduro](https://gtatown.com/garage/vehicles/flipside-enduro), [vehicle comparison](https://gamesdb.gg/gta-6/vehicles/flipside-enduro): clarified existing style lead and missing named vehicle guide. No new progress IDs.
- [GTADB map contributor attribution](https://map.gtadb.org) ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)): adapted map labels and coordinates, not copied map artwork.

### Collection reconciliation — Pass 19 (2.0.1)
- [NotHGM save-file research](https://github.com/NotHGM/gta6-hash-database), [robbery keys](https://github.com/NotHGM/gta6-hash-database/blob/main/data/save/robbery_locations.tsv), [collectible keys](https://github.com/NotHGM/gta6-hash-database/blob/main/data/save/collectibles.tsv): independent game-save key crosswalk for existing stores, 125 flamingo keys in 107 numbered groups, watch and magazine key counts; no app ID assignments from key order. Repository reports MIT licensing for its own research; no implementation copied.
- [GTADB Beverly Gold map and guide](https://gtadb.net/articles/gta-6-americas-next-top-hooker-trading-card-locations/), [TheClick roster](https://www.theclick.gg/gta-6-americas-next-top-hooker-card-locations/): prioritized northern Riquezas Keys search area; old Dominant sources retained as disputed evidence.
- [Style unlock directory](https://gta6gps.com/map/game/style-unlocks), [Tildrix meteorite directory](https://maps.tildrix.dev/en/gta-6/meteorites), [hunting activity guide](https://gta.tech4gamers.com/gta-6/activities/hunting/): more precise style landmarks, provider-count comparison and Bret reward corroboration.
- [Named vehicle maps](https://gta6gps.com/map/game/unique-vehicles): Spiderweb Coquette and Street Art Squalo markers; Gold Rush alternate coordinate comparison.

### Collection identity reconciliation — Pass 20 (2.0.1)
- [Decoded operation keys](https://github.com/NotHGM/gta6-hash-database/blob/main/data/save/gang_operations.tsv) match the 39 existing operations and distinguish five exclusions. [Decoded robbery venue keys](https://github.com/NotHGM/gta6-hash-database/blob/main/data/save/robbery_locations.tsv) cross-reference 35 Smash n Grabs, seven Payday Loans and 22 bank records. Bank job tiers and two same-name vaults remain disputed; no progress ID moves.
- [Leonida Guide illustrated flamingo route](https://leonidaguide.com/guides/gta-6-cocaine-flamingo-locations) adds room and landmark comparisons, not 26 independent new pickups. [GTA6 GPS style map](https://gta6gps.com/map/game/style-unlocks) and [Push Square style guide](https://www.pushsquare.com/guides/gta-6-magazine-style-locations) supply additional scan and salon context.
- [VicePulse Nov 26 watch video index](https://vicepulse.org/t/gta6-luxury-watches-34-locations) and [Man of Many watch map comparison](https://manofmany.com/entertainment/gaming/gta-6-watch-locations-real-world-inspirations): additional watch and card co-pickup landmarks; model, regional and duplicate-credit conflicts remain provisional.

### Collection identity reconciliation — Pass 21 (2.0.1)
- [GTA Culture bank roster](https://gtaculture.com/map/bank-jobs), [GTA6Walk bank tiers](https://www.gta6walk.com/map/bank-locations/), [PS5 Bank Jobs video](https://www.youtube.com/watch?v=NsH4EhW4mNo) and [PC Gamer vault guide](https://www.pcgamer.com/games/grand-theft-auto/gta-6-vault-how-to-open/): retain the five small job classifications and Tequesta vault despite decoded tier discrepancies; distinguish Ocean Beach vaults by numbered area pins and reported take.
- [Expanded magazine map](https://gta6-maps.net/categories/magazines): named style/tattoo pins, alternate map anchors and an unassigned [Cat Eyes makeup](https://gta6-maps.net/?m=styling-magazine-cat-eyes-orange-neon-and-purple) lead; [Lumberjack](https://gta6-maps.net/?m=styling-magazine-lumberjack), [Pixie Cut](https://gta6-maps.net/?m=styling-magazine-pixie-cut), [Smokey Blue](https://gta6-maps.net/?m=styling-magazine-smokey-blue-make-up), [unnamed Jason hair](https://gta6-maps.net/?m=styling-magazine-jason-hair-style). Marker count is not the style unlock count.
- [Flamingo checklist](https://game-checklists.com/gta6/cocaine-flamingos-checklist/): west-shore Key Lento and Permit Keys property comparisons; new descriptions are not automatically separate pickups. [Style checklist](https://game-checklists.com/gta6/styles-checklist/): consistent Novak Laurent watch spelling.

### Pickup and route refinement — Pass 22 (2.0.1)
- [GTA6Ops underwater route](https://gta6ops.com/collectibles/early-treasure-wrecks/): refined offshore islet landmarks; all 33 discovery map pages were already present. Compare [submarine fragment](https://gta6gps.com/?p=pin-919075) and [boat toilet fragment](https://gta6gps.com/?p=pin-918967) independently of wreck discovery credit.
- [Standout checklist](https://game-checklists.com/gta6/standout-vehicles-checklist/), [HotWired vehicle sightings](https://hotwired.gg/), [Flipside Enduro specs](https://gtatown.com/garage/vehicles/flipside-enduro) and [Mount Kalaga area](https://gtatown.com/map?m=mount-kalaga): alternate reported landmarks and missing variant details, not new completion IDs.
- [Bloodless Jugular](https://www.pcgamer.com/games/grand-theft-auto/gta-6-ocelot-bloodless-jugular-location/), [Infernus](https://www.pcgamer.com/games/grand-theft-auto/gta-6-pegassi-infernus-location/) and [Banshee](https://www.pcgamer.com/games/grand-theft-auto/gta-6-bravado-banshee-location/) walkthroughs: refine Randy routes and distinguish the fixed variant from generic spawns.


## Current community map comparison — November 27, 2026

- [GTA6GPS update log](https://gta6gps.com/map/whats-new) reported 115 additions on November 27 at the later check; the earlier fetch reported 47. Counts are mutable provider totals, not unique in-game objects.
- [Meteorites](https://gta6gps.com/map/game/meteorites): 51 listed versus 49 in the historical crosswalk above; the newer directory has not been fully reconciled.
- [Flamingos](https://gta6gps.com/map/game/flamingos): 68 listed, including a tutorial marker and multi-figure sites. Do not equate provider count with 125 in-game pickups. The newer directory has not been fully reconciled.
- [AHOL directory](https://gta6gps.com/map/game/street-art): 28 markers. The three links below were absent from all existing item-level link files before insertion. Only Cone 246 has an explicit artwork number in the directory.

| Existing ID | Map | Disposition |
|---:|---|---|
| 1986 | [919034](https://gta6gps.com/?p=pin-919034) | Explicit Cone 246 identity |
| 1920 | [918974](https://gta6gps.com/?p=pin-918974) | Probable Mattress 72, apartment-stair landmark |
| 2004 | [918872](https://gta6gps.com/?p=pin-918872) | Probable Buckets 274, Atlantic Court stair landmark |

Existing provisional IDs 4235 and 4294 already reference the Xero Rockridge tire and Tequesta barrel pins; they were not reassigned.

## Catalog verification

The supplied archive contained 9,508 distinct item-to-URL associations across 2,877 keys with links, rather than the stale README count of 9,045 across 2,860. The updated counts are 9,641 across 2,877 linked IDs. Counts exclude category fallback rows and deduplicate URLs per base ID across primary and extra files. No progress IDs added. Firmware build, physical NFC and browser text-fragment behavior not tested.


## Bridge directory and current map reconciliation — November 27, 2026

- [WikiGTAVI bridge map](https://www.wikigtavi.com/map/under-the-bridge): 202 names, all exact matches against the supplied app; directory positions are not in-game IDs. Source map data and tiles: GTADB and contributors, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), adapted by WikiGTAVI. Existing GPS pins and PowerPyx route links retained. The new NFC links use browser text fragments to navigate to the named directory row; click the row to focus the map. Direct client-side map-card anchors are not exposed in retrieved HTML; text-fragment behavior not tested on hardware.
- Balsero Overpass North (ID 1798) matches the WikiGTAVI name at directory #035. The earlier PowerPyx North/South discrepancy remains documented; do not rename or allocate a second progress entry.
- 21 directory county labels differ from the saved checklist grouping; existing menu grouping remains authoritative for this app.
- [GTA6GPS November 27 update](https://gta6gps.com/map/whats-new): reports 115 additions, including 28 cards, 12 meteorites, 10 flamingos, nine AHOL, eight safes, seven weapons and six vehicles. [Flamingo directory](https://gta6gps.com/map/game/flamingos) has 68 markers including tutorial; [meteorite directory](https://gta6gps.com/map/game/meteorites) has 51. GTABase [flamingo map](https://www.gtabase.com/gta-6/map/?feature=cocaine-flamingos) reports 116 markers on open (search snapshot 58); [meteorites](https://www.gtabase.com/gta-6/map/?feature=meteorite) reports 117. JS-dependent individual map data unavailable; marker counts are not unique pickup counts. The new map snapshots do not establish additional credit slots.
- [Randy screenshots](https://gta6gps.com/map/game/randys-wish-list) report 14 scans in one playthrough; the page says 13 additional cars beyond the showroom. Scan sale values are not fixed mission payouts. Devil’s Rope is not assumed identical to Hellfire. [Underwater map](https://gta6gps.com/map/game/underwater-discoveries) cautions of a submarine marker offset; the unnamed X -2992 Y -6299 marker, flour crate and unnamed wheelhouse wreck are not assigned as separate discoveries.
- No new progress IDs allocated. Full live repository tree was not retrieved; supplied full app is baseline. No firmware build or hardware NFC/navigation verification performed.

### Bridge directory crosswalk

| Saved ID | Bridge | Checklist county | Directory row | Directory county |
|---:|---|---|---:|---|
| 536 | Muspachee River West | Kelly | 088 | Kelly |
| 537 | North Frogswater Railroad | Kelly | 098 | Kelly |
| 538 | North Gellhorn Overpass | Kelly | 099 | Kelly |
| 539 | North Kelly County Overpass East | Kelly | 100 | Kelly |
| 540 | North Kelly County Overpass West | Kelly | 089 | Kelly |
| 541 | North Leonard County Overpass North | Kelly | 101 | Kelly |
| 542 | Providence Canyon Railroad | Kelly | 090 | Kelly |
| 543 | Raceway Overpass Central | Kelly | 102 | Kelly |
| 544 | Raceway Overpass East | Kelly | 075 | Kelly |
| 545 | Raceway Overpass North | Kelly | 103 | Kelly |
| 546 | Raceway Overpass South | Kelly | 071 | Kelly |
| 547 | Raceway Paddock Bridge | Kelly | 068 | Kelly |
| 548 | Raceway Parking | Kelly | 076 | Kelly |
| 549 | Raceway Stands | Kelly | 077 | Kelly |
| 550 | Saputka River | Kelly | 064 | Kelly |
| 551 | Saputka River East | Kelly | 104 | Kelly |
| 576 | Saputka River Mouth | Kelly | 081 | Kelly |
| 577 | Saputka River Railroad | Kelly | 105 | Kelly |
| 578 | Saputka River Railroad East | Kelly | 091 | Kelly |
| 579 | Saputka River Railroad North | Kelly | 065 | Kelly |
| 580 | Saputka River Railroad West | Kelly | 066 | Kelly |
| 581 | Saputka River West | Kelly | 069 | Kelly |
| 582 | South Kelly County Overpass | Kelly | 092 | Kelly |
| 583 | Xero Billboard | Kelly | 072 | Kelly |
| 584 | Ambrosia East Railroad South | Leonard | 120 | Leonard |
| 585 | Atlantic Causeway | Leonard | 033 | Vice-Dale |
| 586 | Belville Canal East | Leonard | 121 | Leonard |
| 587 | Belville East Overpass | Leonard | 030 | Vice-Dale |
| 588 | Belville East Railroad | Leonard | 116 | Leonard |
| 589 | Belville North Railroad | Leonard | 117 | Leonard |
| 590 | Belville Town Overpass | Leonard | 118 | Leonard |
| 591 | Caledonia Boulevard | Leonard | 123 | Leonard |
| 616 | Catalan Boulevard | Leonard | 014 | Vice-Dale |
| 617 | County Route 62 | Leonard | 115 | Leonard |
| 618 | Evergreen Mall Bridge | Leonard | 119 | Leonard |
| 619 | Flamingo Parkway North | Leonard | 124 | Leonard |
| 620 | Kalaga River Mouth | Leonard | 133 | Leonard |
| 621 | Kalaga River Railroad | Leonard | 134 | Leonard |
| 622 | Leith River Central | Leonard | 110 | Leonard |
| 623 | Leith River North | Leonard | 135 | Leonard |
| 624 | Leith River South | Leonard | 111 | Leonard |
| 625 | North Leonard County Overpass | Leonard | 141 | Leonard |
| 626 | North Leonard County Railway | Leonard | 142 | Leonard |
| 627 | Richard Barebone Overpass East | Leonard | 127 | Leonard |
| 628 | Richard Barebone Overpass West | Leonard | 143 | Leonard |
| 629 | S-17 Canal Drawbridge Central | Leonard | 108 | Leonard |
| 630 | S-17 Canal Drawbridge North | Leonard | 128 | Leonard |
| 631 | South Leonard County Railroad North | Leonard | 144 | Leonard |
| 662 | South Leonard County Railroad South | Leonard | 130 | Leonard |
| 663 | Tybee Channel Central | Leonard | 113 | Leonard |
| 664 | Tybee Channel Mouth East | Leonard | 028 | Vice-Dale |
| 665 | Tybee Channel North | Leonard | 145 | Leonard |
| 666 | Tybee Channel Railroad North | Leonard | 131 | Leonard |
| 667 | Tybee Channel Railroad South | Leonard | 146 | Leonard |
| 668 | Tybee Channel South | Leonard | 147 | Leonard |
| 669 | Waning Sands Central | Leonard | 112 | Leonard |
| 670 | Waning Sands Overpass | Leonard | 148 | Leonard |
| 671 | Waning Sands Railroad | Leonard | 132 | Leonard |
| 696 | West Mall Drive | Leonard | 149 | Leonard |
| 697 | East Lummox County Overpass | Lummox | 186 | Lummox |
| 698 | Interstate 297 Overpass | Lummox | 197 | Lummox |
| 699 | Kalaga Reservoir | Lummox | 187 | Lummox |
| 700 | Kalaga River South | Lummox | 198 | Lummox |
| 701 | Macalister Gold Mine | Lummox | 199 | Lummox |
| 702 | Macalister River Central | Lummox | 188 | Lummox |
| 703 | Macalister River North | Lummox | 189 | Lummox |
| 704 | Millport Overpass | Lummox | 190 | Lummox |
| 705 | North Kalaga Bridge | Lummox | 191 | Lummox |
| 706 | South Kalaga Overpass | Lummox | 200 | Lummox |
| 707 | Tallaloko River | Lummox | 201 | Lummox |
| 708 | West Kalaga Overpass North | Lummox | 192 | Lummox |
| 709 | West Kalaga Overpass South | Lummox | 193 | Lummox |
| 710 | West Kalaga Overpass West | Lummox | 202 | Lummox |
| 711 | West Moreau Overpass | Lummox | 194 | Lummox |
| 736 | West Moreau Railroad North | Lummox | 195 | Lummox |
| 737 | West Moreau Railroad South | Lummox | 196 | Lummox |
| 1794 | Ajax Gym / Lawton Theater | Vice-Dale | 015 | Vice-Dale |
| 1795 | Atlantic Avenue | Vice-Dale | 029 | Vice-Dale |
| 1796 | Balsero Overpass Central | Vice-Dale | 034 | Vice-Dale |
| 1797 | Balsero Overpass East | Vice-Dale | 106 | Leonard |
| 1798 | Balsero Overpass North | Vice-Dale | 035 | Vice-Dale |
| 1799 | Bluegrass Railroad Bridge | Vice-Dale | 031 | Vice-Dale |
| 1800 | Bonita Court Footbridge | Vice-Dale | 017 | Vice-Dale |
| 1801 | Bright Maw Pass | Vice-Dale | 038 | Vice-Dale |
| 1802 | Cargo Road | Vice-Dale | 039 | Vice-Dale |
| 1803 | Casanova Island Bridge | Vice-Dale | 024 | Vice-Dale |
| 1804 | Catalan Key East | Vice-Dale | 040 | Vice-Dale |
| 1805 | Catalan Key West | Vice-Dale | 001 | Vice-Dale |
| 1806 | Del Rio Boulevard | Vice-Dale | 109 | Leonard |
| 1807 | Delamore Bridge | Vice-Dale | 041 | Vice-Dale |
| 1808 | Downtown Southeast | Vice-Dale | 011 | Vice-Dale |
| 1809 | Downtown Southwest | Vice-Dale | 012 | Vice-Dale |
| 1810 | Emory Avenue | Vice-Dale | 032 | Vice-Dale |
| 1811 | Flamingo Parkway South | Vice-Dale | 016 | Vice-Dale |
| 1812 | Fleeca Field Stadium | Vice-Dale | 006 | Vice-Dale |
| 1813 | Fuzzard Drain Canal | Vice-Dale | 055 | Vice-Dale |
| 1814 | Fuzzard Drain Canal Railroad East | Vice-Dale | 042 | Vice-Dale |
| 1815 | Gloriana Key North | Vice-Dale | 043 | Vice-Dale |
| 1816 | Gloriana Key West | Vice-Dale | 044 | Vice-Dale |
| 1817 | Hamlet Overpass | Vice-Dale | 027 | Vice-Dale |
| 1818 | Leonida Auto World | Vice-Dale | 045 | Vice-Dale |
| 1819 | Leonida Canal Southeast | Vice-Dale | 138 | Leonard |
| 1820 | Leonida Canal Southwest | Vice-Dale | 126 | Leonard |
| 1821 | Leonida Power and Light | Vice-Dale | 140 | Leonard |
| 1822 | Macalister Causeway | Vice-Dale | 046 | Vice-Dale |
| 1823 | Mariposa Avenue | Vice-Dale | 021 | Vice-Dale |
| 1824 | Oleander Boulevard | Vice-Dale | 020 | Vice-Dale |
| 1825 | Oleander Bridge | Vice-Dale | 018 | Vice-Dale |
| 1826 | Omega Parkway | Vice-Dale | 056 | Vice-Dale |
| 1827 | Port VC Bridge | Vice-Dale | 002 | Vice-Dale |
| 1828 | RON Gas - Balsero | Vice-Dale | 107 | Leonard |
| 1829 | Rivo Bridge | Vice-Dale | 025 | Vice-Dale |
| 1830 | S-17 Canal Drawbridge South | Vice-Dale | 129 | Leonard |
| 1831 | S-17 Canal Swing Bridge | Vice-Dale | 057 | Vice-Dale |
| 1832 | Salton Overpass | Vice-Dale | 047 | Vice-Dale |
| 1833 | South Vice-Dale County Overpass | Vice-Dale | 048 | Vice-Dale |
| 1834 | Southside West | Vice-Dale | 010 | Vice-Dale |
| 1835 | Starfish Island | Vice-Dale | 058 | Vice-Dale |
| 1836 | Tequesta Bridge | Vice-Dale | 013 | Vice-Dale |
| 1837 | Tidal Avenue | Vice-Dale | 050 | Vice-Dale |
| 1838 | Tish-Wocka Flea Market West | Vice-Dale | 051 | Vice-Dale |
| 1839 | Tisha-Wocka Flea Market Bridge | Vice-Dale | 052 | Vice-Dale |
| 1840 | Tisha-Wocka Flea Market Central | Vice-Dale | 003 | Vice-Dale |
| 1841 | Tisha-Wocka Flea Market East | Vice-Dale | 004 | Vice-Dale |
| 1842 | Vice River North | Vice-Dale | 007 | Vice-Dale |
| 1843 | Vice River South | Vice-Dale | 008 | Vice-Dale |
| 1844 | Vineyard Drive East | Vice-Dale | 022 | Vice-Dale |
| 1845 | Vineyard Drive West | Vice-Dale | 019 | Vice-Dale |
| 1846 | Washington Beach Footbridge | Vice-Dale | 023 | Vice-Dale |
| 1847 | Washington Beach West | Vice-Dale | 059 | Vice-Dale |
| 1848 | Waxman Island East | Vice-Dale | 005 | Vice-Dale |
| 1849 | West Royale Street | Vice-Dale | 009 | Vice-Dale |
| 1850 | West Vice-Dale County North | Vice-Dale | 060 | Vice-Dale |
| 1851 | West Vice-Dale County Northeast | Vice-Dale | 053 | Vice-Dale |
| 1852 | West Vice-Dale County South | Vice-Dale | 054 | Vice-Dale |
| 1853 | Atlee River | Mariana | 164 | Mariana |
| 1854 | Bluegrass North | Mariana | 165 | Mariana |
| 1855 | Bluegrass South | Mariana | 037 | Vice-Dale |
| 1856 | Bobcat Key Central | Mariana | 166 | Mariana |
| 1857 | Bobcat Key North | Mariana | 167 | Mariana |
| 1858 | Bobcat Key South | Mariana | 150 | Mariana |
| 1859 | Breakwater Quarry | Mariana | 168 | Mariana |
| 1860 | Capri Island | Mariana | 154 | Mariana |
| 1861 | Caprice City Canal | Mariana | 161 | Mariana |
| 1862 | Catalan Key South | Mariana | 026 | Vice-Dale |
| 1863 | East Big Pine | Mariana | 162 | Mariana |
| 1864 | East Watson Bay | Mariana | 163 | Mariana |
| 1865 | Emerald Bridge | Mariana | 155 | Mariana |
| 1866 | Fuzzard Drain Canal Railroad West | Mariana | 181 | Mariana |
| 1867 | Gavin's Creek East | Mariana | 151 | Mariana |
| 1868 | Gavin's Creek West | Mariana | 152 | Mariana |
| 1869 | Goliath Global Quarry | Mariana | 169 | Mariana |
| 1870 | Isla Maldia | Mariana | 170 | Mariana |
| 1871 | Keylime Causeway | Mariana | 171 | Mariana |
| 1872 | Lento Causeway | Mariana | 158 | Mariana |
| 1873 | Nehrling River East | Mariana | 182 | Mariana |
| 1874 | Nehrling River Railroad | Mariana | 156 | Mariana |
| 1875 | Nehrling River West | Mariana | 172 | Mariana |
| 1876 | North Isla Maldia | Mariana | 173 | Mariana |
| 1877 | North Key Lento | Mariana | 157 | Mariana |
| 1878 | North Mariana County Overpass | Mariana | 183 | Mariana |
| 1879 | North Mariana County Railroad Southeast | Mariana | 174 | Mariana |
| 1880 | North Mariana County Railroad Southwest | Mariana | 184 | Mariana |
| 1881 | North Mariana County Railroad West | Mariana | 175 | Mariana |
| 1882 | North Watson Bay | Mariana | 176 | Mariana |
| 1883 | Old Fort Road Bridge | Mariana | 159 | Mariana |
| 1884 | Pelican River | Mariana | 160 | Mariana |
| 1885 | Permit Causeway | Mariana | 185 | Mariana |
| 1886 | SND Station Footbridge | Mariana | 179 | Mariana |
| 1887 | Saltrock Bridge | Mariana | 177 | Mariana |
| 1888 | Seabell Avenue | Mariana | 178 | Mariana |
| 1889 | South Isla Maldia | Mariana | 180 | Mariana |
| 1890 | Terrapin Road | Mariana | 049 | Vice-Dale |
| 1891 | Watson Bay | Mariana | 153 | Mariana |
| 1892 | Allied Crystal Pipeline | Kelly | 078 | Kelly |
| 1893 | Ambrosia East Railroad North | Kelly | 079 | Kelly |
| 1894 | Balsero Overpass West | Kelly | 036 | Vice-Dale |
| 1895 | Belville Canal North | Kelly | 080 | Kelly |
| 1896 | Belville Canal Railroad | Kelly | 114 | Leonard |
| 1897 | Belville Canal South | Kelly | 122 | Leonard |
| 1898 | Buckskin Swamp Channels | Kelly | 084 | Kelly |
| 1899 | Buckskin Swamp Southeast | Kelly | 083 | Kelly |
| 1900 | Buckskin Swamp Southwest | Kelly | 085 | Kelly |
| 1901 | Capri Bay Railroad | Kelly | 082 | Kelly |
| 1902 | Chepalle Billboard | Kelly | 070 | Kelly |
| 1903 | Draper Island Bridge | Kelly | 063 | Kelly |
| 1904 | Draper Island East | Kelly | 061 | Kelly |
| 1905 | Draper Island South | Kelly | 062 | Kelly |
| 1906 | Gellhorn International Raceway | Kelly | 073 | Kelly |
| 1907 | Gellhorn Rally X | Kelly | 074 | Kelly |
| 1908 | Gowing Railroad Bridge | Kelly | 067 | Kelly |
| 1909 | Graffiti Bridge | Kelly | 093 | Kelly |
| 1910 | Kalaga River | Kelly | 125 | Leonard |
| 1911 | Kelly River North | Kelly | 086 | Kelly |
| 1912 | Kelly River Railroad East | Kelly | 094 | Kelly |
| 1913 | Kelly River Railroad West | Kelly | 095 | Kelly |
| 1914 | Kelly River South | Kelly | 096 | Kelly |
| 1915 | Leonida Canal | Kelly | 139 | Leonard |
| 1916 | Leonida Canal North | Kelly | 097 | Kelly |
| 1917 | Leonida Canal Railroad | Kelly | 136 | Leonard |
| 1918 | Leonida Canal South | Kelly | 137 | Leonard |
| 1919 | Muspachee River East | Kelly | 087 | Kelly |


## Collectible card directory cross-reference — November 27, 2026

Source: https://www.wikigtavi.com/map/collectible-cards (552 reported markers; directory numbers are not collectible IDs or permanent pin IDs). Existing 480 card records remain authoritative for progress. Directory fragment links are text-navigation hints; browser behavior and in-game pickups were not tested. Existing notes, pickup links and source conflicts were preserved. Entries with ambiguous variant or conflicting identity were held back. This is a community location report, not independent gameplay confirmation.

Applied 290 distinct card updates and 293 additional item-to-URL associations. The directory may move or renumber entries; use the name, grade, area and displayed number together.

| Progress ID | Directory row | Card | Reported area / lead |
|---:|---:|---|---|
| 639 | 001 | Anne Florence (Dusty Pink) | Vice City |
| 564 | 003 | Dylan Ezequiel Mack Jr. (Bronze) | Vice City; Sahara Arena hoop sculpture base |
| 1129 | 004 | iFred (Blue) | Vice City |
| 1131 | 005 | iFred (Purple) | Vice City |
| 694 | 006 | Ricardo Zamudio | Vice City; market desk by radio |
| 1101 | 007 | Serena (Gold) | Vice City |
| 1081 | 008 | Louise (Gold) | Balsero |
| 1045 | 010 | Zaria "Ri Ri" Luckett (Bronze) | Balsero |
| 1049 | 013 | Vanessa (Gold) | Bayside |
| 762 | 016 | B'ryan Barnett (Bronze) | Crosstown |
| 1125 | 018 | Diddler (Purple) | Crosstown |
| 1085 | 019 | Meghan (Bronze) | Crosstown |
| 1182 | 022 | The Educated Woman (Blue) | Crosstown |
| 641 | 023 | Anne Florence (Teal) | Downtown; Zenith changing room bench |
| 681 | 025 | Christian Freeman (Deep Red) | Downtown |
| 998 | 027 | Crystal | Downtown |
| 650 | 028 | Emma Croydon (Gold) | Downtown |
| 676 | 029 | Juan Carlos Garcia | Downtown |
| 1216 | 031 | MR.I (Orange) | Downtown |
| 600 | 033 | Ali Zeidan | La Perle; wall inside house |
| 1113 | 037 | Captain Krueks (Blue) | La Perle; rooftop, northeast wall |
| 1119 | 038 | Captain Krueks (Purple) | La Perle |
| 1038 | 039 | Christel (Deep Red) | La Perle |
| 1004 | 040 | Daisy | La Perle |
| 1088 | 045 | Georgia (Pink) | La Perle |
| 922 | 047 | L.Heavy | La Perle; portable blue toilet |
| 1003 | 049 | Lucky | La Perle |
| 1195 | 050 | Ratface (Bronze) | La Perle; abandoned shed |
| 1147 | 052 | Wokester (Purple) | La Perle; middle garage shelf |
| 516 | 053 | Charlie Spears | Little Cuba; kitchen fridge in blue house |
| 840 | 054 | Chibuike Bello (Silver) | Little Cuba |
| 1080 | 055 | Clarissa (Bronze) | Little Cuba |
| 846 | 057 | Jakob Markic (Silver) | Little Cuba |
| 1001 | 059 | Kandi | Little Cuba |
| 726 | 060 | Lamont Berry | Little Cuba |
| 714 | 062 | Remy Herbert (Silver) | Little Cuba; upstairs motel dresser |
| 1185 | 063 | They (Blue) | Little Cuba |
| 757 | 064 | Anthony Poke II (Navy Blue) | Peacock Bay |
| 792 | 065 | Aoi Watanabe | Peacock Bay; upper cabana |
| 1033 | 067 | Jemila (Pink) | Peacock Bay |
| 1076 | 068 | Julia (Silver) | Peacock Bay |
| 654 | 069 | Leon Correo (Silver) | Peacock Bay |
| 571 | 070 | Nicky McVee (Bronze) | Peacock Bay; Ortega Rooms rear roof, below folding chair |
| 1222 | 071 | Rightwing (Silver) | Peacock Bay |
| 1187 | 072 | They (White) | Peacock Bay |
| 763 | 073 | B'ryan Barnett (Gold) | Rockridge |
| 802 | 074 | Carlos Larios (Gold) | Rockridge; rooftop next to chair |
| 608 | 075 | Jacob Schneeman | Rockridge |
| 1048 | 076 | Jemila (Deep Red) | Rockridge |
| 1084 | 078 | Lenora (Pink) | Rockridge |
| 851 | 079 | Oluwa Mohammed | Rockridge |
| 1039 | 084 | Christel (Pink) | Salton |
| 995 | 085 | Cyrus | Salton |
| 723 | 086 | Demario Richardson (Bronze) | Salton |
| 1194 | 087 | Femi-Nemesis (Silver) | Salton |
| 806 | 088 | Jonah Clemmons (Deep Red) | Salton |
| 1034 | 089 | Kadisha (Pink) | Salton |
| 1079 | 090 | Louise (Bronze) | Salton |
| 884 | 091 | Maximus Goldbart (Deep Red) | Salton |
| 1221 | 092 | Rightwing (Gold) | Salton |
| 1138 | 093 | Swallow (Blue) | Salton |
| 1139 | 094 | Swallow (Maroon) | Salton |
| 772 | 095 | Tayson Briggs | Salton |
| 855 | 096 | Terrance Ericks (Gold) | Salton |
| 999 | 097 | Tracy | Salton |
| 1037 | 098 | Vanessa (Silver) | Salton |
| 1121 | 100 | Death of Swallow (Maroon) | Southside; enter house, main room |
| 768 | 101 | James Bowery (Deep Red) | Southside |
| 807 | 102 | Jonah Clemmons (Navy Blue) | Southside |
| 850 | 103 | Nikkander Orlov (Yellow) | Southside |
| 992 | 106 | Vicki | Southside |
| 1132 | 107 | Illuminaughty (Maroon) | Stockyard |
| 1183 | 108 | The Educated Woman (Red) | Stockyard; ladder in right-side alley |
| 722 | 110 | Asher Rodriguez | Tequesta |
| 642 | 111 | Badge (Bronze) | Tequesta |
| 1198 | 112 | Capsule (Light Blue) | Tequesta; chess table between buildings |
| 969 | 113 | Diego | Tequesta |
| 845 | 114 | Jakob Markic (Purple) | Tequesta |
| 1036 | 115 | Kelly (Purple) | Tequesta |
| 1078 | 116 | Lenora (Purple) | Tequesta |
| 887 | 117 | Randolph Topolski (Gold) | Tequesta |
| 809 | 118 | Samuel Buono (Deep Red) | Tequesta |
| 872 | 119 | Sione Apa (Deep Red) | Tequesta |
| 514 | 123 | Ulysses Whitlock (Silver) | Tequesta; Penny Haus roof, under chair by spiral stairs |
| 658 | 129 | Renata Vasquez (Dusty Pink) | Vice Decor District; roof by soccer goal |
| 1162 | 131 | Great Uncle Sam (Red) | Vice Beach |
| 691 | 133 | Mario Rugama (Deep Red) | Vice Beach |
| 656 | 134 | Oskar Wolff (Silver) | Vice Beach |
| 733 | 135 | Rion Yapa (Navy Blue) | Vice Beach |
| 638 | 136 | Ian Harris (Gold) | Leaf Links; garage |
| 728 | 137 | Lev Volkov (Gold) | Leaf Links; basketball court by chair |
| 721 | 138 | Alexander Avain (Bright Orange) | Ocean Beach |
| 795 | 141 | Carlos Larios (Bronze) | Ocean Beach |
| 1042 | 142 | Christel (Purple) | Ocean Beach |
| 766 | 143 | Christian Yee (Navy Blue) | Ocean Beach |
| 841 | 144 | Damarion Carter (Purple) | Ocean Beach |
| 724 | 145 | Demario Richardson (Silver) | Ocean Beach |
| 524 | 147 | Elias Delgado (Pink) | Ocean Beach; outside yellow condo near sheltered couch |
| 770 | 151 | James Bowery (Silver) | Ocean Beach; stairs, by glass door |
| 1047 | 152 | Jemila (Purple) | Ocean Beach |
| 1082 | 153 | Julia (Gold) | Ocean Beach |
| 690 | 158 | Lalo Velasco (Silver) | Ocean Beach |
| 997 | 159 | Lance | Ocean Beach |
| 1218 | 162 | Ratface (Gold) | Ocean Beach |
| 890 | 163 | Rider Butler (Gold) | Ocean Beach |
| 1136 | 164 | Silver Age Betrayal (Blue) | Ocean Beach |
| 842 | 165 | Damarion Carter (Silver) | Washington Beach |
| 881 | 166 | Dravy Mease (Silver) | Washington Beach |
| 565 | 167 | Dylan Ezequiel Mack Jr. (Gold) | Washington Beach; Amphitrite roof, book near electrical box |
| 573 | 168 | Otis Adams (Orange) | Washington Beach; pink apartment second-floor balcony railing |
| 812 | 169 | Si-Woo Choo | Washington Beach |
| 522 | 172 | Bill Norton | Hamlet |
| 915 | 173 | Chico Bonez | Hamlet; wrestling ring seating |
| 685 | 177 | Duke King (Navy Blue) | Hamlet; Pollo Diablo roof AC unit |
| 1212 | 178 | Funny Bones (Pink) | Hamlet; shop bathroom floor |
| 1007 | 182 | Nicole | Hamlet |
| 1219 | 184 | Ratface (Silver) | Hamlet; roof between salon and tattoo shop |
| 962 | 187 | Angel (Gold) | Rialto Islands |
| 598 | 188 | Anthony Ross (Dusty Pink) | Rialto Islands; garage behind cars |
| 1106 | 190 | Jesina (Gold) | Rialto Islands |
| 615 | 191 | John Morgan (Dusty Pink) | Rialto Islands |
| 597 | 192 | John Morgan (Green) | Rialto Islands |
| 1123 | 197 | Diddler (Blue) | Gloriana Key |
| 916 | 198 | Judas Sterling | Gloriana Key; stadium upper walkway ladder, hammer and gnomes |
| 994 | 200 | Harley | Bluegrass; funeral home roof |
| 886 | 201 | Randolph Topolski (Bronze) | Bluegrass |
| 659 | 202 | Renata Vasquez (Silver) | Bluegrass |
| 596 | 204 | Dominic Brizzolato (Gold) | Catalan Key |
| 844 | 205 | Jackson Belton | Catalan Key; rooftop |
| 801 | 207 | Anthony Herndon (Silver) | Vice City International Airport |
| 575 | 208 | Otis Adams (Teal) | Vice City International Airport; terminal wall chair |
| 758 | 211 | Anthony Poke II (Silver) | Vice-Dale County; red-orange lifeguard hut |
| 643 | 212 | Badge (Dusty Pink) | Vice-Dale County |
| 960 | 213 | Beverly (Silver) | Vice-Dale County |
| 965 | 214 | Boris (Bronze) | Vice-Dale County |
| 1157 | 219 | Flamer (Blue) | Vice-Dale County |
| 1211 | 220 | Funny Bones (Light Blue) | Vice-Dale County |
| 614 | 224 | Manniken Stills | Vice-Dale County |
| 993 | 225 | Mario | Vice-Dale County |
| 657 | 227 | Oskar Wolff (Teal) | Vice-Dale County |
| 889 | 228 | Rider Butler (Bronze) | Vice-Dale County |
| 1181 | 229 | Right Wing's Truck (White) | Vice-Dale County |
| 1186 | 231 | They (Red) | Vice-Dale County |
| 837 | 268 | Santiago Lopez | Key Lento; trailer bedside table |
| 975 | 269 | Skyla | Key Lento; rooftop yellow container |
| 661 | 270 | Sue Prettyman | Key Lento; clinic roof lockbox |
| 1006 | 272 | Thelma | Key Lento |
| 1006 | 273 | Thelma | Key Lento; rear yellow container (alternate) |
| 894 | 274 | Tyson Brooks | Key Lento; tower top near sniper rifle |
| 793 | 275 | Victor Maravilla | Key Lento; terrace yellow container |
| 1083 | 277 | Amie (Purple) | Capri |
| 1063 | 279 | Brianna Blue (Purple) | Capri |
| 767 | 282 | Christian Yee (Silver) | Capri |
| 1103 | 283 | Clarissa (Silver) | Capri |
| 796 | 287 | Franklin Turner (Gold) | Capri; upstairs table below flower picture |
| 567 | 289 | Kyle Lewicki (Orange) | Capri; rear corner table between This Grace and Antheia |
| 674 | 290 | Lalo Velasco (Gold) | Capri |
| 637 | 291 | Leon Correo (Gold) | Capri |
| 655 | 293 | Oskar Wolff (Dusty Pink) | Capri |
| 1171 | 294 | President Blunt (White) | Capri |
| 1043 | 295 | Pricilla Pace (Gold) | Capri |
| 1141 | 296 | The Ratster (Blue) | Capri; LTD Food Mart staff area, microwave |
| 660 | 298 | Renata Vasquez (Teal) | Capri |
| 673 | 299 | Seo-Jun Kim | Capri; worktop at back right of partly open garage |
| 534 | 301 | Ulysses Whitlock (Bronze) | Capri |
| 1226 | 303 | Vaccerine (Orange) | Capri |
| 1008 | 305 | Chip | Watson Bay |
| 682 | 306 | Christian Freeman (Navy Blue) | Watson Bay |
| 517 | 308 | Elias Delgado (Silver) | Watson Bay |
| 798 | 311 | Jonah Clemmons (Silver) | Watson Bay |
| 529 | 312 | Julian Cruz (Silver) | Watson Bay; upper-left apartment balcony behind shops |
| 569 | 314 | Leroy Rook (Bronze) | Watson Bay; second-floor office safe |
| 832 | 315 | Marquise Bernard | Watson Bay; second-floor box |
| 532 | 316 | Mateo Caballero (Gold) | Watson Bay; water tower bird nest |
| 1177 | 318 | Right Wing vs Left Wing (Blue) | Watson Bay |
| 810 | 319 | Samuel Buono (Navy Blue) | Watson Bay |
| 774 | 320 | Thien Trinh (Gold) | Watson Bay; Bitehouse north roof tower top |
| 735 | 321 | Wenyen Deng | Watson Bay |
| 1146 | 322 | Wokester (Maroon) | Watson Bay |
| 963 | 332 | Angel (Silver) | Mariana County |
| 764 | 334 | B'ryan Barnett (Silver) | Mariana County |
| 966 | 336 | Boris (Gold) | Mariana County |
| 1041 | 337 | Brianna Blue (Deep Red) | Mariana County |
| 918 | 339 | Cherry O'Glade | Mariana County; disused railway car |
| 1077 | 341 | Clarissa (Gold) | Mariana County |
| 1202 | 343 | Diagnosis (Orange) | Mariana County |
| 1124 | 344 | Diddler (Maroon) | Mariana County |
| 1128 | 345 | Disastrous Duo (Purple) | Mariana County |
| 604 | 346 | Dominic Brizzolato (Silver) | Mariana County |
| 686 | 348 | Duke King (Silver) | Mariana County |
| 1032 | 352 | Jada Watts (Silver) | Mariana County |
| 1075 | 353 | Jesenia (Silver) | Mariana County |
| 1035 | 354 | Kadisha (Deep Red) | Mariana County |
| 1064 | 357 | Monali$a (Gold) | Mariana County |
| 833 | 358 | Nikkander Orlov (Silver) | Mariana County; rear garage shelf |
| 1067 | 360 | Pricilla Pace (Silver) | Mariana County |
| 973 | 363 | Sapphire (Gold) | Mariana County; tower, use vehicle to reach damaged ladder |
| 1117 | 365 | Silver Age Betrayal (Purple) | Mariana County; garage |
| 814 | 366 | Terrence Jackson (Navy Blue) | Mariana County; railway station |
| 917 | 368 | Axel Hughes | Port Gellhorn |
| 632 | 369 | Ayokunumi Kasimu | Port Gellhorn; upper-right stands by bag |
| 558 | 370 | Beck R. Heffer (Orange) | Port Gellhorn; staff noticeboard behind alarm door |
| 876 | 371 | Bingo Johnson | Port Gellhorn; kitchen fridge |
| 1102 | 372 | Chrissie (Pink) | Port Gellhorn |
| 1055 | 383 | Jada Watts (Bronze) | Port Gellhorn |
| 1005 | 384 | Jason | Port Gellhorn |
| 527 | 387 | Jude Flores | Port Gellhorn |
| 1092 | 388 | Julia (Bronze) | Port Gellhorn |
| 528 | 390 | Julian Cruz (Bronze) | Port Gellhorn |
| 1062 | 392 | Kelly (Deep Red) | Port Gellhorn |
| 1061 | 394 | Lexi Campbell (Gold) | Port Gellhorn |
| 515 | 400 | Sammy Woodsworth | Port Gellhorn; shelf in breakable garage |
| 1054 | 405 | Zaria "Ri Ri" Luckett (Silver) | Port Gellhorn |
| 879 | 406 | Benjamin Quintana | Ambrosia |
| 836 | 408 | Carl Camp | Ambrosia |
| 606 | 410 | Georgie Macklerath (Gold) | Ambrosia; garage wall |
| 1166 | 412 | Immigrintasma (Blue) | Ambrosia; tower roof |
| 612 | 413 | Maleek Rivers (Bronze) | Ambrosia; trophy room shelf |
| 1215 | 419 | MR.I (Light Blue) | Buckskin |
| 1087 | 420 | Amie (Deep Red) | Kelly County |
| 679 | 426 | Blake Balls (Silver) | Kelly County; bedroom in blue house with Buddy Krever ads |
| 914 | 427 | Blood Smith | Kelly County; red-tarp treehouse floor near magazines |
| 1104 | 428 | Braelynn (Deep Red) | Kelly County |
| 1090 | 429 | Braelynn (Pink) | Kelly County |
| 1094 | 434 | Chrissie (Purple) | Kelly County |
| 957 | 439 | Drake (Bronze) | Kelly County; bathroom |
| 1052 | 444 | Jada Watts (Gold) | Kelly County |
| 1053 | 445 | Kadisha (Purple) | Kelly County |
| 1105 | 448 | Lavinia (Deep Red) | Kelly County |
| 1046 | 449 | Lexi Campbell (Silver) | Kelly County |
| 1050 | 450 | Malena (Purple) | Kelly County |
| 531 | 451 | Mateo Caballero (Bronze) | Kelly County; beside baseball bat |
| 1086 | 452 | Meghan (Gold) | Kelly County |
| 1040 | 453 | Monali$a (Bronze) | Kelly County |
| 1180 | 459 | Right Wing's Truck (Red) | Kelly County |
| 775 | 463 | Thien Trinh (Silver) | Kelly County |
| 992 | 464 | Vicki | Kelly County; Starlet Motel reception office bathroom; reported chapter restriction |
| 1098 | 465 | Braelynn (Purple) | Millport |
| 1096 | 466 | Lavinia (Pink) | Millport |
| 891 | 467 | Rider Butler (Silver) | Millport |
| 1100 | 468 | Chrissie (Deep Red) | Moreau |
| 526 | 471 | Harold Toye (Silver) | Grayson; outside house by radio |
| 893 | 472 | Sione Apa (Yellow) | Grayson |
| 644 | 475 | Badge (Gold) | Lummox County |
| 967 | 477 | Boris (Silver) | Lummox County |
| 1060 | 478 | Brianna Blue (Pink) | Lummox County |
| 1095 | 481 | Georgia (Deep Red) | Lummox County |
| 847 | 484 | Jakob Markic (Yellow) | Lummox County; basketball hoop base; dog nearby |
| 847 | 485 | Jakob Markic (Yellow) | Lummox County; Waning Sands label (alternate) |
| 610 | 486 | Junior Taufua (Green) | Lummox County |
| 970 | 487 | Kalisha (Bronze) | Lummox County; Mount Kalaga camp sleeping bag |
| 954 | 488 | Kalisha (Silver) | Lummox County |
| 1099 | 489 | Lavinia (Purple) | Lummox County |
| 923 | 490 | Luke X | Lummox County; trailer bedroom |
| 1058 | 491 | Malena (Pink) | Lummox County |
| 808 | 493 | Miguel Ayala | Lummox County |
| 1065 | 494 | Monali$a (Silver) | Lummox County |
| 1000 | 495 | Nevaeh | Lummox County |
| 1059 | 498 | Pricilla Pace (Bronze) | Lummox County |
| 1135 | 500 | Ratface (Purple) | Lummox County |
| 1176 | 503 | Right Wing (White) | Lummox County; outside store noticeboard |
| 754 | 505 | Robbie Stine (Silver) | Lummox County; ladder access office |
| 1097 | 506 | Serena (Bronze) | Lummox County |
| 1224 | 508 | Side Effect (Pink) | Lummox County |
| 815 | 509 | Terrence Jackson (Silver) | Lummox County |
| 556 | 512 | Andre Stevenson | Waning Sands; outdoor mall Baller World mannequin display |
| 717 | 514 | D'Angelou Miles | Waning Sands |
| 843 | 515 | Damarion Carter (Yellow) | Waning Sands |
| 688 | 518 | Ichiro Yamada (Gold) | Waning Sands; garage sofa |
| 609 | 519 | John Morgan (Silver) | Waning Sands |
| 849 | 520 | Nikkander Orlov (Purple) | Waning Sands; rear garage workbench |
| 725 | 523 | Dimitri Petrov | Belville; basketball court seating |
| 646 | 524 | Ellie Burke (Dusty Pink) | Belville |
| 1112 | 526 | Illuminaughty (Purple) | Belville; computer-side noticeboard |
| 1044 | 527 | Malena (Deep Red) | Belville |
| 1091 | 529 | Meghan (Silver) | North Beaches |
| 1144 | 530 | Todd (Maroon) | Sundown |
| 996 | 531 | Amber | Leonard County |
| 838 | 532 | Chibuike Bello (Gold) | Leonard County; garage |
| 769 | 536 | James Bowery (Navy Blue) | Leonard County |
| 1089 | 537 | Jesenia (Bronze) | Leonard County |
| 1051 | 538 | Kelly (Pink) | Leonard County |
| 555 | 539 | Leroy Rook (Gold) | Leonard County; house bedroom safe |
| 1057 | 540 | Lexi Campbell (Bronze) | Leonard County |
| 1093 | 541 | Louise (Silver) | Leonard County |
| 692 | 542 | Mario Rugama (Navy Blue) | Leonard County |
| 1002 | 544 | Perla | Leonard County |
| 732 | 545 | Rion Yapa (Bright Orange) | Leonard County |
| 813 | 546 | Terrence Jackson (Deep Red) | Leonard County |
| 533 | 547 | Thunder Lee | Leonard County; baseball dugout bench |
| 1056 | 550 | Vanessa (Bronze) | Leonard County |
| 895 | 551 | Zander Paton | Leonard County |
| 1066 | 552 | Zaria "Ri Ri" Luckett (Gold) | Leonard County |

Held-back matches (not assigned as additional pickups):

| Existing candidate ID | Directory row | Reason |
|---:|---:|---|
| 921 | 077 | identity/variant uncertainty |
| 557 | 083 | identity/variant uncertainty |
| 952 | 154 | identity/variant uncertainty |
| 952 | 155 | identity/variant uncertainty |
| 1009 | 284 | identity/variant uncertainty |
| 922 | 313 | identity/variant uncertainty |
| 920 | 342 | identity/variant uncertainty |
| 1154 | 361 | identity/variant uncertainty |
| 958 | 377 | identity/variant uncertainty |
| 520 | 422 | identity/variant uncertainty |
| 917 | 424 | identity/variant uncertainty |
| 760 | 522 | identity/variant uncertainty |
| 919 | 533 | identity/variant uncertainty |
| 592 | 534 | identity/variant uncertainty |

Further research: reconcile the remaining directory rows, particularly ungraded sports-card sightings and variant disagreements, and compare the expanded flamingo, meteorite and artwork markers with existing IDs. The [GTA6GPS map update log](https://gta6gps.com/map/whats-new) reports 47 additional markers on November 27 in the retrieved snapshot; this is a changing directory total, not an allocation basis.


## Standout performance and AHOL reconciliation — November 27, 2026

Baseline: cumulative Card Locations full app. No new GPS URLs, no changes to any NFC catalog, and no newly allocated progress IDs. The app version and source code are unchanged.

Sources: [Dexerto overall Standout ranking](https://www.dexerto.com/wikis/gta-6/best-standout-vehicles/) and [WikiGTAVI AHOL directory](https://www.wikigtavi.com/map/ahol-street-art). The performance source covers 142 vehicles with five complete 0–10 menu ratings; its S/A/B/C/D labels describe relative ranking within that sample. No extrapolation to vehicles outside the sample. Overall comparison is separate from asphalt-only, off-road-only, or speed-only tiers. No numeric values were inferred from rounded component ratings.

Matched 142/142 names to distinct existing rows; normalized capitalization, manufacturer prefixes, and two explicit display-name variants: Vanessa’s Growler → Vanessa’s Pink Pfister Growler, Smushi Ganado → Vapid Smush! Ganado. No name collision in the complete Standout table. Tier distribution: S: 15, A: 28, B: 44, C: 36, D: 19. Top-ten positions are the source’s ranks, including ties.

| Existing ID | Name | Overall tier | Top-ten rank |
|---:|---|---|---:|
| 2381 | Principe Burnished Alvino | S | — |
| 202 | Pfister Class Act Comet | S | — |
| 2348 | Progen Seaspray Emerus | S | 1 |
| 2305 | Piccia Big Cat Furia | S | — |
| 2328 | Pegassi Dante's Vitello | S | 1 |
| 2331 | Grotti Dolce Vita RSX | S | 9 |
| 141 | Bravado Driveshaft Banshee | S | 10 |
| 140 | Bravado Devil's Rope Gauntlet | S | — |
| 197 | Pegassi Gold Rope Infernus | S | — |
| 2471 | Pegassi Mojito Tempesta | S | 6 |
| 2380 | Pegassi Lipgloss Vitello | S | 6 |
| 203 | Progen Purple Drank Emerus | S | 8 |
| 204 | Progen Royal Ruby Emerus | S | 3 |
| 2387 | Pegassi Splattered Vitello | S | 4 |
| 173 | Granforma Tsunami Zorrusso | S | 4 |
| 137 | Bravado Alpha Bison (Bison 1800) | A | — |
| 2320 | Ubermacht Bareback Cypher | A | — |
| 2351 | Ubermacht Booty FCR 1000 | A | — |
| 2399 | Karin Cheshire Rebel | A | — |
| 194 | Ocelot Bloodless Jugular | A | — |
| 149 | Buckingham Bourbon Windsor | A | — |
| 2483 | Pfister Buttermilk Comet Retro | A | — |
| 2354 | Principe Emilio's Lectro | A | — |
| 151 | Canis Black Moth Kamacho | A | — |
| 196 | Pegassi Charred Toros | A | — |
| 139 | Bravado Copperheads Gauntlet | A | — |
| 179 | Invetero Enforcer Coquette | A | — |
| 152 | Canis Gunrunner Kamacho | A | — |
| 2308 | Western Driveshaft Sovereign | A | — |
| 228 | Western Magma Cliffhanger | A | — |
| 190 | Maibatsu Tropical Manchez | A | — |
| 226 | Vapid Truth & Justice Caracara | A | — |
| 155 | Classique Emancipator Stallion | A | — |
| 192 | Nagasaki Hung Carbon RS | A | — |
| 134 | Benefactor Nightlight Schafter | A | — |
| 136 | BF Sludge Wraith Injection | A | — |
| 219 | Vapid Firebug Dominator | A | — |
| 224 | Vapid Smuggler Caracara | A | — |
| 214 | Twinstripe Vigero | A | — |
| 3616 | Principe Thicc Esskey | A | — |
| 2475 | Invetero Vice Vinyl Coquette | A | — |
| 2494 | Ascot Queen Bee Paragon | A | — |
| 3603 | Annis Yago's Elegy | A | — |
| 2318 | Vapid Anarchist Dominator | B | — |
| 2467 | Nagasaki Azalea Street Blazer | B | — |
| 2321 | BF Beer Buggy Bandito | B | — |
| 2501 | Declasse Beer Nuts Yosemite | B | — |
| 135 | BF Blood Moon Bandito | B | — |
| 2324 | Declasse Blue Silk Walton | B | — |
| 2325 | Albany Booty Bang Cavalcade | B | — |
| 184 | LCC Monarch Avarus | B | — |
| 2376 | Western Blood Fever Sovereign | B | — |
| 175 | Imponte Bloodbath Phoenix | B | — |
| 2472 | Western Cultist Nightblade | B | — |
| 217 | Vapid Cultivator Sandking | B | — |
| 2503 | Declasse Gravekeeper Walton | B | — |
| 2371 | Pfister Bubblegum Growler | B | — |
| 172 | Dundreary Cherry Bomb Chino | B | — |
| 2330 | Buckingham Diamond Jubilee | B | — |
| 2332 | Annis Drifter Elegy | B | — |
| 2338 | Benefactor Gilded Dubsta | B | — |
| 2507 | LCC Hellraiser Avarus | B | — |
| 2386 | Maibatsu Pacific Manchez | B | — |
| 132 | Albany Verdant Buccaneer | B | — |
| 2359 | Vapid Jackals Caracara | B | — |
| 2378 | Vapid Kinetic Dominator | B | — |
| 188 | Maibatsu Pharaoh Sanchez | B | — |
| 2496 | Classique Rampant Stallion | B | — |
| 2327 | Dinka DIY Chavos | B | — |
| 2334 | Buckingham GILF Windsor | B | — |
| 165 | Declasse Mountain Yosemite | B | — |
| 2340 | Albany Narcos Cavalcade | B | — |
| 229 | Western Searing Zombie Bobber | B | — |
| 2479 | Benefactor Fatstaks Dubsta | B | — |
| 2488 | Ubermacht Glitterbomb APOC | B | — |
| 2493 | Buckingham Gold Scarab Windsor | B | — |
| 195 | Peacock Sovereign (motorcycle) | B | — |
| 2370 | Pegassi Lustrous Toros | B | — |
| 177 | Imponte Turbo Ruiner | B | — |
| 143 | Bravado Revenant Gauntlet | B | — |
| 2342 | Maibatsu Party Girl Penumbra | B | — |
| 2312 | Gallivanter Pink Sunset Baller | B | — |
| 2357 | Imponte Soaring Phoenix | B | — |
| 2343 | Pfister Pink Licorice Astron | B | — |
| 2346 | Benefactor Red Queen Dubsta | B | — |
| 2372 | Buckingham Princess Jubilee | B | — |
| 233 | Vanessa's Pink Pfister Growler | B | — |
| 158 | Declasse Bugstars Burrito | C | — |
| 2401 | Declasse Mud Crasher Rancher | C | — |
| 2375 | Albany Sunrise Emperor | C | — |
| 157 | Declasse Beach Candy Bobcat | C | — |
| 215 | Vapid Beer Monster Marshall | C | — |
| 160 | Declasse Cousin Carlo's Akane | C | — |
| 2302 | Vapid Driveshaft Marshall | C | — |
| 142 | Bravado Elven Queen Youga | C | — |
| 220 | Vapid Grady's Slamvan | C | — |
| 131 | Albany Teniente Manana | C | — |
| 2303 | Vapid Venomous Marshall | C | — |
| 2307 | Bravado Acid Youga | C | — |
| 130 | Albany Driveshaft Devanity | C | — |
| 162 | Declasse Fruit Outlet Walton | C | — |
| 209 | Sirius Holdout Sungrazer | C | — |
| 2361 | Bravado Love Fist Youga | C | — |
| 2470 | Vapid Citrus Ganado | C | — |
| 2495 | Albany Cotton Candy Devanity | C | — |
| 207 | Schyster Flower Child Woodland | C | — |
| 183 | LCC Midnight Sun Avarus | C | — |
| 2478 | Vapid Peppermint Stanier | C | — |
| 167 | Declasse Red Apple Orchard Rancher | C | — |
| 161 | Declasse Flower Powered Rancher | C | — |
| 166 | Declasse Pink Gin Tulip | C | — |
| 221 | Vapid Red Hot Hustler | C | — |
| 223 | Vapid Shrimp and Save Shifter | C | — |
| 2403 | Bravado DriveShaft Youga | C | — |
| 2347 | Vapid Rocket Slamvan | C | — |
| 225 | Vapid Smush! Ganado | C | — |
| 230 | Vapid Driveshaft Hustler | C | — |
| 2333 | Declasse Flamingo Bobcat | C | — |
| 2473 | Sirius Springtime Sungrazer | C | — |
| 163 | Declasse Ghosts Exposed Parkland | C | — |
| 146 | Bravado Tropic Dawn Youga | C | — |
| 2311 | Dinka She's All That Blista | C | — |
| 168 | Declasse Truther Burrito | C | — |
| 148 | Brute Cherry Popper Boxville | D | — |
| 2356 | Osprey DriveShaft Journey | D | — |
| 2481 | Maibatsu Camo Caddy | D | — |
| 2395 | Maibatsu Celebration Caddy | D | — |
| 4223 | Maibatsu Donk Boomazoom | D | — |
| 2394 | Maibatsu Glamor Caddy | D | — |
| 2487 | Maibatsu Sweet Land Caddy | D | — |
| 2468 | Osprey Erotic Journey | D | — |
| 2355 | Bravado King of Swing Youga | D | — |
| 2480 | Maibatsu Swampy Sal's Caddy | D | — |
| 218 | Vapid Finns Reclaimer | D | — |
| 2477 | Maibatsu Nugget Boomazoom | D | — |
| 2490 | Maibatsu Lowrider Boomazoom | D | — |
| 2489 | Maibatsu Pink Champagne Caddy | D | — |
| 2492 | Maibatsu Lowrider Caddy | D | — |
| 2485 | Maibatsu Partytime Caddy | D | — |
| 2314 | Maibatsu Punk Putter Caddy | D | — |
| 3608 | Maibatsu Seashell Boomazoom | D | — |
| 189 | Maibatsu Speedy Boomazoom | D | — |

AHOL: 10 existing numbered artworks received visual or approach clues. Conflicting district/venue labels for Mattress 168 and Buckets 394 are preserved as alternate descriptions, not new pickups. Unnumbered markers were not assigned identities. Existing links unchanged.

| ID | Artwork |
|---:|---|
| 1921 | Mattress 168 |
| 1924 | Mattress 292 |
| 1928 | Mattress 133 |
| 1951 | Fridge 25 |
| 1965 | TV 367 |
| 1986 | Cone 246 |
| 1999 | Buckets 394 |
| 2018 | Pallet 134 |
| 2021 | Pallet 154 |
| 2025 | Chair 135 |

Bret decks 05–15: current hunting sources still do not establish numbered species lists. [Leonida Players](https://leonidaplayers.com/guides/gta-6-hunting-guide-bret-target-decks-best-rifles-all-61-animals) and [ViceBoard](https://viceboard.com/guides/gta-6-target-deck-locations/) cover early decks only. Expanded meteorite and flamingo directories contain existing landmarks, aliases and unnamed markers; withheld ambiguous matches rather than assign new IDs or append maps to already linked entries. No live gameplay or firmware compilation performed.

## Documentation consolidation — November 27, 2026

The following previous README material is retained for catalog maintenance and historical traceability. Counts and source claims are snapshots; the user-facing README and actual TSV catalogs take precedence.

### Memory usage and installation

Quick Guide topics are loaded from `assets/catalogs/guide_sections.tsv` (title, mode, body, two auxiliary fields). Glitches are loaded from `guide_glitches.tsv` using the same five-field structure; `money_map` mode uses field four for the NFC map label and field five is reserved (0). The selected row index is passed to the specialized money guide renderer, which reads the body from the same catalog. Randomized safe-code tips are a standard `text` topic in `guide_sections.tsv`. Wildlife uses nine standard four-field collection TSVs in `assets/collections/`, with stable progress IDs and the normal `links_XX.tsv` and `links_extra_XX.tsv` records. The Quick Guide and Glitches menu read titles from storage, load only the selected topic, and release temporary records/indexes. The collection progress page calculates live saved progress from `progress_ranges.tsv` (inclusive sorted first/last ID ranges, regenerate when catalog IDs change); the money guide uses the existing warehouse URL for ID 222 in the NFC link catalogs. Escapes `\\`, `\n`, `\t` and `\r` are decoded by the shared TSV loader. Collection and vehicle detail rows use the same escape decoding; escaped paragraph breaks display as actual line breaks. Preserve existing wildlife IDs when adding or reordering entries. Secret mission navigation links are in `secret_map_targets.tsv` (secret ID, collection asset, collection ID). The optional eighth field in `cheats.tsv` holds single-source inputs such as Pinhole separately from platform input fields. Menu routing, controller behavior, save layout, collection group synchronization and structural catalog descriptors remain code. Missing or malformed guide assets report unavailable rather than requiring a compiled-in copy.

### Memory usage and installation

Catalogs use UTF-8 TSV files without headers or a byte-order mark. Preserve progress IDs and unique keys in the NFC link catalogs. Item links are partitioned into `assets/catalogs/links_NN.tsv`, where `NN` is the zero-padded decimal result of dividing the item ID by 256 (integer division). Only nonempty partitions need to exist. Each lookup scans the item’s partition; category fallback remains in `link_categories.tsv`. Optional `links_extra_NN.tsv` partitions store labeled URLs without changing the six-column legacy format. Each extra row contains nine tab-separated fields: `id`, then four `label` / `url` pairs. Pad unused pairs with empty fields. Store no more than four distinct URLs per item across both partitions; use a single extra row when labels are needed, without repeating URLs in the primary row. Do not add URLs to items already at four. The loader accepts legacy `id:2` rows for backward compatibility but limits the selector to four. Labels describe the location or purpose; the app adds the provider name. Prefer an individual GTA6GPS pin as the main URL, or another existing GTA6GPS reference when an individual pin is unavailable. A shared category map may fill an available slot but never displace an item-specific URL. Remove the obsolete monolithic `assets/catalogs/links.tsv` when upgrading the source tree. Enable `GTA_RAM_DIAGNOSTICS` to log free heap, minimum free heap, the largest free heap block, and the app task's unused stack watermark.

### Additional location guides

- **Random card pickups:** Additional reference directories include the [GTABase yellow loot directory](https://www.gtabase.com/gta-6/map/?feature=yellow-loot-box) (362 reported markers), [GTA6Map UK](https://gta6map.uk/markers/yellow-loot-box/) (257 reported markers) and [GTA Town loot boxes](https://gtatown.com/map/loot-boxes). Source counts vary and do not establish unique card pickups. The construction-roof marker in Key Lento matches an existing entry; other comparison pins are explicitly unassigned. The app tracks 52 container locations.
- **Standout vehicles:** [GTA Town free vehicle directory](https://gtatown.com/garage/free-cars) reports 331 markers, not necessarily distinct Standout identities. Named variant pages supplement existing vehicle references; verify WAiNK identity before marking a vehicle. The Leaf Links Diamond Jubilee is separate from the Capri Randy search. The [GTA Scoop variant table](https://gtascoop.com/wiki/vehicles/standouts/) supplements 236 existing entries with reported surface scores (0–1000), seat capacities and missing speed ratings; surface scores are distinct from 0–10 menu handling and comparative tiers. Conflicting speed and seat reports are retained for in-game verification.
- **Luxury watches:** [Leonipedia wardrobe guide](https://leonipedia.com/guides/luxury-watches/) reports character-specific finishes, including Jason's silver/black Takio; no separate Takio pickup or collection credit is established here. Watch markers are location reports, not a complete model checklist. Verify the in-game wardrobe counter before counting variants.
- **Bret:** [CutsceneWire hunting guide](https://cutscenewire.com/games/gta-6/side-content/gta-6-brets-target-decks-hunting-guide/) reports early species; decks 05-15 remain without reliable numbered species lists. All 15 are required for 100%, and the hunting line remains available after the story; see [Vice Keys](https://getvicekeys.com/guides/gta-6-brets-target-decks). Use the six existing regional hunting leads and the active in-game text.

Additional unassigned yellow-container and card-location reports (not additional tracked IDs or guaranteed card identities):
- [Corsair Key construction site](https://gtatown.com/locations/yellow-loot-box-corsair-key-oyellowlootbox061), [Wild Hog Airfield house](https://gtatown.com/locations/yellow-loot-box-port-gellhorn-oyellowlootbox016), [Washington Beach rooftop phone box](https://gtatown.com/locations/yellow-loot-box-washington-beach-oyellowlootbox051).
- [Grayson rail tunnel](https://gtatown.com/locations/liberty-city-penetrators-card-taylor-blanc-standard), [Moreau porch bench](https://gtatown.com/locations/collectible-card-collectible-card-118), [Capri garage case](https://gtatown.com/locations/los-santos-corkers-card-si-woo-chod).

### Catalog reference coverage

The [WikiGTAVI collectible card map directory](https://www.wikigtavi.com/map/collectible-cards) offers numbered location listings for named cards, including possible alternate pickups. Individual NFC directory references open the corresponding list entry when supported by the browser; use its numbered row to locate the map marker. Verify the card name and grade before marking progress.

The item-level NFC catalogs contain **10,150 distinct item-to-URL associations across 2,877 linked IDs**, excluding repeated copies of the same URL for an item. Shared venue maps and guide references can legitimately apply to multiple items; this is not a count of unique pickup locations. Category fallback links are separate.

- **Cards and vehicles:** All 480 named cards across 18 sets and 282 Standout Vehicle entries have item-level references; 17 additional named variants have guide references. Sources include [GTA6Wiki collectible cards](https://gta6wiki.eu/map/collectible-card/), [FindLeonida trading cards](https://findleonida.com/en/collectibles/trading-cards/), [GTADB card guides](https://gtadb.net/articles/gta-6-collectible-cards-locations-guide/) and [GTA Town Standout Cars](https://gtatown.com/map/standout-cars). FindLeonida positions are estimates. Nine1Nine's Jesina Gold is also spelled Jesenia in GTA6Wiki; this is the same tracked identity pending in-game verification.
- **Stunts and WAiNK:** All 397 stunts and all 89 WAiNK landmarks, curiosities and sculptures have item-level references. Named alternate maps are available for 202 [bridge crossings](https://gta6wiki.eu/map/under-the-bridge/), 129 of 130 [stunt jumps](https://gta6wiki.eu/map/stunt-jump/), 40 [knife flights](https://gta6wiki.eu/map/knife-flight/), 25 [BASE jumps](https://gta6wiki.eu/map/base-jump/) and all 89 WAiNK [landmarks](https://gta6wiki.eu/map/waink-landmark/), [curiosities](https://gta6wiki.eu/map/waink-curiosity/) and [sculptures](https://gta6wiki.eu/map/waink-sculpture/). The Southpoint Airfield / LTF Airfield alternate-map match remains unresolved. Each bridge also has a numbered [WikiGTAVI map-directory reference](https://www.wikigtavi.com/map/under-the-bridge); select its named row to open the map card. County grouping can differ between guides, so use the named crossing rather than the directory region.
- **Activities and robberies:** Item-level references cover all 42 drone trials, 35 smash and grabs, 39 gang operations, 40 unique races, 13 race challenges, 7 book swaps, 7 pool opponents, 18 meditation completions and 27 publications. [GTA6Wiki map categories](https://gta6wiki.eu/map/) include alternate course and venue maps; some references point to a shared site or named guide rather than an exact pickup pin.

### County coverage

Item notes identify the reported county where an existing location names an unambiguous area, using the [in-game region and sub-region directory](https://thegameswiki.com/gta6/wiki/map-and-regions) and [Leonida geography guide](https://gta6versity.com/en/guides/gta-6-map-locations). County labels support geographic searches, including the card challenge across the five counties. They describe the reported area, not independently surveyed pickup coordinates; conflicting, ambiguous and boundary locations are left unassigned. Provisional leads retain their original status.

### Area sweep references

Individual checklist and vehicle notes include cross-catalog references to other named entries in the same reported district or landmark. These are planning aids based on existing catalog locations, not measured distances, guaranteed nearby spawns, new map pins or shared collection credit. A shared source marker can represent a venue, not the same objective. Follow each entry’s own access and completion conditions. Card notes include [progress-list positions](https://www.powerpyx.com/gta-6-all-collectible-card-sets-locations/) where the identity can be matched, and explicitly flag uncertain grades or conflicting reports. Selected cards list sibling grades with their catalog IDs; each grade is a separate collection entry, not another pickup of the same card. Existing IDs and original variant labels are preserved. [Additional reported slot evidence](https://gta.exputer.com/gta-6/collectibles/collectible-card-locations/) is identified in individual notes.

### Gameplay information

- **Smash n Grabs:** All 35 tracked stores now include security levels and potential take ranges. These ranges are not guaranteed proceeds. [Store data](https://mobalytics.gg/gamebase/guides/grand-theft-auto-6-smash-n-grabs-map-locations).
- **Gang Operations:** Explicit key-valuable counts are available for 38 of 39 sites (including Chatfield); Fishing Shacks has conflicting one-versus-two reports. Site-specific safe access, reported proceeds and security details are included where documented. [Valuables guide](https://gta.guide/gta-6/guides/all-gang-hideouts), [video chapter index](https://www.reddit.com/r/YoutubeGameGuides/comments/1y349rv/all_100_robbery_opportunity_key_valuables_gta_6/), [payout guide](https://insider-gaming.com/all-illegal-operations-locations-key-valuables-in-gta-6/).
- **Unique Races:** Boone Speedway entry and rental terms are documented ($400+ and $300+); the two La Perle events and Rallycross Loop still lack cost terms. Both individual races and hubs remain tracked. [Race terms](https://gta6-life.com/en/guides/gta-6-race-locations/).
- **Basketball:** Selected landmark-matched hoops include ball search clues. The Games Wiki numbers 0, 23, 45 and 95 are matched by landmark; additional multi-hoop groups and individual candidates still require backboard-level verification. Guide numbers are not progress IDs. [Hoop guide](https://thegameswiki.com/gta6/wiki/basketball-hoop-locations).
- **Unique Race Hubs:** All 13 hubs identify their associated 40 individual Unique Race Wins by name; the two catalogs remain distinct.
- **Stunt completion:** A successful jump or bridge crossing earns checklist credit without the optional map-icon bonus. All 130 named stunt jumps include the numbered PowerPyx illustrated route. 130 item-specific guide links target the corresponding map and screenshot section; use the route number if your browser does not support text fragments. In-game map colors distinguish found (purple) from completed (white) jumps. [Stunt jump guide](https://www.powerpyx.com/gta-6-all-stunt-jump-locations/) and [bridge guide](https://gta.exputer.com/gta-6/guides/under-the-bridge-flights/) explain the found/completed map markers; specific aircraft fit is not established. All 202 bridge crossings also have a second numbered map directory for navigation.
- **Wildlife and fishing:** The TSV-backed Quick Guide contains all 255 reported Animals menu entries across eight categories: 61 hunting, 35 fish, 60 birds, 34 cats and dogs, 18 mammals, 18 aquatic, six reptiles and amphibians, and 23 other animals. Includes reported weapon recommendations for all 61 hunting entries, fishing areas and lures, broad bird habitats, and habitat or visual identification clues for the 99 remaining non-bird entries. Includes additional reported encounter landmarks for pets, unusual animals and selected mammals/reptiles. Reported encounter landmarks and species-specific community map coverage now supplement the existing habitat notes. Bengal Tiger and Chimpanzee are reported at Sunrise RV Park and Wildland Zoo on Waxman Island; the latter also has reported rhesus macaques. Alien Frenchie is reported at the Spaceship House west of Ambrosia. The 23 Other entries now have a menu-slot reference (not independently tested). The polar bear has a filmed highway encounter; Gertrude and both mutated birds have provisional regional leads. Seven costumed animals still have no specific reported encounter; three regional leads require corroboration. Map-only leads are not guaranteed live spawns. Exact animal spawn points are not established for every species. Eight unique hunts also have tracked entries. Unknown or conflicting equipment remains unverified. These are reference entries, not new checklist IDs. The [Animals menu guide](https://www.powerpyx.com/gta-6-all-animals/), [wildlife data](https://gtamap.io/gta-6-animals/), [complete wildlife roster](https://gamesdb.gg/gta-6/wildlife) and [fishing equipment guide](https://leonidalab.com/animals/) distinguish studying wildlife from catching fish.
- **Kitty Litter:** Tyrone reportedly calls after 15 closures. The finale and full lab route yield the gold W-10 sidearm, improved narcotics sale rates and additional job leads in a run; the exact dependency of each reward is uncertain. The same guide reports $2,000 per lab, conflicting with several $2,500 site-specific reports. The 20-site roster is now represented; the garage correspondence, in-game closure credit and differing payouts remain unverified. [Lab walkthrough](https://www.pcgamer.com/games/grand-theft-auto/gta-6-kitty-litter-lab-locations/).
- **Book Swaps:** All seven library locations and book identities are documented. [Book Swap walkthrough](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/gta-6-book-swaps) reports that removing and returning the book is enough for credit toward the shared reading goal; no separate exchange item or reward is documented.
- **Optional missions and publications:** Pete delivery deadlines and rewards, Billy race payout and publication surfaces are documented in the respective entries. Duplicate publication copies do not grant a separate reading entry. [Mission guide](https://www.powerpyx.com/gta-6-full-walkthrough-all-missions/), [reading guide](https://gta.exputer.com/gta-6/activities/reading-magazines-books-and-comics/).
- **Shooting Range Medals:** All 42 medal records include reported bronze, silver and gold targets; 15 Griffin levels are timed, three Villa levels use remaining time, Market levels are timed, and other Rodgers courses use points. [Threshold tables](https://gta.guide/gta-6/guides/shooting-ranges) and [difficulty comparison](https://gta6viki.com/shooting-range-challenges). Maze, Compound and Villa use conflicting first/second difficulty labels in guides; targets are mapped by course slot and existing IDs are retained. Gold values agree in the cited tables; bronze/silver values are reported, not independently confirmed.
- **Drone Trials:** All 42 trials include advertised rewards ($750/$1,500/$3,000 by course order; total advertised $73,500) and par times. Finishing the third trial can count for checklist credit without beating par; the advertised prize is not guaranteed for an over-par finish. See [course rewards](https://keylento.app/en/wiki/top-fun-drones).
- **Race Challenges:** All 13 entries include medal targets, including Ambrosia Raceway (15/20/35 seconds for gold/silver/bronze). See [challenge guide](https://leonidawaypoint.com/guides/race-challenges).
- **Randy’s Wish List:** Mission payouts and additional pickup clues cover requests 2–16 in the [November 25 walkthrough](https://www.powerpyx.com/gta-6-randys-wish-list-car-locations-walkthrough/). Mission payouts are separate from vehicle values; the 22 tracked request/sighting records retain their prior availability caveats.
- **Stick-Up Stores:** 107 venue leads are retained; district and reported robbery-card payout/security information is included where matched. Verify the 91 eligible venues in-game. See [store directory](https://cutscenewire.com/games/gta-6/map/gta-6-all-convenience-stores-locations/) and [robbery cards](https://gta6finance.com/money/robberies/).
- **Special Weapons:** The [PowerPyx weapon roster (Nov 26)](https://www.powerpyx.com/gta-6-all-weapons/) reports 196 total weapons (66 standard and 130 variants); 50 standard weapons are required for 100%. Roster indices in variant notes refer to the guide, not verified in-game menu slots. Additional MetaForge in-game rating fields supplement prior values; conflicts are retained. Named pickup variants include game statistics, alternate model spellings, mission rewards and room-level access clues where documented. Reported unique variants unlock for both characters and cannot be customized; verify ownership in the weapon locker. Named variants without confirmed acquisition are marked provisional. Alternate interior routes and conflicting placement reports are from [WikiGTAVI](https://www.wikigtavi.com/map/unique-weapons) and [GTA6GPS](https://gta6gps.com/map/game/weapon-variants). See [MetaForge unique weapons](https://metaforge.app/gta-6/gta-6-unique-weapons-locations), [GTA6Ops pickup walkthroughs](https://gta6ops.com/database/weapons-and-equipment/) and [DETONATED variant guide](https://detonated.com/gta-6-weapon-variant-locations).
- **Collectible cards:** All 480 named entries retain their original pickup reports. Supplementary room, furniture, access, chapter and variant clues are included where documented; conflicting alternate pickups are not counted as separate identities. See [Card Hunt](https://cardhuntgta.com/cards/).
- **Location search leads:** 254 provisional search entries include named-catalog cross-references where descriptions overlap. Check each pickup in-game before counting it separately.
- **Meteorite chunks:** 83 tracked fragment records across both catalogs include reported approach, debris and interior clues where known. Conflicting positions and overlapping tree, campsite and wreck reports remain provisional; the number of unique in-game pickups is not established. Tildrix exposes 111 community marker descriptions; grouped markers and overlapping site names prevent a one-to-one pickup count. The Moreau C0-B8 Engine fragment has a separate individual GPS pin. [WikiGTAVI meteorite directory](https://www.wikigtavi.com/map/meteorites) adds alternate named marker labels for matched locations, not extra progress IDs. [GTADB’s 50-site guide](https://gtadb.net/articles/gta-6-meteorites-locations-guide/) provides six additional provisional named search areas and four comparison links; its markers are approximate, not confirmed unique fragments. See [GTA6GPS meteorites](https://gta6gps.com/map/game/meteorites) and [GTA6Gang meteorite guide](https://gta6gang.com/guides/gta6-meteorites.html).
- **Standout Vehicles:** 278 of 299 catalog entries are matched to reported membership in 25 vehicle sets; 224 have matched speed ratings. Variant-specific acceleration and asphalt handling ratings and additional registration/fence values are included where matched; base-model pricing is not substituted for a named variant. Acquisition, security, tracker and registration details are included where reported. Ordinary spawns, possible aliases and edition-specific variants are not automatically counted as distinct Standout unlocks. The 21 unmatched records must not be treated as 21 missing named set memberships. Additional GTA Town menu acceleration, handling, strength and speed values are matched by variant name; discrepancies remain labeled. Overall performance tiers are available for 142 named variants, using the five-stat [Dexerto comparison](https://www.dexerto.com/wikis/gta-6/best-standout-vehicles/); the top-ten ranks include ties. These tiers compare the rated sample, not every vehicle or every individual driving use case. See [MetaForge vehicle database](https://metaforge.app/gta-6/gta-6-standout-vehicles-locations), [Alcast vehicle sets](https://alcasthq.com/gta-6-standout-vehicles/) and the GTA6Gang vehicle-set guide.
- **Underwater Discoveries:** All 33 reported sites have map references (29 Mariana, 2 Kelly, 1 Vice-Dale, 1 Leonard). All 33 have individual navigation references; some discovery-credit conditions remain not established. The Kenton wrecks and Burg facilities include relic or meteorite objectives where known. Other wrecks have approach landmarks; the Etica Laxa depth is reported as about 26 ft (8 m), not verified. Undocumented depths, loot and triggers are not inferred. [GTA6Ops video-backed dive guide](https://gta6ops.com/collectibles/early-treasure-wrecks/) adds timestamped map and discovery-HUD checkpoints; Belpoint Strait and Bobcat Dive Site are reported treasure-only stops. Passenger Jet and Sailboat Wreck footage does not show readable credit. [GTA6 Japan](https://gta6-japan.com/en/guides/all-underwater-discoveries-locations/?lang=en) reports Del Ocio discovery credit during Island Dreams. See [PowerPyx underwater guide](https://www.powerpyx.com/gta-6-all-underwater-discoveries-locations/) and Warp Pipes' underwater discovery guide.
- **Luxury Watches:** The 18 tracked records include named watches and provisional locations, not 18 verified distinct model unlocks. The reported in-game total is 34. Access routes, character/finish reports, separate safe codes and disputed identities are retained with their caveats. The Casanova bedroom lead (5007) is a likely alias of Kaleidoscope (3918); the Vespucci and Leaf Links reports retain unresolved individual watch identities. The [Nov 25 Casanova clip roundup](https://gta6map.city/secrets/rainbow-daytona-rolex-casanova-island-house/) supplies an alternate route. Additional unassigned reports describe a watch prompt on a blue balcony sofa at a Catalan Key waterfront villa and a Crowex Ambassador Sprunk at a guarded northern cabin village. Neither has a verified independent progress ID. The silver/black Takio digital sports watch is a wardrobe-model lead without a pickup; one guide suggests it could be Jason’s starting watch. Independent collection credit is unverified. The [Waning Sands house report](https://gta6map.city/secrets/ark-royal-ashore-watch-waning-sands-house/) gives an alternate Ashore access route. See [Leonipedia watch guide](https://leonipedia.com/guides/luxury-watches/) and the GTA6.free and Vice City Hustle watch guides.
- **Kenton’s treasures:** 41/41 reported relics in seven sets (5, 7, 6, 6, 6, 5, 6); ten Del Ocio Gold Doubloons are tracked separately. [GTA6Ops complete checklist](https://gta6ops.com/collectibles/kentons-treasures/) confirms the separate treasure and discovery counters. [Belpoint directions](https://gta6.house/guides/gta-6-belpoint-trait-treasure-locations), [Bobcat gameplay route](https://getvicekeys.com/guides/gta-6-bobcat-dive-site-treasures).
- **Optional jobs and secret encounters:** read-only reference pages cover early and Chapter 4 errands and the Capri Corrupt Cops encounter, including acquisition of the CPD Moreland 850. [Optional jobs](https://vifieldguide.com/guides/optional-jobs/), [Capri walkthrough](https://www.gtaboom.com/gta-6-capri-corrupt-cops-walkthrough-b26b).
- **Wildlife encounter sources:** [reported regional sightings](https://ccstartup.com/blog/2026/11/25/all-gta-6-animals-and-wildlife-spawn-locations/), [unusual animals](https://www.gta6walk.com/animals/other-animals/), [Snapmatic buck](https://getvicekeys.com/guides/gta-6-snapmatic-buck-grayson-coast), [Snapmatic bear](https://getvicekeys.com/guides/gta-6-snapmatic-black-bear-south-hamlet), [community species map](https://vice-city.app/wildlife), [animal map](https://vice-city.app/map), [GameMapa/GTABase species heatmaps](https://gamemapa.com/en/gta-6/tools/animals/). Heatmaps suggest search areas rather than guaranteed spawn points. Additional November 26 findings: [wildlife checklist](https://game-checklists.com/gta6/animals-checklist/), [regional wildlife and zoo guide](https://leonidahub.org/en/news/gta-6-animals-and-wildlife-where-each-one-spawns-how-to-log-them-and-where-the-legendaries-are), and [individual cockatoo heatmap](https://gamemapa.com/en/gta-6/tools/animals/yellow-crested-cockatoo/).
- **Reported prices:** [card resale values](https://gta6resell.com/cards), [Kenton set payouts](https://gta6pocket.com/en/diving-treasure/); guide-reported, not independently game-tested.
- **Styles:** Red Braided Cornrows Top Knot promoted from the existing rooftop lead to Jason's styles (same ID); the Hamlet buzz-cut legacy alias was moved to Location Search Leads, with the Lucia entry retained. Added Lilac-Brown 90s Beachy Waves Makeup and a reported Casa Guardia watch pickup; more precise Square Goatee, Sunset Blush and Pop Star directions. [Jason styles](https://mapmaster.io/games/grand-theft-auto-6/guides/Jason%20Magazine%20Style), [Lucia styles](https://mapmaster.io/games/grand-theft-auto-6/guides/Lucia%20Magazine%20Style).

### Unassigned Easter egg leads

**Freddie Gibbs compound** is covered by Optional Missions (4155) and Standout Vehicles (2396); alternate access and reward reports are distinguished. **Lollipop Girl** is already tracked at Donnie's Key Lento trailer (5215). See [GTA6 University](https://gta6.university/guides/gta-6-easter-eggs/) and [GTA Scoop](https://gtascoop.com/guides/gta-6-easter-eggs-and-secrets/).

Additional reported optional encounters: Capri Fountain of Youth, Manifest Canyon Cell Tower Call, SOS Island and Cool Dog Jet Ski Rescue. See [Enzo’s Domain](https://www.enzoalder.com/gta-vi/easter-eggs) and [GTA Town Easter egg maps](https://gtatown.com/map/easter-eggs). The [Waning Sands Ashore map](https://gtatown.com/locations/luxury-watch-waning-sands-oluxurywatch003) describes a dresser facing the bed; the [Balsero watch map](https://gtatown.com/locations/luxury-watch-balsero-oluxurywatch005) does not name the model. Neither increases the unique-watch count.

The [GTA6Heists safe-code guide](https://www.gta6heists.com/robberies/safe-codes) supplies additional reported in-game safe examples and disambiguates the Guardia Brothers wall map. Variable codes are not guaranteed across saves. The [Patch Crazy Snapmatic guide](https://patchcrazy.co.uk/all-snapmatic-animal-locations-in-gta-6/) distinguishes photo submission from physical delivery and supplies conflicting island-location reports. The [EverGet 50-flamingo route](https://everget.net/en/posts/gta-6-flamingo-locations-a-mapped-route-to-the-first-50/) overlaps the existing route and does not establish additional unique pickups. The [November 26 PowerPyx pet roster](https://www.powerpyx.com/gta-6-all-cats-dogs/) does not establish breed-specific encounter locations.

### Project and community

Additional vehicle guides: [GTA6GPS individual vehicle directory](https://gta6gps.com/map/game/unique-vehicles) and [vehicle checklist](https://game-checklists.com/gta6/standout-vehicles-checklist/). Conflicting tracker reports are retained as alternatives; check WAiNK.

### Project and community

Additional guides: [Named Kitty Litter map](https://gta-6-map.com/place/north-crosstown-condo-lab), [20-site lab walkthrough](https://gta-6-map.org/kitty-litter/), [recorded street race menus](https://www.gta6heists.com/money/street-races), [wildlife habitat directory](https://gtatown.com/wildlife). [Alien Frenchie encounter](https://culturedvultures.com/gta-6-where-to-find-the-alien-frenchie/), [cheat input conflicts](https://gtaaddict.com/gta-6/cheats/). Community reports are not independent in-game verification.

### Project and community

Additional guides: [GTA Town standout menu ratings](https://gtatown.com/garage/best-cars/standout-car), [Tildrix meteorite markers](https://maps.tildrix.dev/en/gta-6/meteorites), [Tildrix hunting spots](https://maps.tildrix.dev/en/gta-6/hunting). Community map data attributed to [Open GTA 6 Map](https://github.com/fbritoferreira) and [GTADB contributors](https://map.gtadb.org), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/); adapted descriptions, not copied map images.

### Project and community

Additional sources: [Games.gg — Jason’s house revisit](https://games.gg/grand-theft-auto-vi/guides/what-happens-when-you-return-to-jason-house-in-gta-6/), [Games.gg — magazine unlocks](https://games.gg/grand-theft-auto-vi/guides/styling-magazines-grand-theft-auto-6-location-unlocks/), [Enzo’s Domain — Easter eggs](https://www.enzoalder.com/gta-vi/easter-eggs).

### Project and community

The [GTA6GPS Easter egg directory](https://gta6gps.com/map/game/easter-eggs) adds the Haymarket elevator map shortcut and a Millport turtle encounter reference. AHOL group NFC links open their named starter artwork; ending NFC links open comparison guides, not individual locations. Not established savings variants remain labeled as predictions.

### Project and community

Additional comparison guides: [Freddie reward choices](https://www.videogameschronicle.com/guide/gta-6-find-break-in-freddie-doomsday-compound-grand-theft-auto/), [Auntie’s Place and Del Rio ownership](https://www.videogameschronicle.com/guide/gta-6-aunties-place-location-laperle/), [race menu recording](https://gta6-japan.com/en/guides/gellhorn-raceway-unlock-payouts/), [tree effigy search](https://www.gtabase.com/gta-6/strangers/search-for-tree-effigies).

### Detailed v2.0.1 release history (before consolidation)

- Added overall performance tiers for 142 named Standout Vehicles, top-ten rankings, and additional visual and access clues for 10 numbered AHOL artworks; preserved all existing item map links and progress IDs.
- Expanded named card location references and alternate pickup clues across the card sets, preserving existing progress IDs and distinguishing directory markers from unique card identities.
- Added numbered alternate map-directory references for all 202 bridge crossings, including the disputed Balsero Overpass North; expanded Randy vehicle scan and alternate acquisition notes, and clarified submarine marker offsets. Preserved existing progress IDs and map links.
- Added numbered illustrated-route references for all 130 stunt jumps, including 130 individual NFC guide links, plus three AHOL location references (two provisional); preserved progress IDs and existing county groupings. Moved internal reconciliation notes to extra.md and consolidated README source references.
- Refined offshore discovery landmarks, meteorite wreck comparisons and named vehicle acquisition routes; retained existing progress IDs.
- Clarified six disputed bank classifications, added numbered branch and named style/tattoo maps, expanded coastal flamingo and unassigned style routes, and corrected a watch name without reallocating progress IDs.
- Cross-referenced decoded save keys for Stick Ups, flamingo groups, style categories, gang operations, banks, pawn/jewelry and loan venues; refined illustrated flamingo, watch, card and style routes; prioritized Beverly Gold map and refined style landmarks and named vehicle map pins without changing progress IDs.
- Reconciled Beverly Gold roster identity, corrected individual hoop/flamingo landmarks, and clarified collection targets and remaining source conflicts.
- Added reported Patriot Cat and Rainbow Poodle encounter areas, new magazine-style routes, court-level hoop comparisons, and clarified unresolved flamingo, meteorite, card and Stick Ups evidence.
- Reconciled watch models and alternate pickups, card links, flamingo aliases, conflicting meteorite/style locations and shared vehicle map anchors; reconciled the 281-name Standout roster and three missing named vehicle leads; added three offline collection-identity guides.
- Reconciled Stick Ups directory membership, basketball route groups, alternate watch locations and additional flamingo/meteorite map leads; added four offline route guides; added 17 independently named Standout variants with collision-checked IDs 5222–5238.
- Reconciled 27 publication titles, seven Book Swaps, six bottled notes and 80 challenge objectives with 19 milestones; expanded alternate copies, individual walkthroughs, chapter restrictions and style leads.
- Reconciled all eight Strangers & Freaks trophy strands and Randy’s 22 reported roster entries; clarified timed Yasmani jobs, mission outcomes, unlocks and separate rewards with individual walkthroughs.
- Expanded vehicle and weapon research with 1,570 reported numerical ratings and statistics, additional rare-animal sale values, variant identities, set memberships, acquisition routes, tracker requirements, pricing and conflicting source reports.
- Expanded collectible and encounter research across cards, flamingos, meteorites, wildlife, underwater discoveries, watches, styles and location leads; added the two Wandering tattoos, the reported twentieth Kitty Litter lab, Del Rio Boulevard Garage, Rocco ending and additional optional Easter eggs.
- Expanded item-level NFC maps and Dispatch coverage (all 22 Randy requests), linked AHOL starter artwork and ending guides, corrected watch and tourist marker associations, and added Secret Mission map shortcuts. Preserved existing progress IDs and save compatibility; distinguished provisional locations and aliases from confirmed collection identities.
- Expanded the Quick Guide to 57 topics with free vehicle registration, the free Thrax exploit, stash-bag overfill, stuck trunk counter and Max Focus training; updated cheat evidence, platform-specific inputs and unlock requirements, safe and door codes (71 entries), hunting delivery requirements, race terms and optional mission rewards.
- Expanded Randy’s finale and Tempesta recovery, Kenton dive progression, safe codes (71), vehicle acquisition and watch research, and 17 individual Standout GPS maps.
- Added card identification metadata (printed positions, batting averages, card families, artwork roles and contest years), selected pickup refinements, and wildlife menu ordering; conflicting names remain provisional. Added 79 matched alternate card maps, corrected Missing Tourists chapter access and paired finale reward, and updated exploit confidence notes.
- Reconciled meteorite directory aliases, weapon interior routes, alternate watch and flamingo reports, Bret’s first-deck reward, and video-backed underwater discovery checkpoints; separated treasure-only dive sites from Exploration credit.
- Added weapon-specific GPS references and alternate interior routes, refined flamingo and meteorite landmarks, and expanded Dog Island rewards, Frampton bunker and Easter egg encounter instructions.
- Expanded vehicle-specific map references, condition and tracker conflict notes, time-dependent spawns and wildlife encounter routes, including zoo access and captive bird heatmaps.
- Closed the 33-site underwater and 41-item Kenton catalog reconciliation; clarified separate completion counters and remaining gameplay-only checks. Reconciled all 18 Delights Dancers pickup descriptions and added individual guide references, selected Jack of Hearts access clues and Easter egg landmarks.
- Closed all three dancer-card sets (90/90 reported pickup locations), reconciled individual guide references and corrected Jesenia variant and Lexi safe-access instructions; added Gomez encounter and mutant-bird heatmap references.
- Reconciled six additional card sets (132 reported pickups; 222 across nine sets cumulatively), added individual wrestling video references, clarified motel missables and safe routes, and flagged the unresolved Dominant/Beverly Gold roster discrepancy.
- Reconciled pickup coverage for the final five sports-card sets (126 slots; 348/480 across 14 sets), added illustrated pickup references and alternate access details; retained variant and roster conflicts without changing progress IDs.
- Reconciled all three comic-card rosters and 23 novelty identities against illustrated pickup guides (479/480 identity matches; 17 complete sets); refined alternate access clues and isolated the unresolved Dominant/Beverly Gold slot without reallocating IDs.
- Reconciled the 86-entry Standout vehicle directory, closed nine single-reference vehicle gaps, refined Alpha Bison and Squalo identity handling, and documented 17 unallocated named roster leads.
- Reconciled both 24-entry weapon acquisition rosters and all 94 named PowerPyx slots; added 77 targeted NFC references, refined conflicting access conditions and separated standard weapon pickups from unique variants.
- Audited the 49 GTA6GPS meteorite markers and 50 GTADB search areas; added exact fairing/debris and approximate search-area references, isolated unmatched markers, and retained all 83 fragment IDs without counting aliases as pickups.
- Reconciled all 23 reported Other Animals menu positions, added polar bear encounter and provisional regional leads, corroborated 17 named vehicle roster leads, and refined Papa AudaCity vehicle acquisition without allocating IDs.
- Reconciled 112 AHOL artworks, 130 named stunt jumps, 25 BASE jumps and nine clue-gated Snapmatic hunts; expanded pickup directions, Papa stunt routes and Randy alternate spawns; added 294 NFC references.
- Reconciled the 202 bridge route slots (one name conflict), 40 knife-flight video indices, Wyman wreck directory and seven Moses deliveries; clarified county discrepancies, Kit Car pins, variable payouts and style prices while preserving progress IDs.
- Reconciled a 33-target Stick Ups map snapshot, expanded store payout and location notes, compared 29 basketball and 28 meteorite records with illustrated routes, and refined styles and wildlife search clues; retained all progress IDs and unresolved identities.

## Peewees and No Flusher collection audit — November 27, 2026

All four existing Peewees IDs (1368–1371) matched the routes by county and highway. Added facing and approach instructions and the final prize workflow. Games.gg and GTA Walkthrough agree on west-facing scans in Vice-Dale and Mariana, north-facing scans in Leonard and Lummox. Push Square places the Mariana sign west of Richardson Hunting Supplies; Cutscene Wire says east. Both place it in the US-82 median, so no location ID or existing map was changed. Insider Gaming provides additional road-sign landmarks. The collection was already numerically complete; this update completes the previously missing walkthrough fields rather than discovering four new billboards.

All 15 No Flusher IDs (1344–1358) match the Findora/IGN landmark directory. The GTA6.house quest guide reports ten of the 15 scans advance the quest, and describes ten Ocean Beach stops. The existing Ocean Beach route is preserved while the notes distinguish the collection count and quest threshold. No proof of a mandatory fixed ten-tag subset was found. No additional GPS links were added.

Bret's Target Decks: Leonida Tracks still lists decks 4–15 without a complete species roster; the archive already contains partial deck 4 evidence. Luxury watches: the 25-marker WikiGTAVI directory has alternate copies and unnamed pickups, while the 34-location video index provides no item-by-item textual roster. Full watch and deck identity completion remains blocked; no new IDs allocated. The source links are retained in more_sources.md.

Validation scope: static source archive, TSV identity/field checks and ZIP integrity. No firmware compilation, physical Flipper test or gameplay verification.

### Prior source-list context

**Additional source directory**

The following guides and map references provide alternate pickup locations, walkthroughs, and collection information. Some locations are approximate; check the in-game identity and completion counter.
- [AllThingsHow card table](https://allthings.how/gta-6-collectible-cards-list/)
- [November 26 map-menu report](https://allthings.how/gta-6-stick-up-locations/)
- [Standout roster comparison](https://allthings.how/gta-6-rare-cars-standout-vehicles-locations/)
- [BattlePass Nov 27 roster and order](https://battlepass.ru/gta6/gaidy/other-animals)
- [Card Hunt Delights Dancers](https://cardhuntgta.com/cards/delights-dancers)
- [Jack of Hearts](https://cardhuntgta.com/cards/jack-of-hearts-dancers)
- [Nine1Nine](https://cardhuntgta.com/cards/nine1nine-dancers)
- [Patriot Cat](https://culturedvultures.com/gta-6-where-to-find-the-patriot-cat/)
- [alternate highway reports](https://cutscenewire.com/games/gta-6/side-content/should-you-free-the-polar-bear-in-gta-6-and-where-to-find-it/)
- [Open GTA 6 Map](https://fbritoferreira.github.io/gta6/)
- [FindLeonida hoop guide](https://findleonida.com/en/collectibles/basketball-hoops/)
- [Mutated gull heatmap](https://gamemapa.com/en/gta-6/tools/animals/mutated-american-herring-gull/)
- [mutated pelican heatmap](https://gamemapa.com/en/gta-6/tools/animals/mutated-eastern-brown-pelican/)
- [GamesDB 25-set roster](https://gamesdb.gg/gta-6/vehicles/standout)
- [vehicle comparison](https://gamesdb.gg/gta-6/vehicles/flipside-enduro)
- [Coquette variant comparison](https://gameta.gg/gta6/vehicles/64-invetero-coquette/)
- [Filmed polar bear encounter references](https://getvicekeys.com/guides/gta-6-polar-bear-truck-bret-vogel)
- [collectible keys](https://github.com/NotHGM/gta6-hash-database/blob/main/data/save/collectibles.tsv)
- [Decoded operation keys](https://github.com/NotHGM/gta6-hash-database/blob/main/data/save/gang_operations.tsv)
- [NotHGM save-file research](https://github.com/NotHGM/gta6-hash-database)
- [robbery keys](https://github.com/NotHGM/gta6-hash-database/blob/main/data/save/robbery_locations.tsv)
- [GTA Top free-find and mission guide](https://gta-top.com/en/gta-6/unique-weapons)
- [hunting activity guide](https://gta.tech4gamers.com/gta-6/activities/hunting/)
- [Nov 27 GTA6 Japan](https://gta6-japan.com/en/guides/100-percent-completion-checklist/)
- [Cat Eyes makeup](https://gta6-maps.net/?m=styling-magazine-cat-eyes-orange-neon-and-purple)
- [Expanded magazine map](https://gta6-maps.net/categories/magazines)
- [Lumberjack](https://gta6-maps.net/?m=styling-magazine-lumberjack)
- [Pixie Cut](https://gta6-maps.net/?m=styling-magazine-pixie-cut)
- [Smokey Blue](https://gta6-maps.net/?m=styling-magazine-smokey-blue-make-up)
- [unnamed Jason hair](https://gta6-maps.net/?m=styling-magazine-jason-hair-style)
- [alternate Chase cash report](https://gta6.house/library/characters/chase)
- [alternate report](https://gta6.house/guides/gta-6-frampton-island-bunker-code)
- [bottled notes](https://gta6bugs.com/easter-eggs/messages-in-bottles-shoeless-keys)
- [Card roster comparison](https://gta6encyclopedia.com/en/collectible-cards/americas-next-top-hooker/)
- [GTA6GPS Standout maps](https://gta6gps.com/map/game/standout-vehicles)
- [Map marker 915726](https://gta6gps.com/?p=pin-915726)
- [Map marker 917815](https://gta6gps.com/?p=pin-917815)
- [Map marker 917851](https://gta6gps.com/?p=pin-917851)
- [Map marker 917861](https://gta6gps.com/?p=pin-917861)
- [Map marker 917873](https://gta6gps.com/?p=pin-917873)
- [Map marker 917878](https://gta6gps.com/?p=pin-917878)
- [Map marker 917903](https://gta6gps.com/?p=pin-917903)
- [Map marker 917938](https://gta6gps.com/?p=pin-917938)
- [Map marker 917943](https://gta6gps.com/?p=pin-917943)
- [Map marker 917944](https://gta6gps.com/?p=pin-917944)
- [Map marker 917945](https://gta6gps.com/?p=pin-917945)
- [Map marker 917946](https://gta6gps.com/?p=pin-917946)
- [Map marker 918034](https://gta6gps.com/?p=pin-918034)
- [Map marker 918035](https://gta6gps.com/?p=pin-918035)
- [Map marker 918036](https://gta6gps.com/?p=pin-918036)
- [Map marker 918156](https://gta6gps.com/?p=pin-918156)
- [Map marker 918157](https://gta6gps.com/?p=pin-918157)
- [Map marker 918158](https://gta6gps.com/?p=pin-918158)
- [Map marker 918202](https://gta6gps.com/?p=pin-918202)
- [Map marker 918224](https://gta6gps.com/?p=pin-918224)
- [Map marker 918225](https://gta6gps.com/?p=pin-918225)
- [Map marker 918501](https://gta6gps.com/?p=pin-918501)
- [Map marker 918502](https://gta6gps.com/?p=pin-918502)
- [Map marker 918503](https://gta6gps.com/?p=pin-918503)
- [Map marker 918560](https://gta6gps.com/?p=pin-918560)
- [Map marker 918688](https://gta6gps.com/?p=pin-918688)
- [Map marker 918689](https://gta6gps.com/?p=pin-918689)
- [Map marker 918815](https://gta6gps.com/?p=pin-918815)
- [Map marker 918816](https://gta6gps.com/?p=pin-918816)
- [Map marker 918817](https://gta6gps.com/?p=pin-918817)
- [Map marker 918818](https://gta6gps.com/?p=pin-918818)
- [Map marker 918819](https://gta6gps.com/?p=pin-918819)
- [Map marker 918820](https://gta6gps.com/?p=pin-918820)
- [Map marker 918958](https://gta6gps.com/?p=pin-918958)
- [Map marker 918960](https://gta6gps.com/?p=pin-918960)
- [Map marker 918961](https://gta6gps.com/?p=pin-918961)
- [Map marker 918962](https://gta6gps.com/?p=pin-918962)
- [Map marker 918963](https://gta6gps.com/?p=pin-918963)
- [Map marker 918965](https://gta6gps.com/?p=pin-918965)
- [Map marker 918966](https://gta6gps.com/?p=pin-918966)
- [Map marker 918967](https://gta6gps.com/?p=pin-918967)
- [Map marker 918968](https://gta6gps.com/?p=pin-918968)
- [Map marker 918969](https://gta6gps.com/?p=pin-918969)
- [Map marker 919002](https://gta6gps.com/?p=pin-919002)
- [Map marker 919075](https://gta6gps.com/?p=pin-919075)
- [Map marker 919081](https://gta6gps.com/?p=pin-919081)
- [Map marker 919083](https://gta6gps.com/?p=pin-919083)
- [Map marker 919085](https://gta6gps.com/?p=pin-919085)
- [Map marker 919088](https://gta6gps.com/?p=pin-919088)
- [Map marker 990060](https://gta6gps.com/?p=pin-990060)
- [Map marker 990061](https://gta6gps.com/?p=pin-990061)
- [Map marker 990062](https://gta6gps.com/?p=pin-990062)
- [Map marker 990063](https://gta6gps.com/?p=pin-990063)
- [Map marker 990064](https://gta6gps.com/?p=pin-990064)
- [Map marker 990065](https://gta6gps.com/?p=pin-990065)
- [Mariana flamingo pair](https://gta6gps.com/?p=pin-919087)
- [Waning Sands bedroom watch](https://gta6gps.com/?p=pin-918949)
- [GTA6HelpHub watches](https://gta6helphub.com/guides/gta-6-collectible-watches/)
- [GTA6Maps.wiki](https://gta6maps.wiki/gta-6-missing-tourists-locations/)
- [Gomez walkthrough comparison](https://gta6ops.com/collectibles/easter-eggs/)
- [GTA6Ops flamingo video routes](https://gta6ops.com/collectibles/cocaine-flamingos/)
- [GTA6Ops roster](https://gta6ops.com/collectibles/ahol-street-art/)
- [GTA6Ops roster](https://gta6ops.com/collectibles/stunt-jumps/)
- [Jack of Hearts route](https://gta6ops.com/collectibles/jack-of-hearts-dancers-cards/)
- [Los Santos Corkers](https://gta6ops.com/collectibles/los-santos-corkers-cards/)
- [Los Santos Panic](https://gta6ops.com/collectibles/los-santos-panic-cards/)
- [Los Santos Pounders](https://gta6ops.com/collectibles/los-santos-pounders-cards/)
- [Nine1Nine route](https://gta6ops.com/collectibles/nine1nine-dancers-cards/)
- [restoration walkthrough](https://gta6ops.com/walkthrough/find-cars-for-wyman/)
- [study/photo distinction](https://gta6ops.com/guides/random-encounters/)
- [updated recovery guide](https://gta6ops.com/walkthrough/steal-vehicles-for-moses/)
- [Vice City Flamingos](https://gta6ops.com/collectibles/vice-city-flamingos-cards/)
- [Stick Ups candidate index](https://gta6school.com/en/stickups/)
- [GTA Best map directory](https://gtabest.com/gta-6/map/standout-vehicles)
- [Gomez at the Pet Cemetery](https://gtaculture.com/guides/gta-6-pet-cemetery-grayson)
- [GTA Culture bank roster](https://gtaculture.com/map/bank-jobs)
- [GTADB model](https://gtadb.io/gta-6/vehicles/flipside-enduro)
- [Map marker 000936](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_000936&type=meteorites)
- [Map marker 000938](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_000938&type=meteorites)
- [Map marker 000945](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_000945&type=meteorites)
- [Map marker 000948](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_000948&type=meteorites)
- [Map marker 001371](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_001371&type=meteorites)
- [Map marker 001372](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_001372&type=meteorites)
- [Map marker 001380](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_001380&type=meteorites)
- [Map marker 001381](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_001381&type=meteorites)
- [Map marker 001384](https://gtadb.net/gta-6-map/interactive/?category=collectibles&marker=IG6_001384&type=meteorites)
- [Ambergris Torlan](https://gtatown.com/garage/vehicles/ambergris-torlan)
- [Book Swaps](https://gtatown.com/collectibles/book-swaps)
- [Burning Cypher](https://gtatown.com/garage/vehicles/burning-cypher)
- [Flipside Enduro](https://gtatown.com/garage/vehicles/flipside-enduro)
- [GTA Town 29-marker style map](https://gtatown.com/collectibles/style-magazines)
- [GTA Town source audit](https://gtatown.com/locations/americas-next-top-hooker-card-beverly-card-americas-next-top-hooker-020)
- [GTA Town video index](https://gtatown.com/collectibles/knife-flights)
- [GTA Town](https://gtatown.com/garage/vehicles/brets-rebel)
- [Interdimensional Youga](https://gtatown.com/garage/vehicles/interdimensional-youga)
- [Lagoon Schafter](https://gtatown.com/garage/vehicles/lagoon-schafter)
- [Mount Kalaga area](https://gtatown.com/map?m=mount-kalaga)
- [Smokescreen Carbon RS](https://gtatown.com/garage/vehicles/smokescreen-carbon-rs)
- [Smokey Blue](https://gtatown.com/locations/styling-magazine-smokey-blue-make-up-gtab-003)
- [Status RSX](https://gtatown.com/garage/vehicles/status-rsx)
- [Un Extraño Rescate](https://gtatown.com/locations/un-extra-o-rescate-hamlet)
- [Heistbook hoop route](https://heistbook.com/map/basketball/)
- [HotWired vehicle sightings](https://hotwired.gg/)
- [Sandking acquisition](https://howtovideogame.com/gta-6-sandking-location/)
- [Insider Gaming](https://insider-gaming.com/)
- [Leonida Guide illustrated flamingo route](https://leonidaguide.com/guides/gta-6-cocaine-flamingo-locations)
- [Leonidex basketball route](https://leonidex.app/activities/basketball-hoops/)
- [Luxury watch directory](https://leonidex.app/collectibles/luxury-watches/)
- [Casanova watch](https://lootradar.net/loot/crowex-octane-kaleidoscope-rainbow-watch-casanova-island)
- [Chase rescue](https://lootradar.net/easter-eggs/furry-rescue-chase-fox-furry-dw-9)
- [Frampton bunker](https://lootradar.net/secrets/frampton-island-bunker-code-3612)
- [Freddie retest](https://lootradar.net/secrets/unlock-hurricanes-freddie-bunker-north-leonard-county)
- [relationship tip](https://lootradar.net/tips/open-car-door-for-lucia-relationship)
- [robot warehouse](https://lootradar.net/easter-eggs/decor-district-robot-doll-warehouse)
- [Nov 27 watch roundup](https://manofmany.com/entertainment/gaming/gta-6-watch-locations-real-world-inspirations)
- [87-marker Stick Ups directory](https://maps.tildrix.dev/en/gta-6/stores-to-stick-up)
- [Output Lag hunting](https://outputlag.com/guides/gta-6-hunting-bret-vogel/)
- [Rainbow Poodle](https://paradrew.com/en/gta-6/animals/rainbow-poodle/)
- [Moses delivery footage report](https://playtheorymedia.com/gta-6-moses-vehicle-jobs-payouts-condition-bonus/)
- [Raider King walkthrough](https://raiderking.com/gta-vi-all-magazines-books-and-comics-locations/)
- [GTA VI Explorer game-text roster](https://six.mics.dev/completion)
- [IGN-derived wildlife location comparison](https://sixsourced.com/q/all-animals-in-gta-6/)
- [Sweat School's source comparison](https://sweatschool.app/gta-6/collectibles/under-the-bridges/)
- [SweatSchool](https://sweatschool.app/gta-6/collectibles/americas-next-top-hooker-cards/)
- [VicePulse Nov 26 watch video index](https://vicepulse.org/t/gta6-luxury-watches-34-locations)
- [VicePulse route index](https://vicepulse.org/gta-6/collectibles/completion)
- [Meghan Silver](https://warppipes.com/en/gta-6/nine1nine-cards/n919-meghan-silver)
- [Vice City Narcos](https://warppipes.com/en/gta-6/vice-city-narcos-cards/)
- [Warp Pipes illustrated roster](https://warppipes.com/en/gta-6/magazines-books-comics/)
- [Lucia Pixie Cut](https://www.dexerto.com/wikis/gta-6/hairstyles/pixie-cut/)
- [Lumberjack](https://www.dexerto.com/wikis/gta-6/hairstyles/lumberjack/)
- [Mutton Chops](https://www.dexerto.com/wikis/gta-6/hairstyles/mutton-chops/)
- [Rose Buzz Cut](https://www.dexerto.com/wikis/gta-6/hairstyles/rose-buzz-cut/)
- [GTA6Walk bank tiers](https://www.gta6walk.com/map/bank-locations/)
- [AudaCity Sanchez](https://www.gtabase.com/gta-6/vehicles/audacity-sanchez)
- [Bret's Rebel](https://www.gtabase.com/gta-6/vehicles/brets-rebel)
- [GTABase model](https://www.gtabase.com/gta-6/vehicles/ambergris-torlan)
- [GTABase roster](https://www.gtabase.com/gta-6/strangers-missions/)
- [Sandblasted Cliffhanger](https://www.gtabase.com/gta-6/vehicles/sandblasted-cliffhanger)
- [Palm Underworld retailer table](https://www.gtavl.com/news/gta-6-unique-weapons/)
- [America's Next Top Hooker photographed roster](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/americas-next-top-hooker-cards)
- [Backyard Wrestling](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/bam-backyard-wrestling-cards)
- [ED Comics Universe](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/ed-universe-cards)
- [Legends of Ratface](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/legends-of-ratface-cards)
- [Liberty City Swingers](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/liberty-swingers-cards)
- [Nexzy Flamingos](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/vice-city-flamingos-cards)
- [Penetrators](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/liberty-city-penetrators-cards)
- [Right Wing](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/right-wing-americas-hero-cards)
- [Vice City Club de Fútbol](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/vice-city-club-de-futbol-cards)
- [Wrath](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/liberty-city-wrath-cards)
- [Gertrude player report](https://www.nitter.cf/arielsis/status/2124213435353477557)
- [Banshee](https://www.pcgamer.com/games/grand-theft-auto/gta-6-bravado-banshee-location/)
- [Bloodless Jugular](https://www.pcgamer.com/games/grand-theft-auto/gta-6-ocelot-bloodless-jugular-location/)
- [Infernus](https://www.pcgamer.com/games/grand-theft-auto/gta-6-pegassi-infernus-location/)
- [PC Gamer Missing Persons walkthrough](https://www.pcgamer.com/games/grand-theft-auto/gta-6-missing-persons-locations/)
- [PC Gamer vault guide](https://www.pcgamer.com/games/grand-theft-auto/gta-6-vault-how-to-open/)
- [Aquatic](https://www.powerpyx.com/gta-6-all-aquatic-animals/)
- [Birds](https://www.powerpyx.com/gta-6-all-birds/)
- [Fish roster](https://www.powerpyx.com/gta-6-all-fish-fishing/)
- [Gold Blammer](https://www.powerpyx.com/gta-6-yasmani-steal-the-gold-blammer-walkthrough/)
- [Hunting](https://www.powerpyx.com/gta-6-all-hunting-animals/)
- [Kenton sets](https://www.powerpyx.com/gta-6-all-kenton-sets-locations-search-the-dive-sites/)
- [Mammals](https://www.powerpyx.com/gta-6-all-mammals/)
- [Maritime Dispute](https://www.powerpyx.com/gta-6-maritime-dispute-stop-by-kentons-shop-walkthrough/)
- [Papa mission walkthrough](https://www.powerpyx.com/gta-6-quit-your-job-sell-your-house-help-papa-audacity-walkthrough/)
- [PowerPyx bridge route](https://www.powerpyx.com/gta-6-all-under-the-bridges-locations/)
- [PowerPyx complete hoop route](https://www.powerpyx.com/gta-6-all-basketball-hoop-locations/)
- [Reptiles and amphibians](https://www.powerpyx.com/gta-6-all-reptiles-amphibians/)
- [small-bank tips](https://www.powerpyx.com/gta-6-yasmanis-bank-jobs-walkthrough/)
- [three ATM targets](https://www.powerpyx.com/gta-6-yasmanis-atm-jobs-walkthrough/)
- [Backyard Wrestling](https://www.pushsquare.com/guides/gta-6-backyard-wrestling-card-locations)
- [Push Square illustrated styles](https://www.pushsquare.com/guides/gta-6-magazine-style-locations)
- [TheClick roster](https://www.theclick.gg/gta-6-americas-next-top-hooker-card-locations/)
- [ViceVaulted tracker](https://www.vicevaulted.com/tracker)
- [timestamped 12-card video index](https://www.weareplaystation.fr/communautes/gta-vi/astuces/wiki/gta-6-backyard-wrestling-all-12-collectible-card-locations)
- [WikiGTAVI watch directory](https://www.wikigtavi.com/map/luxury-watches)
- [PS5 Bank Jobs video](https://www.youtube.com/watch?v=NsH4EhW4mNo)
- [new Manatees video](https://youtu.be/4TtMroFZWRc)

**Additional collection references**

Additional collectible references: [GTA6 Maps cards](https://gta6-maps.net/categories/collectible-cards), [meteorites](https://gta6-maps.net/categories/meteorites), and [street art](https://gta6-maps.net/categories/street-art); [GTA6 GPS meteorites](https://gta6gps.com/map/game/meteorites). Named variants, artwork-number aliases and shared cave maps are labeled separately from not established search leads.

**Additional collection references**

Additional visual references: [Nexzy AHOL photo guides](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/gta-6-ahol-street-art), [GTA6Direct meditation locations](https://gta6direct.com/shared/collectibles/meditation-spots) and [GTA6GPS missing tourists](https://gta6gps.com/map/game/missing-tourists). Artwork photographs and numbered photo-guide links help identify objects at their existing locations; they are not individual GPS markers. [Nexzy armchair photographs](https://www.nexzyapp.com/games/grand-theft-auto-vi/guide/ahol-armchairs) cover all seven armchairs; [GTA6BUGS landmark maps](https://gta6bugs.com/map/vice-dale) provide additional location context.

## Wildlife and reading reconciliation (2026-11-27)

- Baseline: supplied cumulative Documentation and Collections full app archive. No upstream merge attempted; no new IDs allocated.
- GamesDB hunting and bird directories matched by exact name and category (61/61 and 60/60). Added concise identification/behavior clues; these are community-described in-game attributes, not fixed spawns or independently tested mechanics. Preserved all existing habitat reports, weapons and row indices. Source labels for weapon manufacturer differ across guides; no replacement made.
- GTA6Ops reading guide supplies shelf landmarks for all seven Book Swaps and reports the first and third Climbing the Cellerichain deliveries as alternate copies of existing publication IDs 1466 and 1462. The chapter-specific original copies remain missable; the alternates are not new credits. The guide shows Examine then Open, rather than merely visiting the shelf.
- Sources: https://gamesdb.gg/gta-6/wildlife/hunting; https://gamesdb.gg/gta-6/wildlife/birds; https://gta6ops.com/collectibles/magazines-books-comics/
- Bret decks 5–15, unlocated styles, unresolved watches, flamingos and meteorites remain incomplete. Reviewed Push Square, GTA6Direct and WikiGTAVI watch directory; no reliable full identity roster for these gaps. No new GPS references added.
- Firmware build and hardware testing not performed.

## Magazine roster and fishing reconciliation
- The guide reports 13 Jason styles and 15 Lucia styles. Full named rosters now appear in the Quick Guide. Six Jason and ten Lucia records are tracked; seven Jason and five Lucia styles remain guide-only. No new progress ID allocated: a complete live repository tree could not be retrieved for collision verification. The supplied cumulative 2.0.2 archive is the baseline. The video URLs were located but the videos could not be retrieved independently; directions are secondary-guide reports, not in-game tests.
- Mutton Chops matches the existing lead 4029 in name, location and illustrated room. Moved the ID to styles_jason.tsv, without changing the ID, links or save range. Added Dispatch source 31, region 8; target count 969. The original row is retained below for audit.
- Lilac-Brown 90s Beachy Waves is a hairstyle, not makeup. The reported hotel name for Pixie Cut differs (Y Hotel / Albany). District aliases for the Shards Buzz Cut, Hipster Mustache and Floral Bun need in-game confirmation.
- Tattoo names in the new source conflict with the previous presumed roster: Zombie Deer, Fairyland Forest Gnome, Men From Mars / Women From Venus, Vice City Monster Sculpture, and a Lovers’ Camp pair. They remain guide leads, not new progress IDs; existing paired unlocks and the 17-row list are not proof of a complete unique-design roster.
- Existing NFC link catalogs and progress ranges unchanged. Fishing source reports chapter-dependent lure inventory and two weight-based catch challenges; actual conditions not tested.
- The previous 100-update target was not met; priority was identity coverage, avoiding speculative or duplicated records. Firmware build and hardware testing not performed.

Original 4029 record (literal TSV):
```text
4029	Style - Mutton Chops (motel lead)	Watson Bay; Plaza Island Motel, fishing-themed room, table under lamp.	Reported Jason beard unlock. Confirm name against existing beard styles; not a distinct style count. The mapped motel corridor is to the right of reception; the map reports only one accessible room near Jim’s Mini Mart.\nCounty (reported area): Mariana.\nGTA Town identifies Plaza Island Motel as Mutton Chops; Dexerto shows a teal fishing-themed room, wooden table beneath lamp and $60 barber price. Same Watson Bay motel route is a strong candidate; verify WAiNK name.\nNamed source and room illustration agree on Mutton Chops at Plaza Island Motel. Prior unnamed motel pin is a likely match; check the acquired name before transferring completion credit.\nA second named map directory now labels this Watson Bay style Mutton Chops. Preserve this existing lead ID; do not add a second checklist entry for the same unlock.
```

- Fixed a pre-existing oversized Hunting 17–32 page (4,181 decoded bytes) by splitting it into two eight-species pages; all wildlife descriptions retained.

Previous guide records retained for reconciliation (literal TSV):
```text
Discovered Styles	text	Magazine Styles: scan with the phone, switch to Jason/Lucia for character-specific unlocks, and inspect private houses when clues point inside.\n\nScan style and tattoo magazines with WAiNK. Collect watches directly. Reported milestones: 10 watches unlock Move Time Forward; 20 unlock Pause Time of Day. 70 of 79 styles count toward 100%.\n\nVice City Hustle (Nov 26) reports that collectible watches unlock wardrobe accessories rather than fence proceeds. If all 45 other styles are collected, at least 25 of the 34 watches are still required to reach 70 styles. Missed gang-operation valuables may be recoverable on a later respawn; check the collection counter.\nPush Square: after scanning, buy the style at a salon or tattoo shop. Hair is under Magazine Styles; tattoo under Awards for the correct body part. Scan unlock does not require purchase for discovery credit.\n\nUnassigned style lead: Lucia Pixie Cut (Dexerto, Nov 26), Washington Beach near Y Hotel, tiled hot-tub terrace, magazine beside steps and striped towel. Separate named style; no new progress ID allocated. Scan unlocks purchase, not free application.\nNovember 26 illustrated guide refines Jason’s Square Goatee and Cowboy Horseshoe and Lucia’s Floral Bun, Tiger Eyes and Pop Star. The 79-style roster is still incomplete; alternate watch sites do not establish new identities.	0	0
New named style leads	text	Pixie Cut (Lucia): Washington Beach, by Y Hotel; tiled hot-tub terrace. WAiNK the magazine, then buy at salon for $62 (Dexerto Nov 26). Verify the new name before checking another style.\nCrowex Ambassador Sprunk: reported gated cabin village in northern Leonida; exact cabin and separate credit unknown.\nWaning Sands Drone Trial bedroom watch: GTA6GPS 918949; model unknown.\nVice City purple house: third-floor Crowex Octane Pluto.\nVice Beach morning: a dog on beach reportedly guides to a watch; model unknown.\nHamlet airport lost-and-found: black ceramic Ark Royal Ashore report; stay in front terminal.\nWaning Sands Ashore: bedroom dresser opposite bed.\nCapri Ambassador: upstairs TV stand. Capri Ashore Chrono: safe between bedrooms; compare Ashore safe naming.\nSunken yacht in Capri: reported safe watch. Compare existing dive sites; exact model unverified.\nThese are search leads, not newly assigned completion slots.\nSave-file key breakdown: The decoded save table lists 34 watch keys: 12 watchblancgiroux, 13 watchcrowex and 9 watchnovak. It also lists 7 female hair, 7 male hair, 8 makeup and 17 tattoo keys (39 magazine keys). The expected 45 magazine styles differ by six; Jason facial-hair slots are not separately named in this table. Do not infer ordinal-to-model assignments or treat this as a complete style-name roster.	0	0
Additional magazine style routes	text	Jason Lumberjack: Balsero near Kitty Litter Lab 3, trailer couch beside blanket; $90 at barber. Jason Rose Buzz Cut: nearby trailer living-room oval coffee table by gray couch; $85. Lucia Smokey Blue Makeup: Easy Inn motel pool enclosure, Port Gellhorn / North Gellhorn Hills; scan floor magazine. Jason Mutton Chops: existing motel lead 4029; $60. These named leads are not newly allocated checklist IDs. See README for illustrated source links.\nNew reported Lucia makeup: Cat Eyes (Orange Neon & Purple), Ocean Beach, near LTD Gas. A named map pin exists, but room and separate unlock credit remain not established. Pixie Cut now has a map anchor by Albany Hotel; compare the earlier Y Hotel terrace report. Lumberjack has a Salton RON area pin; compare the Balsero trailer. Smokey Blue map anchor is near Easy Inn Motel. Another unnamed Jason hair marker is near Salton RON; compare Rose Buzz Cut, but the name is not verified. Individual links in README.	0	0
```


## Hunting and activity reconciliation

- Baseline: GTA_VI_Companion_2.0.2_Style_Rosters_Full_App.zip. No live repository tree obtained; no new progress IDs assigned.
- GTA VI Explorer publishes 12 target messages and 12 named deck objectives but explicitly says order is inferred. First three correspond to existing named entries; golden fox/rattlesnake/armadillo corroborates the reported Deck 04 species, not its ordinal. Remaining eight complete combinations are new to the dedicated deck guide (some species appeared in regional leads). Title-to-message pairing is semantic. Keep all 15 tracked contracts unchanged; three requirement sets are missing.
- Large-game pickup instructions are based on reported extracted help text. Cal’s weights are records, not confirmed challenge thresholds. Alternative fishing and meditation descriptions are community search areas, not verified pins.
- Weapon menu ratings are configuration-sensitive. Existing discrepant ratings were not overwritten (IDs 415, 434, 3707, 435, 3688, 3767); check attachment configuration before reconciliation. D/A/H/R = damage, accuracy, handling, range.
- No additional NFC or GPS links, firmware changes, compilation or hardware testing.
- Edited catalog rows (including shared transport and checklist cross-references): wildlife.tsv: 24, bret_target_decks.tsv: 15, meditations.tsv: 11, special_weapons_operations.tsv: 5, special_weapons.tsv: 1, special_weapons_rewards.tsv: 6, race_challenges.tsv: 13, challenge_objectives.tsv: 12. Six new guide pages. Counts are not newly discovered collectibles.


## Weapon appearance and wildlife identification reconciliation

Existing IDs and displayed names were retained. The screenshot-derived weapon roster uses alternative 1922 and DW-9 spellings; conflicting older labels are retained as aliases until verified against the inventory. The eight reported unique-animal descriptions are not a verified mapping of all nine Snapmatic targets to the Legendary Hunter counter. No new IDs were allocated because the live authoritative repository could not be retrieved. Meteorite facility numbering and exterior scenery versus collectible credit remain unresolved; watch model roster remains incomplete. No new GPS links or new collectible identities. Source descriptions are reported, not hardware or in-game tested.

Changes: 71 weapon variants, 34 wildlife guide, 6 legendary animals, 6 challenge objectives, 1 guide pages.

- 403 Drug Mule KZ-59: Reported variant appearance: corroded finish.
- 405 Smuggler Gorse 425: Reported variant appearance: La Polilla Negra markings.
- 409 Soldier's Combat Knife: Reported variant appearance: old military-pattern blade.
- 413 Crabshack VF5: Reported variant appearance: blood staining.
- 419 Conspiracist Type 9: Reported variant appearance: cartoon artwork.
- 438 Deadringer 1992: Reported variant appearance: silver engraving.
- 439 Money Bag 1992: Reported variant appearance: engraved finish.
- 440 Cargo H&L .38: Reported variant appearance: case-hardened finish.
- 441 Couch Potato Mustang .357: Reported variant appearance: taped repairs.
- 3646 Cursed Knife: Reported variant appearance: unusual symbols.
- 3700 Martha's 1992: Reported variant appearance: antique styling.
- 3702 Swamp Bait Akulus: Reported variant appearance: custom grip.
- 3703 Double Cross Vatra: Reported variant appearance: heavy rust.
- 3704 Hellspawn Comshot 12: Reported variant appearance: flesh motif.
- 3705 Redneck W-22: Reported variant appearance: tire-tread pattern.
- 3707 Cruel Huntsman's SM-69: Reported variant appearance: woodgrain finish.
- 3711 Brontasaurus Bat: Reported variant appearance: dinosaur motif.
- 3712 Explorer's Knife: Reported variant appearance: diving blade.
- 3713 Tallaloko Knife: Reported variant appearance: decorated handle and occult inscription.
- 3727 Brainwasher 1922: Reported variant appearance: psychedelic finish.
- 3728 Gun Nut SMS-01: Reported variant appearance: patriotic wrap.
- 3750 Candy Suxxx Bat: Reported variant appearance: signature on bat.
- 3751 Brian's 1922: Reported variant appearance: worn finish.
- 412 La Polilla Negra VF-G1: Reported variant appearance: gold plating and insignia.
- 414 Kingfishers W-22: Reported variant appearance: swamp-pattern camouflage.
- 417 Cockroach Xtreme 556: Reported variant appearance: urban camouflage.
- 425 Clunker 556: Reported variant appearance: shortened rifle configuration.
- 426 Scrapper VF5C: Reported variant appearance: rough graffiti.
- 431 Kingfishers Akulus: Reported variant appearance: swamp camouflage and scope.
- 432 Chromium W-10: Reported variant appearance: chrome finish.
- 3623 Marabunta Grande KZ-59: Reported variant appearance: gold M7 engravings.
- 3624 Kolt & Associates Vatra: Reported variant appearance: graffiti and decals.
- 3625 Kolt & Associates 556: Reported variant appearance: worn finish.
- 3626 Marabunta Grande Type 9: Reported variant appearance: gold finish.
- 3627 Ride Free H&L .38: Reported variant appearance: textured finish.
- 3628 Final Chapter Shortstraw: Reported variant appearance: ornate engraving.
- 3629 Final Chapter KVGA-12: Reported variant appearance: Final Chapter markings.
- 3630 San4San K17: Reported variant appearance: urban camouflage.
- 3631 San4San Gorse 425: Reported variant appearance: rose-gold finish.
- 3632 PTT Youngin$ K17: Reported variant appearance: graffiti artwork.
- 3634 Guardia Brothers FRA: Reported variant appearance: Guardia markings.
- 3635 Guardia Brothers VF5: Reported variant appearance: pink camouflage.
- 3636 Hostile Super400: Reported variant appearance: graffiti wrap.
- 3638 GRX 556: Reported variant appearance: camouflage finish.
- 3747 Marabunta Grande Hobo: Reported variant appearance: fine engraving.
- 3674 Iron & Oak WCR-1: Reported variant appearance: custom grip.
- 3677 Moneymaker W-10: Reported variant appearance: gold barrel and pinstripes.
- 3678 Mossy Mediator: Reported variant appearance: forest camouflage.
- 3679 Fincredible Laird 350: Reported variant appearance: fish-scale pattern.
- 3681 The Silver 1992: Reported variant appearance: silver grip.
- 3684 Backdoor Hobo: Reported variant appearance: electrical tape repairs.
- 3685 Spangled Vatra: Reported variant appearance: US flag wrap.
- 3686 Woodhatch Longshot: Reported variant appearance: blue accents.
- 3687 Star Spangled 556: Reported variant appearance: flag pattern.
- 3689 Dazzler DQ-9: Reported variant appearance: camouflage finish.
- 3690 Honky Tonk Mustang .357: Reported variant appearance: patriotic decoration.
- 3691 Firebreak SM-69: Reported variant appearance: burnt-orange camouflage.
- 3692 Rogue Alpha DRX: Reported variant appearance: optic-equipped configuration.
- 3693 Nitepower AZ1200: Reported variant appearance: Black Eagle logos.
- 3694 Vice City Heathen: Reported variant appearance: Vice City wrap.
- 3695 Bruiser Super400: Reported variant appearance: wooden furniture.
- 3696 Basher Gorse 425: Reported variant appearance: worn finish.
- 3697 Nightmare KZ-59: Reported variant appearance: zombie-themed artwork.
- 3698 Jack Sheepe H&L .38: Reported variant appearance: Jack Sheepe branding.
- 3699 Duval Signature ES9: Reported variant appearance: Jason engraving on grip.
- 3730 Monty's 1992: Reported variant appearance: gold engraving.
- 3731 Caminos Signature K17: Reported variant appearance: Lucia name marking.
- 3748 Shack Attack W-14: Reported variant appearance: tropical colors.
- 3759 Furry DW-9: Reported variant appearance: furry artwork.
- 3767 Mister Mangrove Laird 350: Reported variant appearance: swamp camouflage.
- 3768 Francisco's LMG 6: Reported variant appearance: optic-equipped configuration.
- Blotched Tabby: Broad swirled coat markings rather than narrow stripes.
- Cream Longhair: Pale cream fur; distinguish from brown and orange longhairs.
- Ginger Longhair: Orange long coat; contrast with the short-coated tabbies.
- American Pit Bull Terrier: Stocky body and broad, tapering head.
- Catahoula Cur: Muscular body and angular head.
- Doberman Pinscher: Dark coat with tan markings; slimmer than a Rottweiler.
- French Bulldog: Large upright ears distinguish it from other flat-faced dogs.
- German Shepherd: Dense coat and elongated neck profile.
- Rottweiler: Black-and-tan coloring and broad build.
- Alpine Goat: Beard and horns.
- American Yorkshire Pig: Pink, rounded body.
- Chimpanzee: Research facilities are also a reported habitat; exact encounter unverified.
- Gulf Coast Sheep: Bare face and lower legs contrast with woolly body.
- Humpback Whale: Long flippers and knobby head.
- Orca: Distinct black-and-white body pattern.
- Rhesus Macaque: Pink face.
- Atlantic Goliath Grouper: Large mottled-brown body.
- Atlantic Sailfish: Tall dorsal sail and elongated bill.
- Atlantic Stingray: Smaller profile than the larger regional rays.
- Blue Land Crab: Blue shell.
- Bull Shark: Stout body.
- Giant Oceanic Manta Ray: Broad winglike fins.
- Koi: Bright mottled coloring.
- Leonida Stone Crab: Gray-brown shell.
- Moon Jellyfish: Translucent bell with short tentacles.
- North Atlantic Swordfish: Long swordlike bill.
- Nurse Shark: Barbels near the mouth.
- Spotted Eagle Ray: Long tail behind the spotted body.
- Tiger Shark: Striped body.
- Yellowtail Damselfish: Blue body and yellow tail.
- Gopher Tortoise: May retract into shell.
- Green Sea Turtle: Large hard-shelled turtle.
- Green Tree Frog: Prominent eyes and slender limbs.
- Southern Toad: May shelter in soft soil during daylight.
- 3716 Snapmatic Buck: Large antlers; reported aggressive behavior.
- 3717 Snapmatic Crocodile: Dark coloration; unusual protruding fangs.
- 3719 Snapmatic Wild Boar: Damaged tusks distinguish this animal from ordinary boars.
- 3720 Snapmatic Swamp Alligator: Scarring is another reported identifying feature.
- 3722 Snapmatic Coyote: Orange-gold coloration.
- 3724 Snapmatic Panther: Reported purple-toned coat.
- 3023 Exploration: Encyclopedia: Use the study/identify prompt; boats and aircraft can also contribute to vehicle discoveries. Check progress after each new identity.
- 3040 Shopping: Vehicle Modder: Inexpensive cosmetic changes are reported to count; check the challenge counter after purchase.
- 3044 Shopping: Stylishly Armed: Reported eligible changes include cosmetic weapon customization; verify progress on both weapon classes.
- 3061 Survival: Big Fish: Try offshore fishing with the medium saltwater lure; let the fish tire before reeling in.
- 3063 Survival: Catch of the Day: A challenge guide reports three catches each with small freshwater, small saltwater and medium saltwater lures. Other lure sizes exist; check the active challenge counter for the required set.
- 3069 Survival: Legendary Hunter: Eight named Unique animal descriptions are reported: Swamp Alligator, Black Bear, Wild Boar, Coyote, Crocodile, Buck, White Fox and Panther. Golf Course Alligator, Karkinos and Gang Panther remain separate tracked encounters; their credit toward this specific challenge is unverified.

## 2026-11-27 — Vehicle, mural and card reconciliation

- 30 existing catalog rows updated; two new read-only guide sections. No new progress IDs or GPS references. The 100-update target was not reached.
- AHOL: the complete 112-item numbered roster is already present. FindLeonida lists 125 markers including unnamed/generic markers; do not promote them to independent collection identities.
- GTABase meteorite search index showed 121 markers while the opened page reported 117 and exposed only the JavaScript map/comment section. Neither total is a confirmed unique collectible count.
- The latest public watch guide still leaves identities unresolved; Bret guide still does not establish all numbered requirements. Do not assign new IDs without the full live source.
- Git remote lookup for branch 420 failed because DNS resolution for github.com was unavailable; uploaded cumulative archive is the baseline.
- Gold Leroy Rook: one roundup reports $8,500 as an individual price, but the GTA6Heists evidence is a total pawn-shop offer, not a standalone sale. Preserve uncertainty.
- The Palm Underworld article describes the 200 discovered-vehicle target while Alcast distinguishes base-model and Standout counters. Do not treat 200 Standouts as mandatory.
- No physical game verification, firmware build, or hardware testing.

### Changed catalog records

- `128` Airgator Dr Sheehan's Airboat: Nearby Pelican Valley jet skis can be visited in the same trip; each requires separate identification. ([source](https://www.gtavl.com/news/gta-6-standout-bikes-boats-aircraft/))
- `169` Del Perro Midsummer Erode: The Bonanza Giant can also be scanned for the separate WAiNK landmark objective. ([source](https://www.gtavl.com/news/gta-6-standout-bikes-boats-aircraft/))
- `182` Lapwing Stolen Valor 300-H: Reported unlocked at the hangar; the airport is also indexed as Watson Bay Airport. ([source](https://www.gtavl.com/news/gta-6-standout-bikes-boats-aircraft/))
- `183` LCC Midnight Sun Avarus: Reported resale $2,475; registration $7,000. ([source](https://www.gtavl.com/news/gta-6-standout-bikes-boats-aircraft/))
- `184` LCC Monarch Avarus: Reported resale $5,390; registration $2,100. ([source](https://www.gtavl.com/news/gta-6-standout-bikes-boats-aircraft/))
- `186` Maibatsu MyWays Manchez: Reported resale $935; registration $2,700. ([source](https://www.gtavl.com/news/gta-6-standout-bikes-boats-aircraft/))
- `190` Maibatsu Tropical Manchez: Reported resale $2,090; registration $800. Southeast loading door is locked from outside. ([source](https://www.gtavl.com/news/gta-6-standout-bikes-boats-aircraft/))
- `192` Nagasaki Hung Carbon RS: Hung Carbos RS is an alternate spelling; check the scan name. ([source](https://www.gtavl.com/news/gta-6-standout-bikes-boats-aircraft/))
- `193` Nagasaki Rudolph Tao: Holiday House and the boat share a Christmas decoration theme. ([source](https://www.gtavl.com/news/gta-6-standout-bikes-boats-aircraft/))
- `228` Western Magma Cliffhanger: Reported resale $2,805; registration $9,400. ([source](https://www.gtavl.com/news/gta-6-standout-bikes-boats-aircraft/))
- `229` Western Searing Zombie Bobber: Reported resale $9,625; registration $3,750. ([source](https://www.gtavl.com/news/gta-6-standout-bikes-boats-aircraft/))
- `5222` Benefactor Lagoon Schafter: Reported four seats; container is locked. ([source](https://game-checklists.com/gta6/standout-vehicles-checklist/))
- `5223` Ubermacht Burning Cypher: Modern security reported; bring the key cloner if the scan requires it. ([source](https://game-checklists.com/gta6/standout-vehicles-checklist/))
- `5224` Grotti Status RSX: Reported key-cloner access; check recovery trucks and vehicle carriers around the circuit. ([source](https://game-checklists.com/gta6/standout-vehicles-checklist/))
- `5227` Bravado Bullion Gauntlet: Reported two-seat 1969 Gauntlet Custom with updated components. ([source](https://game-checklists.com/gta6/standout-vehicles-checklist/))
- `5228` Dundreary Beast Chino: Reported privacy and protective modifications distinguish this Chino. ([source](https://game-checklists.com/gta6/standout-vehicles-checklist/))
- `5230` Western Obsidian Sovereign: Search the upper SCOOP container above blue containers; use a tall vehicle as a climbing platform. ([source](https://game-checklists.com/gta6/standout-vehicles-checklist/))
- `5234` Bravado Interdimensional Youga: Reported two-seat 1974 Youga with psychedelic artwork. ([source](https://game-checklists.com/gta6/standout-vehicles-checklist/))
- `5235` Buckingham Lacewing Maverick: Reported four-seat Maverick. ([source](https://game-checklists.com/gta6/standout-vehicles-checklist/))
- `5238` Nagasaki Chrome Street Blazer: Reported chrome finish; look for a roadside cargo container. ([source](https://game-checklists.com/gta6/standout-vehicles-checklist/))
- `1392` Loophole Architecture: Use the apartment lobby elevator to reach the roof; aim the phone camera downward at the rainbow roof across the street. ([source](https://www.gtavl.com/news/gta-6-1010-murals/))
- `1393` Extraction Service: Take the lobby elevator to the roof and use the marked corner; use the camera, not a WAiNK scan. ([source](https://www.gtavl.com/news/gta-6-1010-murals/))
- `1394` You Signed the Terms & Conditions: Wait until the matching painted train is stopped at the station before photographing. ([source](https://www.gtavl.com/news/gta-6-1010-murals/))
- `1395` Compliance Theater: Take the elevator to the roof, then climb the radio tower to the sign. ([source](https://www.gtavl.com/news/gta-6-1010-murals/))
- `1396` Privatized Pains Socialized Gains: Use the mark beside the small parking lot; aim at the southeast corner of the public garage. ([source](https://www.gtavl.com/news/gta-6-1010-murals/))
- `2315` Grotti 1010 Cheetah: The reward garage is east of the airport beside Slator Towing. All five camera photos, not WAiNK scans, must register; free garage access is also reported. ([source](https://www.gtavl.com/news/gta-6-1010-murals/))
- `555` Leroy Rook (Gold): Night approach reported: back entrance, then low closet safe in the bedroom by the front door. Reported safe cash $178, separate from the card. Pawn Stash displayed $8,500 total collectible value, not an isolated card sale; treat $8,500 as a provisional upper bound. ([source](https://www.gta6heists.com/money/collectible-cards))
- `570` Leroy Rook (Silver): A filmed Hamlet Pawn sale corroborates the $6,000 Silver variant price. ([source](https://www.gta6heists.com/money/collectible-cards))
- `793` Victor Maravilla: An inventory screenshot corroborates the $20 Standard card value. ([source](https://www.gta6heists.com/money/collectible-cards))
- `1006` Thelma: A pawn-shop map screenshot reports $20 after this pickup; the illustrated tower approach uses stairs and two ladders. ([source](https://www.gta6heists.com/money/collectible-cards))

## 2026-11-27 — Tattoo, watch and restoration reconciliation
- Baseline: cumulative 2.0.2 Vehicle, Mural and Card full app. No new progress IDs; complete live repository unavailable because GitHub DNS resolution failed. No NFC or GPS catalog changes.
- Dexerto illustrated tattoo pages Nov 26 establish character/placement/price for nine previously under-described tracked designs. High Priestess route corroborates prior Push Square price; shared Humanatee/Seductive Mermaid prop is a common pickup, not independent magazine evidence. One Life One Love remains a guide-only design with paired magazine; no assignment to Wandering Cowboy/Cowgirl.
- Location conflicts retained: Beached Cargo Featherstone/Meerwunder versus Port Gellhorn; Freedom Raft Permit Keys versus Watson Bay/Southwind; Tee’d Off Dino Kelly patio versus Ambrosia/Frogswater. No existing map or progress entry relocated.
- Man of Many and DigitalNexus contain overlapping watch reports; not independent corroboration. Forest Fern cottage/Sprunk may match Tallaloko house or Ambrosia Ambassador; do not allocate distinct credit. Salton Domestobot Submerge report has no verified Ratface finish. GTABase map count is not equivalent to the reported 34 unique watch styles.
- Game Secret’s Wyman guide reports no final Deviant labor fee; prior guide records $1,000. Retain baseline estimate and warn player to verify payment prompt. Conflicting Mamba and Kit Car region descriptions were not used to relocate verified wrecks.
- Research did not resolve the remaining Bret deck numbers, complete 34-watch roster, or duplicate meteorite/flamingo identities. Additional IDs withheld; no collection declared complete. Firmware and gameplay testing not performed.

## Tattoo magazine roster reconciliation (2.0.3)
- The GTA Maps Leonida directory lists 17 named tattoo-magazine labels, six of them paired, for 23 design names. This is directory coverage, not verified game-counter completion. The 17 existing checklist records correspond to 12 named map labels plus the unresolved Stamped Tattoo record; paired designs occupy multiple existing records.
- Crosswalk: Backyard Wrestler Belt/Luchadora 1736/1737; Beached Cargo 5035; Circles of Hell Skull 2545; Glide or Die Hovercraft 1731; Graffiti Point 1728; Home Street Home 2428; Humanatee/Seductive Mermaid 1732/1733; Tee'd Off Dino 1735; Bridge to Enlightenment 5160; Freedom Raft 2427; Tower Tarot/High Priestess Tarot 1729/1730; Wandering Cowboy/Cowgirl 5199/5200. Stamped Tattoo 1734 is not a named directory label; preserve it pending unlock verification.
- Five guide-only labels: Even Death Can't Part Us/One Life, One Love; Fairyland Forest Gnome; Men From Mars/Women From Venus; Vice City Monster Sculpture; Zombie Deer. Existing lovers-camp lead 2543 may correspond to the first pair, but county and identity conflicts remain. Pet Cemetery 1281 is not a Zombie Deer completion slot. Correct the prior porch assumption: the magazine is reported inside Benson Rentals under a table; the cat sightings need not occur at night.
- Illustrated alternate locations remain provisional where they conflict with the existing pickup. The paired labels and displayed player tally (e.g. 2/17) do not prove two scan credits per magazine. No new checklist IDs or links allocated.
- The map directory also lists 125 numbered flamingo labels; static map text does not establish the coordinates or equivalence to existing IDs. Eight fixed alien meteorite labels plus a random marker do not establish a complete fragment roster. Bret contract sequence and 34-watch identity roster remain unresolved.
- Live RM repository retrieval failed with DNS resolution for github.com; no authoritative collision verification was possible. Existing IDs and catalog order retained; firmware compile, physical hardware and in-game testing not performed.

## Tattoo pickup and checklist reconciliation
- Baseline: supplied cumulative 2.0.3 full app. Dexerto's illustrated One Life, One Love page identifies both names from the same lovers-camp magazine; GTA Town and Jeffed place the existing lovers-camp marker in Lummox. Existing ID 2543 moved from location_leads.tsv to tattoos.tsv as one shared magazine checkmark, not two official credits. No new IDs. Its original URLs and stored progress key remain unchanged. County discrepancy retained. Dispatch source 33, regions Ambrosia/Other (mask 160), target count 970; local tattoo rows 18, style rows 52, leads 252. Official target 17 unchanged.
- GameSpot indexed text ties Men From Mars/Women From Venus to the Spaceship House yard, near two chairs and cooler; source full-text fetch rate-limited, so only the indexed location text used. Lead 4032 is not proven to match that exact magazine, so it was not repurposed.
- Vice Keys cites video of the blue container at water level beside Meerwunder for Beached Cargo. Preferred location changed to Featherstone; old Port Gellhorn claim and links retained as disputed. Hovercraft approach and separate curiosity scans clarified.
- Zombie Deer is Jason-only per the reported gameplay route. Benson Rentals office, not cemetery or drug pickup, unlocks the tattoo. The Stone Hill sign and meow are additional orientation clues.
- Stamped marker 1734 remains an independently indexed hidden-package lead with unknown actual tattoo/counter credit. Fairyland Forest Gnome remains a named map entry without accessible exact directions; no claim that the Fairy Lane curiosity is its pickup. Four labels remain guide-only: Mars/Venus, Fairyland Forest Gnome, Vice City Monster Sculpture and Zombie Deer. Do not use unrelated Curiosity IDs for tattoo progress.
- Public repository page accessible through web retrieval but full live tree could not be cloned (container GitHub DNS failure). New IDs withheld pending full-source collision verification. No link catalog changes, no firmware compile or in-game test.

## Tattoo completion audit — 2026-11-27
- Reopened the latest cumulative archive. All 17 named map labels still represented in the Quick Guide, 13 labels matched to existing checklist records, and 16 labels have reported pickup directions. No new named label or independent scan-credit verification was obtained. Four named labels still lack their own checklist entries; Fairyland Forest Gnome is the sole label without a usable written pickup route. The GTA Maps directory supplies a selectable label but no position or details in accessible static text.
- Checked the GTABase, GTA Town, GTA6GPS, Tildrix, CodexHQ, GTA VI Atlas, Push Square, Dexerto, PowerPyx, and player discussions for missing names and pickups. Most repeat established locations or offer unnamed map pins. Do not conflate the Fairy Lane red-house curiosity, ordinary 11:59 reading magazine, or other gnome props with the named tattoo.
- The broader indexed GameSpot article context explicitly places the Mars/Venus magazine at Spaceship House (Curiosity #6), not Deserted Home (#3); the short search excerpt merges unrelated headings. Existing ID 1300 remains a curiosity, and unnamed between-chairs ID 4032 remains a lead because GTA6GPS pin 918541 supplies no specific region or design. Gloriana Key pin 918633 already belongs to lead 2540; no new map references or IDs.
- New instructions: cat meow alone may trigger the encounter; cemetery visit/office-door attempt/sleep are reported recovery options; follow the cat to the altar after the scan for separate curiosity credit. Atlas specifies the northern shore of the southernmost Sandbars island, north of Belpoint. Source: GTA6.house ghost-cat guide and GTA VI Atlas tattoo guide. The indexed GameSpot article says the controller vibrates at the Spaceship House yard; midnight applies to the rooftop encounter, not an established tattoo requirement.
- Live RM branch 420 verification attempted again with git ls-remote; DNS resolution for github.com failed. No new IDs, reassignment, firmware changes, or GPS/NFC changes. No firmware compile, hardware or in-game testing.

## Tattoo acquisition follow-up — 2026-11-27
- The GTA Maps 45-style directory still lists Fairyland Forest Gnome without an accessible static marker location or pickup description. Searches of the latest GTABase, GTA Town, Tildrix, CodexHQ, Dexerto, GTA VI Atlas and community guides did not establish the missing route. No new magazine label or checklist identity was confirmed; 17 named labels, 16 reported pickup routes, 13 reconciled labels remain. The four guide-only identities and the unnamed Stamped marker remain unchanged.
- Tildrix WAiNK directory (Nov 27) explicitly lists Zombie Deer at the abandoned real-estate office, entry 125, and a readable ledger. This ordinal is a mutable directory index, not a progress ID. GTA6Bugs reports the Pay n Spray as an alternate cat sighting citing Game Rant; GTA6.house and Vice Keys describe the bait and bike shops. The Click suggests Jason's chest-design menu; price remains unknown. GTA6Walk reports Focus tracking and the final candle encounter from gameplay footage. These are reported gameplay details, not independent in-game testing.
- Leonida Map route places the unnamed under-bridge magazine and the named Bridge to Enlightenment marker 30 m apart; preserve both existing IDs 2544 and 5160 without asserting independent credit. GameSpot's indexed text also reports a magazine next to the Mermaid Display tank just south of the Catalan–Gloriana bridge. This supports comparing ID 2540 with 1732/1733, but no exact design is named in that excerpt. GameSpot full text remained unavailable; the prior Mars/Venus location is retained with its existing provenance. The Codex full page confirms the Monster Sculpture magazine is beneath Flamingo Parkway, not at the dome sculpture described in the following Van Dyke entry.
- Live RM app tree fetch returned a restricted-URL error; container DNS lookup for github.com returned no address. No new progress IDs or links. The previous cumulative ZIP is the editing baseline; no live merge, build, hardware test or in-game verification performed.

## Tattoo landmark and scan verification — 2026-11-27
- Lootmapped regional map lists approximate landmark distances for nine existing tattoo records (eight shared or separate magazine labels). These are supplementary textual clues, not GPS coordinates or independent pickup verification. The generic bridge and lovers-camp markers remain possible aliases. Sources: https://lootmapped.com/it/gta-6/mappa/ and https://lootmapped.com/pt-br/gta-6/mapa/.
- Codex gameplay guide explicitly reports Jason scanning Sunset Blush for Lucia; do not infer that every character-specific scan works with either character. The Monster Sculpture magazine is reported beside the table, not necessarily on top of it. Source: https://codexhq.gg/gta-vi/collectibles/.
- GTA6 Notebook describes post-prologue tattoo availability, bank-account payment indicators and removal fees. These are redemption mechanics, not proof of magazine credit. Source: https://gta6notebook.com/guides/where-to-get-tattoos-in-gta-6/.
- The named Fairyland Forest Gnome marker remains visible in https://www.gta-maps.com/gta-6/leonida, but searches of map, tattoo and gameplay guides did not establish its exact position or pickup route. No new collectible identity or independent completion slot was confirmed. The four guide-only labels remain unassigned. The live 420 app tree and GitHub contents API were inaccessible; no authoritative collision check or new progress ID allocation was possible.
- Static validation: preserve existing file inventory, collection IDs, ordering and link catalogs; no firmware build or in-game test performed.

## Watch and card location reconciliation — 2026-11-27
- Tattoo completion remains at 17 reported labels, 16 reported written pickup routes, and 13 reconciled labels. Search of GTA Maps, GTABase, GTA VI Atlas, GTA6Wiki and other indexed guides still does not disclose the Gnome pickup. The Fairyland Forest 11:59 publication is unrelated. No new ID or independent tattoo credit was verified.
- GTABase currently lists 36 watch markers, not 36 unique models. GTA6 Maps lists 31 locations; WikiGTAVI lists 25. Many repeat or conflict with existing records. GTABase adds solo-play qualification for the beach dog, a return-if-absent VR NPC tip, Ratface placement between bags and couches, and a reported Domestobot compartment reward. GTA6 Maps adds approximate landmark distances; these are not exact coordinates. Sources: https://www.gtabase.com/gta-6/map/?feature=luxury-watch and https://gta6-maps.net/categories/luxury-watches. The exterior pipe approach comes from https://gta6.free/secrets/gta-6-luxury-watch-locations. The Novak room clue is from https://www.wikigtavi.com/map/luxury-watches. Existing ambiguous IDs remain leads.
- LorenZone's illustrated card directory supplies extra pickup clues for 1064, 1067, 1075, 1114 and 1115. In particular, the open-crate report for 1067 conflicts with the book-exchange ledge; retain both rather than replace the prior location. Source: https://lorenzone.fr/blogs/news/gta-6-collectible-card-checklist-images-locations. No additional GPS links were added.
- Bret's later contract sequence is still not verified: https://gta6-help.com/en/gta-6/animals/bret-hunting-target-decks/ documents the first three only. Existing reported later text combinations retained unchanged.
- Baseline: GTA_VI_Companion_2.0.3_Tattoo_Landmarks_Full_App.zip. GitHub DNS lookup failed during git ls-remote, so the latest live RM tree was not retrieved and no IDs were allocated. No in-game, firmware compile or hardware test performed.


## Catalog language and cross-reference audit

All 140 TSV files were parsed; structural and link tables were excluded from prose rewriting. No new IDs or GPS/NFC links were assigned. Existing names, codes, row order and controller sequences were preserved. This is an automated consistency audit with targeted corrections, not a full independent gameplay fact-check.

- Distinct factual/cross-reference enhancements: 29. Editorially changed rows: 2480 across 84 TSV files (overlap possible). The 500-substantial-update goal was not met; editorial changes are not counted as research discoveries.
- New hunting-area leads: GTAMap.io (community directory). Fairyland Forest Gnome remains unresolved; the 11:59 pin is a reading magazine, not a tattoo. No independent live-repository collision check was possible.
- Reported resale source: GTA6Resell (existing reference); exact named/graded matches only.
- 959 Beverly (Gold) [reported]: $2,700
- 1167 Immigrintasma (Red): $125

### Moved internal metadata and corrected labels
- `basketball_gps.tsv` 4438: nArea sweep (Key Lento): Standout Vehicles - Imponte Ruiner Turbo (ID 177).
- `basketball_gps.tsv` 4480: Ear Web Buzz Cut (ID 3083)
- `bridges_leonard.tsv` 585: Area sweep (Belville): Standout Vehicles - Nagasaki Hung Carbos RS (ID 192).
- `cards_11.tsv` 915: nArea sweep (Belville): Standout Vehicles - Nagasaki Hung Carbos RS (ID 192).
- `easter_eggs.tsv` 4199: nArea sweep (Moreau): Standout Vehicles - Bravado Bison 1800 (ID 137).
- `landmarks.tsv` 1242: nArea sweep (Riquezas Keys): Cards / America's Next Top Hooker - Dominant (ID 959).
- `optional_missions.tsv` 1407: nArea sweep (Key Lento): Basketball Hoops - Key Lento - Three Sheets Liquor (ID 4437).
- `optional_missions.tsv` 1409: nArea sweep (Key Lento): Standout Vehicles - Imponte Ruiner Turbo (ID 177).
- `publications.tsv` 2429: nArea sweep (Hamlet): Lucia Styles - Lucia Buzz Cut (ID 3083).
- `special_weapons.tsv` 438: nArea sweep (Moreau): Standout Vehicles - Bravado Bison 1800 (ID 137).
- `stickup_leads.tsv` 3950: nArea sweep (Key Lento): Basketball Hoops - Key Lento - Three Sheets Liquor (ID 4437).
- `watches.tsv` 2424: nArea sweep (Key Lento): Standout Vehicles - Imponte Ruiner Turbo (ID 177).
- `cards_13.tsv` 992 / Vicki: Card Hunt (Nov 26 reconciliation): 3 guide reports for this standard card. The directory reports player confirmation at Starlet Motel; collect before Chapter 2 ends. The alternate Southside copy remains reported, not independently verified.
- `cards_13.tsv` 993 / Mario: Card Hunt (Nov 26 reconciliation): 2 guide reports for this standard card.
- `cards_13.tsv` 994 / Harley: Card Hunt (Nov 26 reconciliation): 4 guide reports for this standard card.
- `cards_13.tsv` 995 / Cyrus: Card Hunt (Nov 26 reconciliation): 2 guide reports for this standard card.
- `cards_13.tsv` 996 / Amber: Card Hunt (Nov 26 reconciliation): 3 guide reports for this standard card.
- `cards_13.tsv` 997 / Lance: Card Hunt (Nov 26 reconciliation): 2 guide reports for this standard card.
- `cards_13.tsv` 998 / Crystal: Card Hunt (Nov 26 reconciliation): 2 guide reports for this standard card.
- `cards_13.tsv` 999 / Tracy: Card Hunt (Nov 26 reconciliation): 4 guide reports for this standard card.
- `cards_13.tsv` 1000 / Nevaeh: Card Hunt (Nov 26 reconciliation): 4 guide reports for this standard card.
- `cards_13.tsv` 1001 / Kandi: Card Hunt (Nov 26 reconciliation): 2 guide reports for this standard card.
- `cards_13.tsv` 1002 / Perla: Card Hunt (Nov 26 reconciliation): 2 guide reports for this standard card.
- `cards_13.tsv` 1003 / Lucky: Card Hunt (Nov 26 reconciliation): 2 guide reports for this standard card.
- `cards_13.tsv` 1004 / Daisy: Card Hunt (Nov 26 reconciliation): 2 guide reports for this standard card.
- `cards_13.tsv` 1005 / Jason: Card Hunt (Nov 26 reconciliation): 2 guide reports for this standard card. The two-guide compilation reports availability after a Chapter 2 mission; check reopening text if inaccessible.
- `cards_13.tsv` 1006 / Thelma: Card Hunt (Nov 26 reconciliation): 3 guide reports for this standard card. Three-guide compilation favors the top Badger R&D control room; look for the TV displaying No Signal.
- `cards_13.tsv` 1007 / Nicole: Card Hunt (Nov 26 reconciliation): 3 guide reports for this standard card.
- `cards_13.tsv` 1008 / Chip: Card Hunt (Nov 26 reconciliation): 3 guide reports for this standard card. Three-guide compilation favors the Kingston Rd bathroom; retain the bedroom as an alternate report.
- `cards_13.tsv` 1009 / Cleo: Card Hunt (Nov 26 reconciliation): 3 guide reports for this standard card.
- `cards_14.tsv` 1032 / Jada Watts (Silver): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1033 / Jemila (Pink): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1034 / Kadisha (Pink): Card Hunt directory: 4 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1035 / Kadisha (Deep Red): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1036 / Kelly (Purple): Card Hunt directory: 4 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1037 / Vanessa (Silver): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1038 / Christel (Deep Red): Card Hunt directory: 4 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1039 / Christel (Pink): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1040 / Monali$a (Bronze): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1041 / Brianna Blue (Deep Red): Card Hunt directory: 4 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1042 / Christel (Purple): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1043 / Pricilla Pace (Gold): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1044 / Malena (Deep Red): Card Hunt directory: 4 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1045 / Zaria "Ri Ri" Luckett (Bronze): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1046 / Lexi Campbell (Silver): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1047 / Jemila (Purple): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1048 / Jemila (Deep Red): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1049 / Vanessa (Gold): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1050 / Malena (Purple): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1051 / Kelly (Pink): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1052 / Jada Watts (Gold): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1053 / Kadisha (Purple): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1054 / Zaria "Ri Ri" Luckett (Silver): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1055 / Jada Watts (Bronze): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1056 / Vanessa (Bronze): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1057 / Lexi Campbell (Bronze): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1058 / Malena (Pink): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1059 / Pricilla Pace (Bronze): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1060 / Brianna Blue (Pink): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1061 / Lexi Campbell (Gold): Card Hunt directory: 3 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1062 / Kelly (Deep Red): Card Hunt directory: 3 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1063 / Brianna Blue (Purple): Card Hunt directory: 3 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1064 / Monali$a (Gold): Card Hunt directory: 3 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1065 / Monali$a (Silver): Card Hunt directory: 3 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1066 / Zaria "Ri Ri" Luckett (Gold): Card Hunt directory: 3 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_14.tsv` 1067 / Pricilla Pace (Silver): Card Hunt directory: 3 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1072 / Amie (Pink): Card Hunt directory: 3 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1073 / Lenora (Deep Red): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1074 / Serena (Silver): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1075 / Jesenia (Silver): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1076 / Julia (Silver): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1077 / Clarissa (Gold): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1078 / Lenora (Purple): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1079 / Louise (Bronze): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1080 / Clarissa (Bronze): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1081 / Louise (Gold): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1082 / Julia (Gold): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1083 / Amie (Purple): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1084 / Lenora (Pink): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1085 / Meghan (Bronze): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1086 / Meghan (Gold): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1087 / Amie (Deep Red): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1088 / Georgia (Pink): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1089 / Jesenia (Bronze): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1090 / Braelynn (Pink): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1092 / Julia (Bronze): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1093 / Louise (Silver): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1094 / Chrissie (Purple): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1095 / Georgia (Deep Red): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1096 / Lavinia (Pink): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1097 / Serena (Bronze): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1098 / Braelynn (Purple): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1099 / Lavinia (Purple): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1100 / Chrissie (Deep Red): Card Hunt directory: 2 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1101 / Serena (Gold): Card Hunt directory: 4 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1102 / Chrissie (Pink): Card Hunt directory: 3 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1103 / Clarissa (Silver): Card Hunt directory: 3 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1104 / Braelynn (Deep Red): Card Hunt directory: 3 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1105 / Lavinia (Deep Red): Card Hunt directory: 3 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1106 / Jesina (Gold): Card Hunt directory: 3 guide reports for this name/color; report count is not independent gameplay verification.
- `cards_15.tsv` 1107 / Georgia (Purple): Card Hunt directory: 3 guide reports for this name/color; report count is not independent gameplay verification.
- `gang_operations.tsv` 443 / Fishing Shacks: Decoded operation owner key: 0x2e7a0f25; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 444 / Sunrise RV Park: Decoded operation owner key: 0x96c8a5c5; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 445 / Manatee Motel: Decoded operation owner key: 0x0043448f; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 446 / Kingpin Bowling: Decoded operation owner key: 0xab25ee93; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 447 / June Warehouse: Decoded operation owner key: 0x3953cce8; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 448 / La Cascara Motel: Decoded operation owner key: 0xd07a0139; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 449 / Brooks Boatworks: Decoded operation owner key: 0x56e1500e; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 450 / Stash House: Decoded operation owner key: 0x4a01380e; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 451 / M7 Compound: Decoded operation owner key: 0x8e304ce4; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 452 / Weed Grow: Decoded operation owner key: 0x2c2805fa; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 453 / Palmer Fishing Warehouse: Decoded operation owner key: 0xdfbba237; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 454 / Watson Bay Safehouse: Decoded operation owner key: 0x70e97b95; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 455 / Farm Fix Meth Lab: Decoded operation owner key: 0x43cbea22; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 456 / Biker Hideout: Decoded operation owner key: 0x06f093e8; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 457 / Hog Stars Garage: Decoded operation owner key: 0x9571600d; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 458 / Irons Building Supply: Decoded operation owner key: 0x7bdf2ca6; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 459 / Sound4Sound Studio: Decoded operation owner key: 0xae66d898; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 460 / La Perle Trap House: Decoded operation owner key: 0x67370147; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 461 / Illegal Sneaker Trade: Decoded operation owner key: 0x8d415898; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 462 / JanJak's Garage: Decoded operation owner key: 0x0199cf00; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 463 / Parlor Apartments: Decoded operation owner key: 0x0c5eab74; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 464 / Southside Trap House: Decoded operation owner key: 0x889f3695; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 465 / Kamar Devon Community Center: Decoded operation owner key: 0xcbc14f15; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 466 / Saber Shipping Yard: Decoded operation owner key: 0xf7cab3c1; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 467 / Casa Guardia: Decoded operation owner key: 0x2163727e; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 468 / Saber Shipping Facility: Decoded operation owner key: 0xae6567c4; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 469 / Exotic Animals Front: Decoded operation owner key: 0xca5c31e9; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 470 / Mill Station Radar Base: Decoded operation owner key: 0xc6168629; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 471 / Industrial Weed Grow: Decoded operation owner key: 0x4b3cabc3; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 472 / Slator Towing Inc: Decoded operation owner key: 0x28173bc2; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 473 / Leonida Carrier Warehouse: Decoded operation owner key: 0x5fe3c3ea; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 474 / Cigar Import Front: Decoded operation owner key: 0xfb08eb6e; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 475 / Chatfield Storage & Logistics: Decoded operation owner key: 0xc41c3def; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 476 / Ocean Beach Lab: Decoded operation owner key: 0x865ff13b; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 477 / Vespucci Mansion: Decoded operation owner key: 0x4058221e; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 478 / Gas Station Meth Front: Decoded operation owner key: 0xaac2bafb; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 479 / Walker Farm: Decoded operation owner key: 0xe1be0096; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 480 / Backroom Weed Front: Decoded operation owner key: 0x7fc09fac; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.
- `gang_operations.tsv` 481 / Carter Mining Boathouse: Decoded operation owner key: 0xd8e66f3b; included in the 39-operation completion roster (NotHGM). External identifier, not app progress ID.

### Archived navigation cross-reference IDs

The following mappings record the original internal ID annotations removed from player-facing descriptions. IDs are not in-game numbering.

- `ahol_pieces.tsv`: 1920 → 1078; 1921 → 743; 1922 → 855; 1923 → 727; 1924 → 134; 1925 → 964; 1926 → 770; 1927 → 233; 1928 → 1490; 1929 → 806; 1930 → 763; 1931 → 762; 1932 → 1331; 1933 → 561; 1934 → 782; 1936 → 819; 1938 → 172; 1939 → 1048; 1940 → 1085; 1941 → 1394; 1942 → 608; 1943 → 1003; 1944 → 1001; 1945 → 166; 1946 → 574; 1947 → 602; 1948 → 233; 1949 → 1079; 1950 → 883; 1951 → 883; 1952 → 1187; 1953 → 1187; 1954 → 803; 1955 → 650; 1956 → 552; 1957 → 1049; 1958 → 844; 1959 → 1345; 1960 → 649; 1962 → 1392; 1963 → 1049; 1964 → 1147; 1965 → 835; 1966 → 1396; 1967 → 724; 1968 → 593; 1969 → 812; 1970 → 1346; 1971 → 881; 1972 → 1216; 1973 → 821; 1974 → 189; 1975 → 1132; 1976 → 632; 1977 → 1348; 1978 → 790; 1979 → 603; 1980 → 1356; 1981 → 770; 1982 → 2301; 1983 → 1317; 1985 → 1154; 1986 → 1085; 1987 → 1216; 1988 → 791; 1989 → 1248; 1990 → 964; 1991 → 695; 1992 → 574; 1993 → 600; 1994 → 851; 1995 → 884; 1996 → 1121; 1997 → 2305; 2000 → 658; 2001 → 166; 2002 → 1082; 2003 → 841; 2004 → 652; 2005 → 745; 2006 → 1033; 2007 → 1037; 2008 → 723; 2009 → 778; 2010 → 1125; 2011 → 1393; 2012 → 1249; 2013 → 661; 2014 → 890; 2015 → 572; 2016 → 524; 2017 → 572; 2018 → 1305; 2019 → 1222; 2020 → 1079; 2021 → 768; 2022 → 690; 2023 → 1217; 2024 → 762; 2025 → 998; 2026 → 1216; 2027 → 525; 2028 → 1119; 2031 → 724
- `bank_vaults.tsv`: 496 → 575; 497 → 514; 498 → 560; 499 → 563; 500 → 491; 501 → 492; 502 → 491; 503 → 493
- `base_jumps.tsv`: 2038 → 1019; 2039 → 1989; 2040 → 1956; 2041 → 659; 2042 → 565; 2043 → 514; 2044 → 887; 2045 → 650; 2046 → 822; 1522 → 565; 1523 → 1992; 1525 → 1334; 1526 → 1188; 1527 → 914; 1528 → 1022; 1529 → 514; 1530 → 1189; 1531 → 1190; 1532 → 1189; 1533 → 872; 1534 → 1921; 1535 → 830; 1483 → 681
- `basketball_gps.tsv`: 4410 → 840; 4413 → 507; 4415 → 1121; 4420 → 1583; 4422 → 809; 4423 → 845; 4424 → 2352; 4426 → 1045; 4428 → 872; 4429 → 887; 4431 → 840; 4433 → 832; 4434 → 553; 4435 → 1006; 4436 → 1220; 4437 → 1072; 4438 → 177; 4439 → 1107; 4440 → 230; 4441 → 1184; 4442 → 1674; 4443 → 154; 4444 → 203; 4445 → 599; 4446 → 2475; 4447 → 154; 4448 → 203; 4449 → 599; 4450 → 2475; 4451 → 879; 4452 → 1158; 4453 → 613; 4454 → 917; 4455 → 689; 4456 → 931; 4457 → 932; 4458 → 1144; 4459 → 1160; 4460 → 2494; 4461 → 873; 4462 → 2495; 4463 → 2496; 4464 → 3615; 4465 → 725; 4466 → 725; 4467 → 494; 4468 → 968; 4469 → 725; 4470 → 725; 4471 → 1170; 4472 → 2302; 4473 → 1156; 4474 → 180; 4475 → 941; 4476 → 1156; 4477 → 1007; 4478 → 1116; 4479 → 713; 4480 → 3083; 4481 → 713; 4482 → 2344; 4483 → 718; 4484 → 718; 4485 → 221; 4486 → 885; 4487 → 885; 4488 → 144; 4489 → 1098; 4490 → 1178; 4491 → 2507; 4499 → 1117; 4500 → 1130; 4501 → 756; 4502 → 1586
- `book_swaps.tsv`: 1488 → 682; 1489 → 1115; 1490 → 522; 1491 → 1477; 1492 → 651; 1493 → 612; 1494 → 163
- `bridges_kelly.tsv`: 1892 → 2393; 1893 → 535; 1899 → 820; 1900 → 520; 1901 → 142; 1906 → 2329; 1907 → 2332; 1909 → 942; 1910 → 133; 1911 → 2309; 1915 → 853; 1916 → 931; 1918 → 928; 1919 → 820; 538 → 926; 542 → 1094; 547 → 516; 549 → 1090; 576 → 197; 577 → 531; 578 → 2309; 583 → 1090
- `bridges_leonard.tsv`: 585 → 192; 586 → 518; 587 → 194; 588 → 518; 589 → 533; 590 → 555; 591 → 646; 617 → 555; 619 → 838; 625 → 519; 627 → 976; 628 → 977; 629 → 781; 669 → 556; 670 → 976; 671 → 976
- `bridges_lummox.tsv`: 699 → 1476; 700 → 1476; 701 → 956; 702 → 170; 705 → 171; 707 → 847; 709 → 970; 710 → 919; 737 → 439
- `bridges_mariana.tsv`: 1855 → 1035; 1856 → 2358; 1857 → 409; 1859 → 864; 1860 → 1083; 1861 → 865; 1863 → 208; 1865 → 1159; 1867 → 208; 1868 → 920; 1869 → 867; 1870 → 605; 1873 → 158; 1874 → 163; 1875 → 179; 1876 → 899; 1879 → 159; 1880 → 686; 1882 → 165; 1884 → 739; 1891 → 569
- `bridges_vice_dale.tsv`: 1794 → 1467; 1795 → 965; 1797 → 1081; 1798 → 1131; 1799 → 886; 1800 → 1023; 1801 → 739; 1807 → 728; 1810 → 570; 1811 → 1317; 1813 → 1181; 1817 → 559; 1818 → 1211; 1819 → 2318; 1821 → 1164; 1822 → 1030; 1823 → 1023; 1824 → 656; 1825 → 638; 1826 → 783; 1828 → 1164; 1829 → 1957; 1831 → 530; 1832 → 1039; 1833 → 685; 1835 → 1997; 1838 → 530; 1839 → 1186; 1840 → 1661; 1841 → 694; 1844 → 1023; 1847 → 1018; 1848 → 766
- `card_pickups.tsv`: 4096 → 1644; 4098 → 2339; 4099 → 926; 4100 → 4473; 4101 → 5160; 4102 → 2339; 4103 → 2339; 4104 → 227; 4105 → 1774; 4106 → 406; 4107 → 902; 4120 → 941; 4121 → 2428; 4122 → 902; 4123 → 902; 4124 → 902; 4125 → 4436; 4126 → 406; 4127 → 902; 4128 → 402; 4129 → 902; 4130 → 406; 4131 → 4435; 4132 → 232; 4134 → 902; 4135 → 902; 4136 → 1313; 4138 → 1952; 4141 → 1015; 4142 → 2508; 4143 → 128; 4147 → 2347; 4148 → 1613; 4149 → 2429; 4150 → 2344; 4152 → 1010; 4154 → 1304; 5031 → 168; 5032 → 2306
- `cards_01.tsv`: 512 variants → 528, 529; 513 variants → 531, 532; 514 variants → 534, 535; 517 variants → 523, 524; 518 variants → 520, 521; 519 variants → 525, 526; 520 variants → 518, 521; 521 variants → 518, 520; 523 variants → 517, 524; 524 variants → 517, 523; 525 variants → 519, 526; 526 variants → 519, 525; 528 variants → 512, 529; 529 variants → 512, 528; 531 variants → 513, 532; 532 variants → 513, 531; 534 variants → 514, 535; 535 variants → 514, 534
- `cards_02.tsv`: 552 → 1956; 553 → 1712; 554 → 1650; 554 variants → 571, 572; 555 → 586; 555 variants → 569, 570; 556 → 625; 557 → 175; 558 → 940; 558 variants → 559, 560; 559 → 1817; 559 variants → 558, 560; 560 → 858; 561 → 1933; 562 → 1315; 563 → 1026; 564 → 1230; 564 variants → 565, 566; 565 → 2313; 565 variants → 564, 566; 566 → 195; 567 → 221; 567 variants → 552, 568; 568 → 1682; 568 variants → 552, 567; 569 → 2347; 569 variants → 555, 570; 570 → 3618; 570 variants → 555, 569; 571 → 1952; 571 variants → 554, 572; 572 → 1959; 572 variants → 554, 571; 573 variants → 574, 575; 574 → 1946; 574 variants → 573, 575; 575 → 744
- `cards_03.tsv`: 594 → 4203; 594 variants → 605, 606; 595 → 910; 596 variants → 603, 604; 597 variants → 609, 615; 598 → 1478; 599 → 154; 600 → 1993; 601 → 205; 601 variants → 598, 602; 602 → 1947; 602 variants → 598, 601; 603 → 2015; 603 variants → 596, 604; 604 variants → 596, 603; 605 → 1870; 606 → 933; 606 variants → 594, 605; 607 → 2359; 608 → 1930; 609 → 950; 609 variants → 597, 615; 610 → 986; 611 variants → 593, 610; 612 → 1493; 612 variants → 599, 613; 613 → 4453; 613 variants → 599, 612; 615 variants → 597, 609
- `cards_04.tsv`: 633 variants → 634, 638; 635 variants → 642, 643, 644, 645; 636 → 193; 637 → 158; 637 variants → 653, 654; 638 → 2330; 639 → 1252; 639 variants → 640, 641; 640 → 1251; 641 → 1523; 641 variants → 639, 640; 642 → 824; 643 → 741; 644 → 3713; 644 variants → 635, 642, 643, 645; 645 → 196; 645 variants → 635, 642, 643, 644; 646 → 591; 646 variants → 647, 648; 647 → 1300; 647 variants → 646, 648; 648 → 1958; 648 variants → 646, 647; 649 → 1960; 649 variants → 650, 651; 650 → 1955; 650 variants → 649, 651; 651 → 1492; 651 variants → 649, 650; 652 → 745; 653 variants → 637, 654; 654 → 1326; 654 variants → 637, 653; 655 → 1285; 656 → 1824; 656 variants → 655, 657; 657 → 1301; 658 → 2000; 658 variants → 659, 660; 659 → 823; 659 variants → 658, 660; 660 variants → 658, 659; 661 → 2013
- `cards_05.tsv`: 674 → 484; 676 → 482; 677 → 133; 677 variants → 678, 679; 678 → 944; 678 variants → 677, 679; 679 → 1320; 680 → 1274; 681 → 1526; 681 variants → 682, 683; 682 → 1488; 683 → 188; 683 variants → 681, 682; 684 → 209; 685 → 1817; 685 variants → 684, 686; 686 → 868; 686 variants → 684, 685; 687 → 1491; 687 variants → 675, 688; 688 → 2493; 688 variants → 675, 687; 689 → 4455; 690 → 1926; 690 variants → 674, 689; 691 → 1794; 692 → 194; 692 variants → 691, 693; 693 → 168; 694 → 1839; 695 → 738
- `cards_06.tsv`: 712 → 1474; 713 → 505; 714 → 831; 716 → 1644; 717 → 1612; 718 → 4483; 718 variants → 714, 731; 719 → 1242; 720 → 1477; 721 → 1346; 721 variants → 712, 713; 722 → 824; 723 → 2008; 723 variants → 716, 724; 724 → 790; 724 variants → 716, 723; 725 → 4465; 726 → 1924; 727 → 1923; 727 variants → 728, 729; 728 → 1807; 728 variants → 727, 729; 729 → 142; 729 variants → 727, 728; 730 variants → 719, 720; 731 → 4434; 732 → 949; 732 variants → 715, 733; 733 variants → 715, 732; 734 → 190; 735 → 4188
- `cards_07.tsv`: 752 → 2327; 754 → 988; 755 → 4172; 756 → 1250; 757 → 2027; 757 variants → 753, 758; 758 → 1969; 759 → 1251; 760 → 2312; 761 → 818; 762 → 2024; 762 variants → 763, 764; 763 → 1930; 763 variants → 762, 764; 764 → 157; 764 variants → 762, 763; 765 → 1647; 765 variants → 766, 767; 766 → 1346; 766 variants → 765, 767; 767 → 1654; 767 variants → 765, 766; 768 → 2021; 768 variants → 769, 770; 769 → 950; 769 variants → 768, 770; 770 → 777; 770 variants → 768, 769; 771 variants → 754, 756; 772 → 175; 773 → 986; 773 variants → 774, 775; 774 → 1488; 775 variants → 773, 774
- `cards_08.tsv`: 794 → 617; 796 → 179; 796 variants → 794, 804; 797 → 5147; 798 → 4188; 798 variants → 806, 807; 799 → 1318; 799 variants → 800, 801; 800 variants → 799, 801; 801 → 826; 801 variants → 799, 800; 802 → 1254; 802 variants → 795, 803; 803 → 1954; 803 variants → 795, 802; 804 → 178; 805 → 2429; 806 → 1929; 806 variants → 798, 807; 807 → 750; 807 variants → 798, 806; 808 → 1279; 809 → 1968; 809 variants → 810, 811; 810 → 1488; 811 variants → 809, 810; 812 → 1971; 813 → 2343; 813 variants → 814, 815; 814 variants → 813, 815; 815 → 150; 815 variants → 813, 814
- `cards_09.tsv`: 832 → 4176; 833 → 165; 835 → 1634; 836 → 1680; 837 → 4181; 838 → 619; 839 → 4455; 840 → 507; 840 variants → 838, 839; 841 → 859; 841 variants → 842, 843; 842 → 1355; 842 variants → 841, 843; 843 → 1371; 844 → 134; 845 → 1333; 845 variants → 846, 847; 846 → 1938; 846 variants → 845, 847; 847 → 948; 847 variants → 845, 846; 849 → 1492; 849 variants → 833, 850; 850 → 1996; 850 variants → 833, 849; 851 → 1994; 852 variants → 853, 854; 853 → 1288; 853 variants → 852, 854; 854 → 1735; 855 → 1922; 855 variants → 834, 835
- `cards_10.tsv`: 873 → 4461; 874 → 871; 877 → 2468; 878 variants → 874, 883; 879 → 139; 880 → 1647; 881 → 1355; 882 → 1978; 882 variants → 880, 881; 883 → 1951; 883 variants → 874, 878; 884 → 2007; 884 variants → 873, 885; 885 → 4487; 886 → 1799; 886 variants → 887, 888; 887 → 1529; 887 variants → 886, 888; 888 → 1479; 888 variants → 886, 887; 889 → 783; 890 → 2014; 890 variants → 889, 891; 891 → 990; 892 → 1254; 893 → 1281; 894 → 625; 895 → 949
- `cards_11.tsv`: 912 → 3582; 914 → 1527; 915 → 192; 916 → 1251; 917 → 4455; 918 → 867; 919 → 702; 920 → 1863; 921 → 1942; 922 → 4189
- `cards_12.tsv`: 954 → 424; 955 → 1496; 955 variants → 956, 957; 956 variants → 955, 957; 957 → 2310; 957 variants → 955, 956; 960 variants → 968; 961 → 1286; 962 variants → 961, 963; 963 variants → 961, 962; 964 → 2004; 965 → 1357; 966 variants → 965, 967; 967 → 2403; 967 variants → 965, 966; 968 → 2343; 969 → 819; 970 → 709; 970 variants → 954, 971; 971 → 1860; 972 → 1262; 972 variants → 973, 974; 973 variants → 972, 974; 974 variants → 972, 973; 975 → 1920
- `cards_13.tsv`: 994 → 1779; 995 → 746; 998 → 2025; 999 → 5121; 1000 → 164; 1001 → 1944; 1002 → 1659; 1003 → 782; 1004 → 1943; 1005 → 1463; 1006 → 406; 1007 → 1615; 1008 → 483
- `cards_14.tsv`: 1032 → 182; 1032 variants → 1052, 1055; 1033 → 2006; 1033 variants → 1047, 1048; 1034 → 779; 1035 → 1869; 1035 variants → 1034, 1053; 1036 → 1025; 1037 → 860; 1037 variants → 1049, 1056; 1038 → 4009; 1039 → 1995; 1039 variants → 1038, 1042; 1040 variants → 1064, 1065; 1042 → 788; 1042 variants → 1038, 1039; 1043 → 1653; 1043 variants → 1059, 1067; 1044 → 1468; 1045 → 1368; 1046 → 1899; 1047 → 1325; 1047 variants → 1033, 1048; 1048 → 1939; 1049 → 1312; 1050 → 1255; 1051 → 2312; 1052 variants → 1032, 1055; 1053 variants → 1034, 1035; 1054 → 5160; 1055 → 911; 1056 variants → 1037, 1049; 1057 → 987; 1059 → 1322; 1060 variants → 1041, 1063; 1061 → 138; 1062 → 3625; 1063 → 195; 1065 variants → 1040, 1064; 1066 variants → 1045, 1054; 1067 → 1241
- `cards_15.tsv`: 1072 → 1774; 1072 variants → 1083, 1087; 1073 variants → 1078, 1084; 1074 → 2402; 1076 → 2006; 1077 → 864; 1078 → 819; 1079 → 1949; 1080 → 134; 1081 → 1954; 1082 → 2002; 1083 → 1860; 1083 variants → 1072, 1087; 1084 → 1939; 1085 → 1931; 1086 variants → 1085, 1091; 1087 → 1656; 1088 → 780; 1089 → 1660; 1090 → 583; 1091 variants → 1085, 1086; 1092 → 1259; 1093 → 1468; 1094 → 542; 1095 → 990; 1096 → 168; 1097 → 161; 1098 → 1692; 1099 variants → 1096, 1105; 1100 variants → 1094, 1102; 1102 → 2075; 1103 → 1614; 1105 → 906; 1106 → 1478; 1107 → 146
- `cards_16.tsv`: 1112 → 494; 1113 → 782; 1114 → 129; 1115 → 1489; 1116 → 1649; 1117 → 1652; 1118 → 4184; 1119 → 2028; 1120 → 1459; 1121 → 1928; 1122 variants → 1120, 1121; 1123 → 1251; 1124 → 191; 1125 → 785; 1126 → 1679; 1127 variants → 1126, 1128; 1128 variants → 1126, 1127; 1129 → 1483; 1130 → 1652; 1131 → 2318; 1132 → 1975; 1133 → 1299; 1134 → 1285; 1135 → 133; 1136 → 1350; 1137 → 1246; 1138 → 2336; 1139 → 5122; 1140 → 180; 1141 → 1860; 1142 variants → 1114, 1141; 1143 variants → 1144, 1145; 1144 → 669; 1145 variants → 1143, 1144; 1146 → 1863; 1147 → 166; 1147 variants → 1115, 1146
- `cards_17.tsv`: 1155 → 1683; 1156 → 162; 1157 → 1250; 1158 → 423; 1159 → 1320; 1159 variants → 1158, 1160; 1160 → 950; 1161 variants → 1162, 1163; 1162 → 1358; 1163 → 4455; 1164 → 420; 1165 → 907; 1166 → 1679; 1167 → 1240; 1168 → 1948; 1169 → 927; 1170 → 941; 1171 → 2342; 1172 variants → 1173, 1174; 1173 → 776; 1174 → 161; 1175 variants → 1154, 1176; 1176 → 161; 1177 → 2355; 1178 → 2403; 1179 → 2397; 1180 → 1594; 1181 → 1799; 1182 → 1394; 1183 → 149; 1184 → 230; 1184 variants → 1182, 1183; 1185 → 189; 1186 → 1840; 1187 → 1953
- `cards_18.tsv`: 1192 → 1464; 1193 → 1934; 1194 → 863; 1195 → 1945; 1196 → 2311; 1197 → 2076; 1198 → 1920; 1199 → 2488; 1200 → 4455; 1201 variants → 1202, 1203; 1202 variants → 1201, 1203; 1203 → 823; 1204 variants → 1193, 1205; 1205 → 1334; 1206 variants → 1194, 1207; 1207 → 1964; 1208 variants → 1209, 1210; 1209 variants → 1208, 1210; 1210 variants → 1208, 1209; 1211 → 1821; 1212 → 2306; 1213 variants → 1196, 1214; 1214 → 1714; 1215 → 1900; 1216 → 2026; 1217 → 2023; 1218 variants → 1195, 1219; 1219 → 4378; 1219 variants → 1195, 1218; 1220 → 160; 1221 → 829; 1222 → 2019; 1223 → 2324; 1224 → 218; 1225 → 135; 1226 → 2334; 1227 variants → 1225, 1226
- `curiosities.tsv`: 1272 → 1064; 1273 → 1067; 1274 → 1316; 1275 → 1067; 1279 → 1015; 1281 → 526; 1285 → 534; 1288 → 853; 1289 → 414; 1290 → 414; 1291 → 1461; 1292 → 181; 1293 → 1783; 1294 → 928; 1295 → 1728; 1296 → 1013; 1297 → 414; 1298 → 1130; 1299 → 1133; 1300 → 1126; 1301 → 533; 1302 → 209; 1304 → 1250; 1305 → 2018
- `drone_trials.tsv`: 1647 → 1755; 1648 → 1007; 1649 → 1116; 1650 → 554; 1651 → 1117; 1652 → 554; 1653 → 1043; 1654 → 767; 1655 → 971; 1656 → 1087; 1657 → 1046; 1658 → 1319; 1659 → 889; 1660 → 741; 1661 → 694; 1662 → 1068; 1663 → 749; 1669 → 2011; 1670 → 747; 1671 → 747; 1672 → 747; 1673 → 154; 1674 → 4442; 1675 → 203; 1676 → 769; 1677 → 979; 1678 → 1769; 1679 → 1754; 1680 → 2353; 1681 → 613; 1682 → 1140; 1683 → 528; 1684 → 1170; 1685 → 1105; 1686 → 2326; 1687 → 906; 1691 → 1096; 1692 → 1098; 1693 → 693
- `easter_eggs.tsv`: 4198 → 2501; 4199 → 137; 4203 → 594; 4204 → 797; 4205 → 915; 4206 → 1226; 4324 → 2349; 4377 → 837; 4378 → 1219
- `flamingos.tsv`: 1536 → 1247; 1537 → 2333; 1538 → 1247; 1539 → 2333; 1541 → 1247; 1542 → 833; 1543 → 207; 1546 → 1226; 1548 → 1498; 1550 → 719; 1558 → 532; 1559 → 2342; 1560 → 679; 1561 → 729; 1562 → 1134; 1564 → 1873; 1565 → 1497; 2412 → 875; 2525 → 682; 2526 → 1043; 3908 → 144; 3645 → 1247; 3647 → 230; 3738 → 1008; 3774 → 1157; 3775 → 885; 3783 → 185; 3784 → 680; 3788 → 214; 3791 → 1401; 3792 → 210; 3793 → 1401; 3794 → 402; 3795 → 2468; 3796 → 2468; 3909 → 231; 3914 → 1171; 5161 → 1118
- `flamingos_inland.tsv`: 1549 → 1038; 2413 → 228; 2414 → 183; 2524 → 874; 3662 → 2429; 3663 → 213; 3669 → 1087; 3670 → 2493; 3912 → 776; 5162 → 184; 5168 → 2331; 5169 → 143
- `flamingos_north.tsv`: 1563 → 1054; 2416 → 595; 2527 → 227; 3664 → 2339; 3665 → 940; 3666 → 1005; 3667 → 927; 3668 → 1055; 3778 → 1061; 3779 → 2339; 3780 → 1102; 3781 → 1062; 3782 → 2505; 3910 → 1140; 3911 → 1155; 5165 → 145; 5166 → 438
- `gang_operations.tsv`: 460 → 1632; 476 → 649
- `golf_courses.tsv`: 1781 → 2481; 1782 → 1642; 1783 → 531; 1785 → 1643
- `jumps_kelly.tsv`: 905 → 2321; 906 → 996; 907 → 523; 908 → 2326; 910 → 595; 911 → 138; 926 → 1169; 927 → 1258; 928 → 1257; 931 → 1916; 932 → 612; 933 → 1493; 934 → 1321; 935 → 2398; 936 → 957; 937 → 1595; 940 → 558; 941 → 4474; 942 → 577; 944 → 1166
- `jumps_leonard.tsv`: 948 → 1910; 949 → 732; 950 → 609; 951 → 2314; 976 → 627; 977 → 628; 979 → 609
- `jumps_lummox.tsv`: 984 → 2405; 986 → 912; 987 → 1263; 988 → 1057; 989 → 1264; 990 → 1095; 1010 → 3766; 1013 → 1296; 1015 → 1513; 1017 → 2505
- `jumps_mariana.tsv`: 864 → 1869; 865 → 1869; 866 → 159; 867 → 1869; 868 → 686; 871 → 874; 896 → 4170; 897 → 4187; 899 → 1876; 902 → 1107
- `jumps_vice_dale.tsv`: 738 → 695; 739 → 1801; 741 → 1002; 743 → 1205; 744 → 801; 745 → 2016; 746 → 995; 747 → 2474; 749 → 1129; 750 → 807; 751 → 1034; 776 → 1173; 777 → 882; 778 → 1314; 779 → 1034; 780 → 1088; 781 → 233; 782 → 2301; 783 → 1089; 785 → 1125; 788 → 1042; 790 → 724; 791 → 1988; 816 → 1101; 818 → 675; 819 → 969; 820 → 1919; 821 → 2012; 822 → 1042; 823 → 659; 824 → 722; 825 → 2471; 826 → 801; 827 → 575; 828 → 1194; 829 → 1221; 830 → 512; 831 → 714; 858 → 641; 859 → 2046; 860 → 806; 862 → 1631; 863 → 1194
- `kenton.tsv`: 1401 → 1416; 1402 → 1419; 1403 → 1420; 1404 → 1421; 1405 → 2333; 1406 → 1032
- `kitty_litter_labs.tsv`: 4009 → 1038
- `knife_flights.tsv`: 1018 → 1829; 1019 → 2038; 1020 → 2040; 1021 → 1533; 1022 → 1987; 1023 → 1795; 1024 → 563; 1025 → 1036; 1026 → 564; 1027 → 593; 1028 → 777; 1030 → 2039; 1068 → 821; 1070 → 1822; 1071 → 560; 1108 → 2319; 1109 → 416; 1110 → 1248; 1111 → 757; 1148 → 1033; 1149 → 1076; 1151 → 1395; 1188 → 858; 1189 → 1530; 1190 → 1531; 1191 → 1936; 1228 → 1991; 1229 → 487; 1230 → 1253; 1231 → 1932; 2032 → 1187; 2033 → 654; 2034 → 792; 2037 → 743
- `landmarks.tsv`: 1240 → 521; 1241 → 405; 1242 → 959; 1245 → 744; 1246 → 1137; 1247 → 2333; 1248 → 1972; 1249 → 1331; 1250 → 1304; 1251 → 916; 1252 → 639; 1253 → 1024; 1254 → 608; 1255 → 1050; 1256 → 907; 1257 → 523; 1258 → 1155; 1259 → 1092; 1260 → 167; 1262 → 972; 1263 → 987; 1264 → 989; 1269 → 169
- `legendary_animals.tsv`: 3716 → 1074; 3718 → 2346; 3720 → 1114; 3721 → 739; 3722 → 692
- `meditations.tsv`: 1504 → 1456; 1505 → 2483; 1506 → 655; 1507 → 1215; 1508 → 2384; 1511 → 3755; 1512 → 935; 1513 → 737; 1514 → 2404; 1515 → 1174; 1516 → 1176; 1517 → 707; 1518 → 1135; 1519 → 651; 1520 → 769; 1521 → 1017
- `messages_bottles.tsv`: 1495 → 3619; 1496 → 1504; 1497 → 214; 1498 → 231; 1499 → 185; 1500 → 553
- `meteorites.tsv`: 2055 → 2333; 2059 → 1286; 2060 → 961; 2061 → 961; 2062 → 1286; 2418 → 532; 2419 → 729; 2513 → 1500; 2515 → 877; 2516 → 1865; 2517 → 674; 2518 → 607; 2519 → 674; 2520 → 971; 3587 → 3636; 3588 → 810; 3589 → 3636; 3590 → 232; 3591 → 232; 3592 → 232; 3593 → 955; 3594 → 232; 3595 → 1083; 3596 → 1103; 3644 → 1120; 3651 → 1134; 3652 → 796; 3653 → 679; 3654 → 1324; 3655 → 4174; 3736 → 1284; 3771 → 1159; 3772 → 1290
- `meteorites_mainland.tsv`: 2048 → 1044; 2073 → 2489; 2420 → 1283; 2421 → 1282; 2512 → 699; 2521 → 2531; 2522 → 647; 2523 → 162; 3597 → 2486; 3598 → 911; 3599 → 227; 3600 → 1464; 3601 → 732; 3656 → 1144; 3657 → 732; 3658 → 839; 3659 → 1262; 3660 → 854; 3735 → 2506; 3743 → 2545; 3744 → 1197; 3745 → 2531; 3746 → 197; 3773 → 1197
- `missing_persons.tsv`: 2074 → 1462; 2075 → 1102; 2076 → 1197; 2078 → 2505
- `murals.tsv`: 1392 → 1962; 1394 → 1941; 1395 → 1151; 1396 → 2017
- `no_flusher.tsv`: 1344 → 422; 1345 → 1959; 1346 → 721; 1347 → 603; 1348 → 1977; 1349 → 2005; 1350 → 1136; 1351 → 841; 1352 → 1396; 1353 → 1396; 1354 → 2009; 1355 → 842; 1356 → 1980; 1357 → 3710; 1358 → 1162
- `optional_missions.tsv`: 1408 → 717; 1409 → 177; 1410 → 188; 1412 → 1017; 1413 → 557; 1422 → 937; 1423 → 1469; 1424 → 5039; 1425 → 495; 1426 → 5151; 1427 → 794; 1437 → 145; 1440 → 2300; 1441 → 183; 1443 → 999; 1444 → 3603; 1445 → 726; 4156 → 768; 4157 → 1304; 4158 → 798; 4159 → 1256; 4161 → 2377; 4162 → 1111; 4164 → 873; 4165 → 2319
- `payday_loans.tsv`: 504 → 1592; 505 → 765; 506 → 190; 507 → 840; 508 → 488; 509 → 196; 510 → 1196
- `peewees.tsv`: 1368 → 1045; 1371 → 843
- `pool_opponents.tsv`: 1774 → 636; 1775 → 880; 1776 → 530; 1777 → 184; 1778 → 1589; 1779 → 994; 1780 → 2383
- `publications.tsv`: 1456 → 1760; 1457 → 3728; 1458 → 156; 1459 → 2546; 1460 → 4377; 1461 → 1291; 1462 → 2074; 1463 → 1005; 1464 → 1192; 1465 → 1312; 1466 → 1154; 1467 → 1794; 1468 → 1044; 1469 → 1156; 1471 → 1195; 1472 → 1664; 1473 → 2471; 1474 → 1667; 1476 → 700; 1477 → 687; 1478 → 598; 1479 → 888; 1480 → 3750; 2429 → 3083
- `race_challenges.tsv`: 1754 → 1593; 1755 → 213; 1759 → 1295; 1763 → 1180; 1764 → 1180; 1765 → 1180; 1766 → 1594; 1767 → 1595; 1768 → 937; 1769 → 2349
- `sculptures.tsv`: 1312 → 1921; 1313 → 791; 1314 → 778; 1315 → 758; 1316 → 1274; 1317 → 1983; 1318 → 799; 1319 → 129; 1320 → 566; 1321 → 1511; 1322 → 1059; 1323 → 223; 1324 → 207; 1325 → 2022; 1326 → 757; 1327 → 605; 1330 → 557; 1331 → 1249; 1333 → 845; 1334 → 1829
- `small_banks.tsv`: 482 → 955; 483 → 228; 484 → 796; 485 → 525; 486 → 571; 487 → 1188; 488 → 508; 489 → 552; 490 → 562; 491 → 500; 492 → 501; 493 → 2031; 494 → 4467; 495 → 143
- `smash_grabs.tsv`: 1612 → 1072; 1613 → 1008; 1614 → 1873; 1615 → 1775; 1620 → 723; 1621 → 564; 1622 → 639; 1629 → 488; 1630 → 508; 1631 → 715; 1632 → 460; 1633 → 835; 1634 → 632; 1636 → 203; 1637 → 2475; 1638 → 154; 1639 → 203; 1640 → 2475; 1641 → 657; 1642 → 625; 1643 → 1371; 1644 → 716; 1645 → 227; 1646 → 576
- `sniper_posters.tsv`: 1664 → 834; 1665 → 1113; 1666 → 752; 1667 → 1474
- `special_weapons.tsv`: 400 → 2322; 401 → 2322; 402 → 875; 403 → 719; 405 → 1241; 406 → 1006; 409 → 1857; 413 → 128; 422 → 690; 423 → 1735; 424 → 984; 429 → 178; 438 → 137; 439 → 808; 440 → 3605; 441 → 180; 3700 → 2404; 3701 → 2405; 3702 → 205; 3703 → 157; 3705 → 2504; 3707 → 206; 3708 → 565; 3709 → 1716; 3710 → 1357; 3711 → 531; 3713 → 644; 3728 → 156; 3750 → 1480; 3751 → 685; 3755 → 1094; 3756 → 2352; 3766 → 1010
- `special_weapons_operations.tsv`: 414 → 1297; 415 → 1133; 416 → 975; 417 → 1198; 420 → 803; 421 → 643; 432 → 600; 433 → 524; 3622 → 166; 3625 → 1062; 3626 → 132; 3627 → 184; 3628 → 140; 3629 → 2498; 3630 → 149; 3631 → 1392; 3633 → 172; 3634 → 1974; 3636 → 922; 3747 → 765; 3763 → 2334
- `special_weapons_rewards.tsv`: 3640 → 3616; 3674 → 1975; 3675 → 183; 3676 → 657; 3677 → 642; 3678 → 885; 3679 → 4500; 3680 → 694; 3681 → 559; 3682 → 855; 3683 → 1192; 3684 → 513; 3685 → 889; 3686 → 1141; 3687 → 750; 3688 → 189; 3689 → 2373; 3690 → 807; 3692 → 641; 3693 → 1002; 3694 → 1966; 3695 → 1629; 3696 → 716; 3698 → 944; 3714 → 570; 3757 → 2374; 3758 → 1968; 3759 → 712; 3761 → 1968; 3767 → 871; 3768 → 751
- `standouts.tsv`: 128 → 413; 129 → 1114; 132 → 3626; 133 → 677; 134 → 1974; 135 → 5148; 136 → 5152; 137 → 438; 138 → 2545; 139 → 879; 140 → 3628; 142 → 1865; 143 → 495; 144 → 877; 145 → 773; 146 → 755; 149 → 3630; 150 → 815; 154 → 599; 156 → 1457; 157 → 764; 158 → 637; 159 → 866; 160 → 1220; 161 → 1097; 162 → 683; 163 → 1494; 164 → 1000; 165 → 517; 166 → 1147; 167 → 1260; 168 → 967; 169 → 954; 170 → 754; 171 → 702; 172 → 3633; 175 → 772; 177 → 594; 178 → 556; 179 → 567; 180 → 441; 181 → 527; 182 → 409; 183 → 1833; 184 → 592; 185 → 1499; 188 → 568; 189 → 648; 190 → 734; 191 → 1124; 192 → 1777; 193 → 837; 194 → 692; 195 → 1063; 196 → 645; 197 → 606; 200 → 599; 203 → 599; 205 → 601; 206 → 3702; 207 → 731; 208 → 920; 209 → 932; 210 → 527; 213 → 504; 214 → 1712; 218 → 1224; 221 → 674; 223 → 1323; 227 → 1061; 228 → 529; 230 → 1184; 232 → 1403; 233 → 1927; 2300 → 788; 2301 → 1982; 2302 → 4472; 2304 → 513; 2305 → 1997; 2306 → 1173; 2309 → 578; 2310 → 888; 2311 → 558; 2312 → 646; 2313 → 842; 2314 → 951; 2315 → 522; 2317 → 606; 2318 → 643; 2319 → 1191; 2320 → 785; 2321 → 905; 2322 → 401; 2324 → 802; 2325 → 1101; 2326 → 996; 2327 → 727; 2328 → 1997; 2329 → 516; 2330 → 728; 2332 → 1090; 2333 → 1405; 2334 → 3763; 2336 → 884; 2337 → 612; 2338 → 1997; 2339 → 5035; 2340 → 749; 2341 → 1025; 2342 → 534; 2343 → 813; 2344 → 567; 2345 → 2040; 2346 → 638; 2347 → 569; 2348 → 566; 2349 → 1769; 2350 → 892; 2352 → 3756; 2353 → 1892; 2354 → 921; 2355 → 1652; 2356 → 529; 2357 → 517; 2358 → 764; 2359 → 607; 2365 → 738; 2366 → 721; 2367 → 766; 2368 → 1314; 2369 → 777; 2373 → 1132; 2374 → 3630; 2375 → 1183; 2376 → 752; 2377 → 1004; 2378 → 1048; 2381 → 1997; 2383 → 1780; 2384 → 1507; 2387 → 718; 2388 → 1092; 2389 → 515; 2390 → 515; 2391 → 1062; 2392 → 799; 2393 → 535; 2394 → 951; 2395 → 951; 2397 → 1179; 2398 → 935; 2400 → 994; 2401 → 683; 2402 → 610; 2403 → 891; 2404 → 808; 2405 → 984; 2406 → 910; 2407 → 1196; 2466 → 755; 2467 → 735; 2468 → 517; 2469 → 774; 2470 → 3763; 2471 → 1473; 2472 → 772; 2473 → 767; 2474 → 747; 2475 → 599; 2478 → 561; 2479 → 1997; 2480 → 678; 2481 → 1046; 2482 → 1508; 2483 → 637; 2484 → 515; 2485 → 515; 2486 → 1493; 2487 → 684; 2488 → 592; 2489 → 519; 2493 → 688; 2494 → 804; 2495 → 843; 2496 → 849; 2498 → 3629; 2501 → 4198; 2502 → 773; 2503 → 893; 2504 → 1279; 2505 → 1017; 2506 → 1295; 2507 → 967; 2508 → 808; 3582 → 912; 3603 → 512; 3605 → 440; 3607 → 1473; 3609 → 1652; 3611 → 1124; 3615 → 519; 3616 → 661; 3617 → 1941; 3618 → 1648; 3619 → 1495; 3620 → 805
- `stickup_leads.tsv`: 1566 → 1223; 1567 → 1112; 1568 → 915; 1569 → 715; 1571 → 1471; 1574 → 528; 1575 → 1055; 1577 → 568; 3919 → 1158; 3920 → 4456; 3921 → 1368; 3922 → 1368; 3923 → 1957; 3924 → 1205; 3925 → 1049; 3926 → 760; 3927 → 794; 3928 → 813; 3929 → 520; 3930 → 520; 3931 → 1141; 3932 → 4482; 3933 → 1182; 3934 → 681; 3935 → 1050; 3936 → 1165; 3938 → 765; 3939 → 1212; 3940 → 713; 3941 → 685; 3947 → 1220; 3948 → 232; 3949 → 4439; 3951 → 1185; 3954 → 554; 3957 → 1095; 3958 → 693; 3959 → 1096; 3961 → 2015; 3962 → 1136; 3963 → 822; 3964 → 859; 3965 → 882; 3966 → 890; 3967 → 1169; 3969 → 1084; 3970 → 1039; 3971 → 860; 3972 → 1037; 3973 → 1138; 3975 → 2021; 3976 → 734; 3977 → 850; 3978 → 4415; 3979 → 4486; 3980 → 1078; 3981 → 722; 3987 → 1214; 3998 → 840; 3999 → 894; 4000 → 4464; 4001 → 895; 4002 → 979; 4003 → 965; 4004 → 1980
- `styles_jason.tsv`: 1697 → 756; 1698 → 731; 2425 → 2427
- `styles_lucia.tsv`: 1712 → 1243; 1713 → 1103; 1714 → 1219; 1715 → 1051; 1716 → 3709; 3083 → 1696; 2542 → 181
- `tattoos.tsv`: 1728 → 1295; 1731 → 961; 1732 → 756; 1733 → 1157; 1734 → 735; 1735 → 423; 1736 → 1225; 1737 → 213; 2427 → 2425; 2428 → 180; 2545 → 138; 5035 → 2339; 5160 → 1054
- `underwater.tsv`: 4170 → 896; 4172 → 146; 4174 → 160; 1420 → 1403; 1419 → 1402; 4175 → 193; 1421 → 1404; 4176 → 832; 4177 → 223; 4178 → 636; 4179 → 676; 4180 → 717; 4181 → 676; 4183 → 210; 4184 → 1118; 4185 → 1115; 1416 → 1401; 2546 → 1120; 4187 → 897; 4188 → 798; 4189 → 833; 4191 → 191; 4192 → 1259; 4193 → 2321; 4194 → 640
- `unique_race_hubs.tsv`: 1583 → 4420; 1584 → 645; 1585 → 652; 1586 → 4502; 1587 → 1152; 1589 → 1778; 1591 → 510; 1592 → 797; 1593 → 1179; 1594 → 1766; 1595 → 1180
- `unique_races.tsv`: 5120 → 1330; 5121 → 999; 5122 → 1139; 5127 → 759; 5128 → 1123; 5129 → 1152; 5130 → 2502; 5133 → 693; 5134 → 891; 5147 → 135; 5148 → 3620; 5149 → 139; 5150 → 140; 5151 → 136; 5152 → 136; 5153 → 937; 5154 → 136; 5155 → 937; 5156 → 136; 5157 → 937; 5158 → 136
- `vault_poster.tsv`: 1668 → 1973
- `watches.tsv`: 2423 → 655; 2424 → 177; 2529 → 1063; 2530 → 916; 2531 → 836; 3917 → 2475; 5039 → 1305

## Base vehicle scan reconciliation

- New reference: 123 named base models, 615 individual numeric scan ratings. Source: GTA6Gang, 27 Nov 2026, reproducing reported Dexerto data. This is a single underlying dataset, not independent in-game testing. The reference does not assert that all 277 base models have been identified. No base-model progress IDs were allocated.
- GTA Addict reports 240 named models but only 94 corroborated by multiple lists. The Company Cars mission report lists Comet S2 speed 7.8 / asphalt 7.2 versus 7.7 / 7.6 in the general table, and 1988 Comet speed 6.2 / asphalt 6.1 / off-road 4.6 / strength 3.0 versus 6.1 / 6.5 / 4.0 / 3.7. Do not merge the different measurement contexts. Kamacho mission strength 6.2 versus general 3.0 likewise remains unresolved.
- Alcast Nov 27 location roster overlaps most existing Standout directions; only three distinct clues were incorporated. Broad area names, vehicle type, and repeat pickup directions were not counted as new facts.
- Wildlife source review: Hundo Maps and GTA6Walk still do not give specific locations for many domestic breeds; novelty animal directory records also remain location-incomplete. No invented encounter points or progress IDs added.
- Counts for this update: 615 numeric fields in a new reference, three supplemental vehicle pickup fields; source notes, headings, and guide navigation excluded. No additional GPS links.

## Expanded vehicle directory reconciliation

- 660 distinct additions to the Quick Guide reference, including 155 reported directory identities. These are not all newly discovered game entities: some were already mentioned in other app catalogs, and directory identities are not validated as separate scan slots. The previous 123 five-rating model entries remain unchanged.
- OpenLeonida lists 279 vehicles; the completion guide reports 277 base models. Boat and aircraft counts differ. The 200-scan target is retained. No new progress IDs, guessed statistics or GPS links were allocated.
- GTA Town ratings take precedence within the supplemental directory when present; Maibatsu Penumbra speed differs (5.3 vs OpenLeonida 5.2). Do not conflate these with GTA6Legit individual scan scores.
- GTAFinder prices are reported estimates; individual GTA6Legit PS5 scans can show different amounts and condition. Where both sources supply a registration fee or scan sale figure, the second observation was not counted again. GTAFinder lists Caracara 4x4 registration at $5,550, while GTA6Legit reports $18,500; verify eligibility and the actual fee rather than treating the directory as authoritative.
- Wildlife: most newly reviewed landmarks are already in the catalog; unresolved domestic breeds and other specific encounter locations remain open. Meteorite directories report inconsistent marker totals and individual locations could not be verified from the JavaScript map; no extra progress IDs were allocated. Bret's last three contracts and collectible identity conflicts remain unresolved.
- Counting excludes navigation headings, source links, repeated speed ratings, duplicate registration and sale observations, and unspecified fields. Firmware build and hardware testing were not performed.

## Style collection and shopping reconciliation

- Allocated unused IDs 5239–5254 for 12 previously guide-only Jason/Lucia styles and four named tattoo sites. Previous IDs and link assets remain unchanged. The 22 tattoo rows include paired designs and Stamped Tattoo, so they are not a 22-credit roster. The newer reported Gnome route is beside SR-37. Walrus/Hipster and Triangle/Shards are treated as aliases of the same prior guide locations.
- The November 27 watch roster is reported as 33 of 34; IGN itself could not be retrieved directly. Existing watch IDs and old lead records remain; the route pages distinguish model finishes and physical sites without allocating ambiguous additional watch checkmarks. The reported Yellow Gold/Green Submerge is unlocated. Halifax/Palmer Fishing Bobby Ambrose overlap remains unresolved.
- Clothing entries describe stock, not verified current prices. Distinct color/design options, retailer associations, prices/ranges and character availability are counted as facts; blank fields are not counted. Combined colors are one design, price ranges are one field, and guide headings and item identities are excluded. Some stock sources may derive from the same player captures. Districts are not new GPS links.
- Wildlife, Bret, meteorite and card identity conflicts remain open. No firmware compilation or gameplay testing performed.

- Ledger total: 591 entries, of which 16 are checklist promotions (not counted as new research fields). The other 575 are recorded source-backed field additions: 526 clothing/shop fields and 49 pickup/variant/access fields. No claim that 575 independent game entities were discovered.

## Watch and offshore reconciliation

- 38 watch checklist records, including 15 guide-only candidate promotions and five existing leads moved under their original IDs. The list exceeds 34 because legacy aliases and alternate sources are retained; do not infer full completion or additional game slots. No new GPS links. IDs 5255–5276 allocated to guide promotions and provisional offshore leads.
- WikiGTAVI reports 117 meteorite map markers; GTABase reports 121. Seven additional search leads are provisional and do not change the 83 established fragment records.
- The purported complete late deck sequence conflicts with established wildlife names and Burmese python captivity guidance; retained only as explicitly unverified reference, not as contract requirements.
- Ledger: 575 research fields, 20 checklist promotions and 7 reconciliation entries. No firmware compilation or hardware test performed.

- Added 448 distinct technical vehicle fields for 112 directory identities. The source reports handling-file values, mass without an explicit game-file unit (interpreted as kg), an unspecified acceleration test in seconds and relative braking indices. No independent file extraction or game testing was performed; these must not replace existing WAiNK ratings. Names are retained as directory labels; no new scan slots or checkmarks are assigned.

## Salon menu and alternate flamingo reconciliation (2026-11-27)

- Added 1104 distinct reference fields across 355 shop/item observations and 7 alternate flamingo search clues. Counted reported retailer, price, observed protagonist, restriction and payment-icon observations separately. Omitted missing price rows and matching prior guide pages conservatively; 0 prior page matches excluded. Multiple observed prices without named finish are listed together rather than assigned a guessed variant.
- Salon source: https://meowdb.com/gta6/barbers. Character is from screenshot captions; no exclusive-character inference. Shop menu source: https://leonidanotebook.com/catalogue/, Xbox Series S, build 930.048.020. Icon observations do not establish payment eligibility. No independent game testing.
- Flamingos: https://wantlas.com/locations/cocaine-flamingos/ reports 65 locations including overlapping and unverified sites. No new checkmarks assigned. Current hunting checklist https://game-checklists.com/gta6/challenges-checklist/ confirms the first three numbered decks; no support for resolving remaining numbering. Meteorite map totals and final watch identity remain unresolved.

## Armory, radio and hunting sequence reconciliation (2026-11-27)

- Standard armory: 430 reference fields; numbers from the reported base-model game menu, not independent gameplay testing. Duke 1922/1992 label discrepancy, ES18, VF5C and several sniper rating conflicts, GLR40 purchase disagreement and single-source prices are labeled. Existing special weapon catalogs and their progress slots remain unchanged.
- Radio: 134 recording-to-station associations; one ledger row per recording assignment, not per artist/title string. No audio, lyrics or external playback links added. This is a five-station subset, not a complete soundtrack.
- Hunting: 11 provisional numbered deck assignments from the November 27 EtalonGame guide; earlier regional species combinations remain intact. GTA6-Help and Push Square do not establish the late numbered sequence. GTA6FG repeats the three unique-animal leads, but source independence is unknown. Do not count these as verified checklist completion.
- GTABase now labels 136 meteorite map markers but individual pins require JavaScript; marker count is not equivalent to a collectible count. The November 26 flamingo checklist largely overlaps existing site records; no new checkmarks were created.
- 14 guide pages added; no firmware build or hardware test.

## Radio reference and collection reconciliation (2026-11-27)

- Added 698 recording-to-station associations for 17 additional music lists, bringing the local radio reference to 832 associations across 22 lists. This count includes unlockable playlists and tracks appearing on more than one station; it is not a count of unique recordings across the game. One ledger row per station/recording association, not separate artist and title fields. Metadata only, no lyrics, audio, or playback links. Listings are sorted by title for quick lookup.
- GTA VI Vice City Hub supplies 15 station-level reference lists; GTA6Gang supplies the Vice City Rap Radio and Sniper of La Perle lists. The former reports 25 VCRR tracks under the main credit heading; the latter includes 45 Bodega and 24 DJ Stevie J credits with one duplicated recording, for 93 total. Rockstar credits were spot-checked for headings and sample entries, not individually reconciled for every recording. Other totals differ. No assertion of exhaustive soundtrack coverage, talk-radio or podcast coverage.
- GTABase currently reports 113 flamingo map markers, but its map requires JavaScript and does not establish separate pickup identities. Hundo Maps lists 232/255 animals and reports no fixed area for most pet breeds. The Stash Kingpin Bowling, Saint Attaway and Meerwunder descriptions match existing watch/meteorite records; no duplicate additions counted. Remaining collection gaps are still open.
- Guide capacity: 252/256 topics; 168192 bytes. No loader-limit increase, progress IDs, NFC links or firmware code changes. No firmware compilation or hardware testing.

## Stash bag cash duplication and Quick Guide capacity

- Nov 28–29: the one-brick full-value copying variant is distinct from repeatedly increasing the initial bag. The video transcript specifies dropping and retrieving the higher-value bag first, then the one-brick bag (4:26–5:15): https://gta6communitywiki.com/latest/mrroflwaffles-shows-stash-bag-value-duplication-yt_MLYmcKdmpcM . Player accounts independently describe the one-brick repeat loop: https://www.reddit.com/r/gtaglitches/comments/1y6zydm/unlimited_easy_faster_money_glitch/ and rapid pickup/full-value copying: https://www.reddit.com/r/GTA6unmoderated/comments/1y78ks7/money_glitch/ . A separate account gives the same drop order: https://www.reddit.com/r/GTA6unmoderated/comments/1y6thtt/found_actual_money_glitch/ . Other two-bag descriptions differ on drop order, and some players report disappearing or devalued bags and failed payouts. No universal bag cap or guaranteed one-cycle success; no independent in-game testing. Keep source names out of TSV display text.

- November 27 reports distinguish repeated content-value additions from overfill and bag-count duplication. Insider Gaming documents dropping the second bag first; Leonida Notes treats a rapid-button two-bag variant as not established. No guaranteed payout, fixed bank cap or hardware replication claimed.
- Replaced the 256-topic hard rejection in `gta_vi_companion.c` with a 32-topic window and explicit previous/next events. The existing five-field TSV schema and single-row detail loader remain unchanged. The common catalog reader still caps each file at 256 KiB, 4096 rows and 4096 bytes per record; split into category-specific assets when file size approaches the ceiling. No change to progress IDs or NFC assets.
- Firmware compilation and device/game testing not performed.

## Glitches menu and technical comparison reconciliation

- Moved five existing guide records, not counted as new research. The home tile replaces the money tile to preserve the 16-icon two-page layout; the original warehouse detail is exposed as the first Glitches item. Both TSV lists share pagination and retain selection; returning from the warehouse detail returns to Glitches.
- Added 501 relative technical indices (three per 167 directory names); no derived overall scores counted. The source ranks 242 rated vehicles and the figures are fan-directory interpretations, not independent game measurements. Four new glitch procedure/status references are tracked separately.
- GTA Addict and GTADB still report 21 available inputs; all-61 claims are disputed. Existing codes retained. GTA6GPS map index counts changed, but the 70 flamingo and 51 meteorite lists do not establish additional unique checklist identities; no new progress IDs or GPS links added.
- Firmware build and hardware/game verification not performed.
- Added two coordinate-only flamingo search leads near Elena’s Fruit Market and Chihuahua Hotdogs (Balsero); neither is assigned a new checklist slot.

## Hunting quality and glitch reconciliation

- 669 distinct populated size/mode/ammo-or-override/region conditions from GTA VI Explorer, counted once per cell; grouped identical shotgun classes and fallback rules are counted once, and blanks excluded. This is reported game-data interpretation, not independent extraction or gameplay verification. Species-size mapping and the applicability of the legendary table to Bret hunts remain unknown.
- 5 community-reported glitch additions and 2 filmed route clues. The reviewed flamingo landmark was already in the baseline and was not counted. No new checkmarks or GPS links. Existing 21 cheat inputs retained; 40 remain disputed (https://gtaaddict.com/gta-6/cheats/).
- No firmware compilation or hardware testing.

## Clothing inventory and prologue shortcut reconciliation

- Release 2.1 consolidates the entire previous 2.0.3 changelog block, including pagination and the dedicated Glitches menu; prior releases remain separate.
- Added 816 item-specific shopping fields across 183 store/character/item observations in 15 guide pages. The earlier clothing reference covers other retailers; no duplicate retailer/item/character keys were introduced. Each listed color or design observation and price is counted once; unreported prices are omitted. Grouped design lists with one displayed price are not expanded into separately priced variants. Character observations do not establish exclusivity. Source: https://gta6gps.com/map/game/clothing; player catalog credited by the site, not independently tested.
- Added one community-reported prologue chase shortcut, with conflicting evidence about whether it is a glitch or scripted alternative. No cheat sequence promoted. Cuban Hermes Row 25/Tier 1 was already present; not counted again. GTABase map markers remain inaccessible individually in the text view; no new collection IDs or links assigned.
- No firmware build or device testing performed.

## Wardrobe glitch reconciliation — November 27, 2026

- Game Secret (Nov 26) documents the lower-body clothing conflict and the save-outfit reset. GTA6.house repeats the same method; it is not an independent gameplay test.
- Insider Gaming (Nov 27) reports two successful tests of the dress, trunk, armor and flip-flop method. GTA6.house (Nov 26) describes a related shoe-swap method after update 01.002.002. No independent reproduction by this app; regional behavior and later patches remain unknown.
- Two text-only Glitches entries added. No collection IDs, GPS, NFC, code or FAM changes.


## Technical reference and arcade reconciliation

- Added 507 distinct fields: 462 vehicle fields across 162 directory identities, 25 menu prices and 20 selected perk effects. Excluded duplicate prior technical entries, missing values, repeated braking index 41, helicopter and cycle comparison indices that appear to be shared defaults, and the ambiguous Dorado alias. Mass units are the source interpretation. Source game-data directory is not a verified list of WAiNK scan slots.
- Reviewed the 59-price card directory. Matched prices were already represented or had ambiguous variant labels; no new card prices or checkmarks assigned. Existing meteorite guides corroborate routes but do not resolve new distinct identities.
- Updated 4 existing glitch status notes using the Nov 27 community tracker; not included in the factual field count. No new cheats verified.
- No firmware compilation or device testing.

## Standout catalog split and historical Quick Guide boundary
- The previous `assets/catalogs/standouts.tsv` is replaced by nine `standouts_<category>.tsv` files. `standouts_order.tsv` stores IDs only, in alphabetical display order; update it when adding, removing or renaming vehicle entries. Every original vehicle record is retained unchanged. Category assignment is based on available model/description evidence; ambiguous legacy records may be placed under Aircraft & Special Vehicles.
- The virtual All view builds per-file offsets on demand, retaining only two packed 32-bit values per vehicle plus a temporary per-category index. Missing or inconsistent order manifests fail closed in the All view; individual category files remain independently browsable. All views share progress bits and the original Standout Vehicles map fallback key.
- Quick Guide retains 79 physical rows; two existing hunting entries were corrected subsequently. Line 80 and later guide-only vehicle tables, store inventories, radio lists, armory, carcass threshold and arcade data were removed by request; prior research notes here are historical, not a claim that those guide pages remain shipped. Glitches is unchanged.
- Delete stale overlay files `assets/catalogs/standouts.tsv` and `menu_icons/menu_infinite_money_glitch_25x25.png`. The original `nfc_emulation.png` is a source artwork for the compiled bitmap header, not a runtime file; retain it if future bitmap edits are desired.


## Target Deck and secret reconciliation
The complete PowerPyx walkthrough supersedes earlier provisional Deck 04–15 assignments. Reported cash values vary with quality; habitats are not fixed spawns. All 15 original IDs retained. Two existing Quick Guide rows corrected in place; no new topics. Secret IDs 37–38 use previously unused slots within the existing 64-bit progress bitmap. The Four Horsemen map shortcut points to the existing Tallaloko Knife collection ID 3713; no new GPS link. The cabin door code is not the separate underwater facility safe. No additional cheat inputs were independently corroborated.

- Line 80 (Base vehicle scans: how to use) removed at user request; no new Quick Guide topics added. Mall Rats outfit retention is a single community report, not independently reproduced. The ledger distinguishes new findings from corroboration.


## Catalog editorial review
- Baseline: 2.1, 79 Quick Guide topics. Reviewed all 150 TSV files for structure and targeted player-facing wording. Removed repeated unrelated nearby activities, internal save-key notes, directory-crosswalk commentary, community map marker counts and non-gameplay card metadata. Existing county information was retained unless explicitly duplicated in the location. Map uncertainty and alternate pickup identities remain labeled.
- Reworded existing guide topics in place; no new guide topics or previously discarded bulk references restored. Existing titles were clarified where they described research rather than a gameplay action. The separate Glitches and warehouse guide files are unchanged.
- Street Art Squalo entries 210 and 3619 are reported aliases for one pickup. Both existing progress slots remain to avoid silently changing saved progress. Not established leads and alternate locations remain in their established catalogs; an editorial review cannot determine their real in-game validity.
- Full original and revised text is retained in the separately supplied editorial change ledger, including removed administrative research details. Source URLs and technical lookup/link TSVs are preserved. This is an editorial and structural review, not independent gameplay verification.

## Editorial conventions

Use `Not established` for uncertain pickup locations or identity matches. Keep location clues, access requirements, meaningful gameplay warnings, and alternate coordinates. Do not repeat generic counter or identity-verification instructions. Public release notes describe shipping features, not discarded intermediate content.

## Optional missions and hidden pickups — November 27, 2026

Dunk routes are documented by GTA BOOM and GTA6Bugs. The Scarlet Sun return visit and Tall Grass encounter use new progress IDs 5278 and 5277; existing IDs are unchanged. The latter is a reported encounter, not a mandatory story objective. The speargun’s permanent ownership and Donnie’s Knife location remain not established. The KD motorcycle alley route reconciles the existing guide and vehicle record, rather than adding a second pickup. Existing Kenton and BASE jump details were already present. The remaining cheat inputs and final luxury watch were not corroborated; no speculative codes or pickup IDs were assigned.

## Watch and mission reconciliation — November 28, 2026

The updated watch directory supplies interior landmarks and finishes for existing IDs; the final yellow-gold/green Submerge remains unlocated. Alternate room or street reports remain Not established. No aliases were merged. MetaForge’s Pilot Pete route gives named aircraft and times; the first-flight safe and reward are retained from the earlier PowerPyx walkthrough. Vice Hub’s Xbox playthrough supplies additional missing-person landmarks. GTA How To describes an alternate Hobo pickup surface. The added two-bag variation is community-reported. No new cheat inputs were corroborated. No game or firmware testing performed.

## Weapon and vehicle exploit reconciliation — November 28, 2026

Candy Suxxx Bat, Low Point Nipper .38, Midlife Crisis VF5 and the alternate Kolt 556 placement are guide-reported and labeled Not established. The police Bison method is community-reported after the November 23 patch. The final watch and unresolved cheat inputs remain undocumented. Map directories requiring JavaScript could not be exhaustively reconciled. No in-game or firmware testing performed.

## Optional mission reconciliation — November 28, 2026
New local checklist IDs 5279–5288 track ten distinct optional tasks. Some previously appeared in the approved Quick Guide; existing guide rows are unchanged. The necklace walkthrough and Coming Home overview disagree on price ($475 vs $425), so the item price is omitted. The existing early weapon bunker is not duplicated as a glitch. The marked-bills variant is community-reported. No new cheat inputs were corroborated. No game or firmware testing performed.

## Optional missions and meteorite reconciliation — November 28, 2026
Four optional mission checklist entries use IDs 5289–5292. The existing secret title and giver attribution for Find the Lost Drugs were corrected to match the walkthrough; the secret progress slot is retained. Dre’Quan’s Gift is a mission separate from the existing vehicle collectible. The Tallaloko bell chamber is matched to the existing Ambrosia bell fragment (3658), not a new pickup. The alternative spy-wreck distance remains Not established. The barn bag variation is reported by GTA6Walk citing DPJ. No additional cheat inputs corroborated. No firmware or in-game testing.

## Luxury watch roster reconciliation — November 28, 2026

The November 27 IGN-derived 33-location roster omits the Domestobot reward. Middle East Gamer reports collecting the Crowex Submerge and receiving collection credit; GTABase, GTA6.house and the Postmode video index corroborate its model and acquisition. The yellow-gold/green finish itself is not explicitly established by those reports. Cash totals vary; no fixed amount is stated in the watch entry. The 34-entry checklist is the union of the 33 identities and Domestobot. No in-game verification performed.

Five older records retain their IDs, existing URLs and checkmarks in Location Search Leads: 2423 Capri bedroom, 2424 VR Gamer safe, 2529 Halifax collateral, 2531 Ambrosia Ambassador, 3917 Rialto Ashure Chrono. Possible matches are not merged automatically because location/finish and individual credit may differ. A previously checked lead stays checked there, not automatically on the corresponding named watch. ID 2530 is retained for the Catalan Key Haute Fantaisie, with the old roof entry as an not established alternate. Legacy map references may lead to alternate sites. The all-catalog progress summary still includes the separately checkable search leads, as it did before. The former watch descriptions are retained in the external reconciliation ledger.

## Quick Guide scope

The 2.1 source snapshot contained 50 guide topics after user edits. The shipped guide now contains 18 practical topics. Removed redundant per-item walkthroughs, speculative discovery lists, map reconciliation notes, internal IDs and duplicated collection rosters. Existing collection and vehicle data, progress IDs and source links are unchanged. Historical research notes above do not describe the current Quick Guide contents. Pagination remains supported if new practical topics are added.


## Cheat and secret mission reference attribution

Publisher attribution retained for reconciliation; gameplay catalogs use concise status text and existing map URLs.

- $250,000: PowerPyx / GamesRadar+ / GTA6DB: PS5 activation shown (Nov 24); Xbox reported
- Drunk: PC Gamer / GamesRadar+ / TrueAchievements: PS5 and Xbox reported; not independently console-tested
- Raise Heat Level: PowerPyx / GamesRadar+
- Raise Wanted Level: GamesRadar+ / GTAside
- Unlimited Focus: PowerPyx / GamesRadar+ / GTA6DB: PS5 activation shown (Nov 26); Xbox reported
- No Fall Damage: PowerPyx / GamesRadar+: input NOT Documented
- Parachute: PowerPyx / GamesRadar+: input NOT Documented
- Body Armor: PowerPyx / GamesRadar+ / Lootmapped
- Repair Vehicle: PowerPyx / GamesRadar+: input NOT Documented
- Unlimited Nitrous: PowerPyx / GamesRadar+: input NOT Documented
- Max Ammo: PowerPyx / GamesRadar+ / PC Gamer / GTA6DB (PS5 menu report)
- Infinite Ammo: PowerPyx / GamesRadar+ / GTA6DB (PS5 menu report)
- No Reload: PowerPyx / GamesRadar+
- All Explosive Weapons: PowerPyx / GamesRadar+: input NOT Documented
- Incendiary Ammo: PowerPyx / GamesRadar+: input NOT Documented
- Exploding Bottles: PowerPyx / GamesRadar+: input NOT Documented
- Explosive Shotgun: PowerPyx / GamesRadar+: input NOT Documented
- Hauners H-AT: PowerPyx / GamesRadar+: input NOT Documented
- Attack Force: PowerPyx / GamesRadar+ / GTA6DB: PS5 activation shown (Nov 26); Xbox reported
- Exploding Balls: PowerPyx / GamesRadar+ / GTA6DB: PS5 menu input shown (Nov 24); activation untested; Xbox reported
- Vehicle Force: PowerPyx / GamesRadar+ / GTA6Database / GTA6DB (PS5 menu report)
- Interstate Ambulance: PowerPyx / GamesRadar+: input NOT Documented
- Airboat 09: PowerPyx / GamesRadar+: input NOT Documented
- Bravado Banshee: PowerPyx / GamesRadar+: input NOT Documented
- Tuff BMX: PowerPyx / GamesRadar+: input NOT Documented
- Maibatsu Boomazoom: PowerPyx / GamesRadar+
- Nagasaki Carbon RS: PowerPyx / GamesRadar+: input NOT Documented
- 65 Vapid Dominator: PowerPyx / GamesRadar+: input NOT Documented
- Progen Emerus: PowerPyx / GamesRadar+: input NOT Documented
- Inflatable Flamingo: PowerPyx / GamesRadar+: input NOT Documented
- MTL Pumper: PowerPyx / GamesRadar+ / PC Gamer
- Vapid Stanier G2 Taxi: PowerPyx / GamesRadar+: input NOT Documented
- Hauners P-996 Lazer: PowerPyx / GamesRadar+: input NOT Documented
- HVY Bulldozer: PowerPyx / GamesRadar+ / GTA6DB: PS5 activation shown (Nov 26); Xbox reported
- Lapwing Mallard: PowerPyx / GamesRadar+: input NOT Documented
- Brimstone Golfer: PowerPyx / GamesRadar+: input NOT Documented
- Hauners Rhino Tank: PowerPyx / GamesRadar+: input NOT Documented
- Maibatsu Sanchez: PowerPyx / GamesRadar+: input NOT Documented
- Nagasaki Sea Sparrow: PowerPyx / GamesRadar+: input NOT Documented
- Speeder 700 GT: PowerPyx / GamesRadar+: input NOT Documented
- Truffade Thrax: PowerPyx / GamesRadar+: input NOT Documented
- Western Zombie Bobber: PowerPyx / GamesRadar+: input NOT Documented
- Move Time Forward: PowerPyx / GamesRadar+: input NOT Documented
- Pause Time of Day: PowerPyx / GamesRadar+: input NOT Documented
- Cycle Weather: PowerPyx / GamesRadar+ / GTA6DB (PS5 menu report)
- Golden Hour: PowerPyx / GamesRadar+: input NOT Documented
- Powdered Sugar: PowerPyx / GamesRadar+: input NOT Documented
- Pinhole: Respec (single-source input). PowerPyx (unlock). / GTA6DB: PS5 locked menu shown; no input visible; single-source code is Not established
- Neon Jungle: PowerPyx / GamesRadar+: input NOT Documented
- Yesteryear: PowerPyx / GamesRadar+: input NOT Documented
- Cataclysm: PowerPyx / GamesRadar+
- Videotape: PC Gamer / GamesRadar+ (Nov 23) / GTA6DB: PS5 outlet report; Xbox conversion not corroborated by GTA6DB
- Dark Mirror: PC Gamer / GamesRadar+ (Nov 23)
- Migraine: PowerPyx / GamesRadar+: input NOT Documented
- Dollhouse: PowerPyx / GamesRadar+
- Bubblegum: PowerPyx / GamesRadar+: input NOT Documented
- Fast Forward: PowerPyx / GamesRadar+: input NOT Documented
- Fisheye: PowerPyx / GamesRadar+: input NOT Documented
- Faded Glory: PowerPyx / GamesRadar+
- Pixel Art: PowerPyx / GamesRadar+: input NOT Documented
- Hellscape: PowerPyx / GamesRadar+: input NOT Documented
- Secret 1 — Three Sheets Parrot Cache: LeonidaHub / PowerPyx / Clutchbase
- Secret 8 — Find the Lost Drugs: PowerPyx
- Secret 9 — Donnie's Hidden Revolver: KeenGamer / GTA6bugs / RetroBroker
- Secret 2 — Hamlet $20K Loot Route: GTA BOOM / LeonidaHub / GTA6CommunityWiki
- Secret 6 — The Final Flush: GamesRadar+
- Secret 7 — Kirk's Skunk Ape Hunt: PowerPyx / GTA Culture / GTA VI Forum / GTABase / Dexerto
- Secret 3 — Spy Vessel Silenced Pistol: GTA BOOM / KeenGamer / GTA6.free
- Secret 4 — Smuggler Wreck Shotgun: GTA BOOM / KeenGamer / GTA6.free
- Secret 5 — Crabshack Outpost Prize: Cultured Vultures / GTA6.free / GTA6CommunityWiki
- Secret 10 — Balsero Satellite Bunker: KeenGamer / GTA VI Vice City Hub
- Secret 17 — The Backrooms: PowerPyx / GTA Scoop
- Secret 11 — UFO Roadside Abduction: The Big Lead / GTA VI Forum / GTA Scoop
- Secret 21 — Arthur Morgan Hat: GTA Scoop
- Secret 12 — Alien Rescue / Health Boost: The Big Lead / Vice City DB / GameRant
- Secret 32 — Andrew Node's Thrax: GTA6.free / PixelArena / Insider Gaming / GTA6.house / Reddit
- Secret 23 — Dolores the Snake: GTA Scoop / Games.gg
- Secret 27 — Key Lento Rainy-Day Fund: GTA Scoop / Games.gg
- Secret 28 — Capital Offense: GTA Scoop / PowerPyx
- Secret 29 — Bad Luck, I Guess: GTA Scoop / VGC
- Secret 13 — Hyde Island Manhunt FF-50: PowerPyx / The Big Lead / Cultured Vultures / GameRant
- Secret 14 — Satan / Circles of Hell: GameRant / Indiatimes
- Secret 15 — Secret Radio Stations: GTA Scoop
- Secret 16 — The Literal Easter Egg: Game8 / GTA Zone / GTA Scoop / Enzo's Domain
- Secret 18 — Backyard Wrestling: GTA Scoop
- Secret 19 — Vice City Portal: GTA Scoop / KeenGamer
- Secret 20 — Burg Industries Mystery: GTA6Bugs / GTA6.house
- Secret 22 — Ride Em Chihuahua: GTA Scoop
- Secret 24 — Kraken Shipwreck: GTA Scoop
- Secret 25 — Immortal Man: GTA Scoop
- Secret 26 — Deep Roots Memorial: GTA Scoop
- Secret 30 — Lighthouse Ghost Ship: GTA Scoop / GTA Base
- Secret 31 — SOS Island Phone: GTA Scoop
- Secret 33 — Brainwashed: Hold To Reset / GTA6Bugs
- Secret 34 — Plumber Hats: GTA Scoop / Nintendo Wire
- Secret 36 — Marbelle Hotel Fog: Dexerto / Talk Fuse / VGC
- Secret 35 — Haymarket Clown: Dexerto / GTA6GPS
- Secret 37 — Four Horsemen: Leonida Players / Critical Hits
- Secret 38 — Cherry Popper T-Shirt: Leonida Players


## 2.2 research reconciliation — November 29, 2026
- Endings: https://www.powerpyx.com/gta-6-all-endings-guide/ documents the Take Deal rooftop routes, the lower-savings Rocco escape, and the $2M broken-up Professional shoot route. https://beebom.com/gta-6-endings/ disagrees on several rooftop choices and gives a bridge breakthrough variant; exact trigger for that variant is unresolved. Its role-swapped Lucia-in-prison outcome explicitly lacks footage and is not added. https://www.gta6heists.com/missions/gta-6-endings counts breakup cutscenes and a gag differently. 14 is the app's count of tracked routes/scene variants, not a Rockstar-confirmed total. The two rooftop savings variants replace earlier predictions using their existing IDs. ID 1609 (speculative swamp savings) is retired, not recycled; old save bit and link are preserved but excluded from active progress. New IDs 5294 and 5295 are unique. Guides disagree on custody in Stay Down variants and the exact requirements for some branches; the app uses the better-specified setups rather than asserting necessity.
- Cheat codes: https://www.gamesradar.com/games/grand-theft-auto/gta-6-cheats/ and https://gtaaddict.com/gta-6/cheats/ now list the complete set. All 40 gaps filled; both platform fields use identical D-pad directions. All 21 prior main inputs preserved. Alternate inputs from earlier research remain in version history; All Explosive Weapons ends Left in the main lists (one source gives Right); Videotape ends Down (one source gives Right, colliding with Cataclysm). The $250K unlock and weather requirements have differed across sources. No retail testing performed. Six matching screenshot-based inputs removed: Infinite Ammo, Raise Wanted Level, Spawn Sanchez, Change Weather, Spawn Tank and Nitrous Oxide. The last two are matched by effect to Hauners Rhino Tank and Unlimited Nitrous. The remaining 22 legacy inputs are not established GTA VI codes. Get a Caddy remains because Brimstone Golfer is a different model; generic boat/helicopter codes and combined health/armor/cash effects also lack exact matches. References: https://www.gamesradar.com/games/grand-theft-auto/gta-6-cheats/ and https://gtaaddict.com/gta-6/cheats/.
- Relationship boost: https://www.reddit.com/r/gtaglitches/comments/1y6zzrr/gta_6_easy_relationship_boost/ — comments corroborate the need to switch characters; positive icons without switching may not raise the rating.
- Magazine refill: https://www.reddit.com/r/gtaglitches/comments/1y4y7gj/gta_6_infiniteish_ammo_glitch/ — original poster corrected the scope to loaded magazine only and excluded weapons that cannot be transferred. No claim of infinite reserve ammo.
- Community index: https://www.reddit.com/r/gtaglitches/comments/1y4gvl1/gta_6_working_glitches_thread/. Existing max-bag duplication guide carried forward unchanged and assigned to 2.2.


## 2.2 collection reconciliation — November 30, 2026
- Card progress order and new access details: https://www.powerpyx.com/gta-6-vice-city-narcos-collectible-card-set-locations/ ; https://www.powerpyx.com/gta-6-vice-city-manatees-collectible-card-set-locations/ ; https://www.powerpyx.com/gta-6-jack-of-hearts-dancers-collectible-card-set-locations/ . App IDs and row order are unchanged. Reggie Pierce prioritizes the Rockridge skybridge; the earlier Port Gellhorn drive-in roof remains an alternate. Tusi/Junior Taufua labels refer to matching pickups; the game identity has not been independently checked. Royal Bay Marina, 247 and Maleek Rivers safe combinations are walkthrough values, not guaranteed universal PINs. Cross-check: https://game-checklists.com/gta6/card-sets-checklist/ .
- Snapmatic hunting: https://www.powerpyx.com/gta-6-all-unique-snapmatic-animal-locations-legendary-animals/ . Dry-weather condition and specific Bret clues, search details and delivery instructions added; the guide recommends different weapons from earlier listings in some cases, so the in-game recommended weapon takes precedence. The guide distinguishes nine Snapmatic targets from Karkinos and Gang Panther. It describes all decks as a prerequisite but also says clues arrive alongside decks; precise unlock timing is not resolved.
- Randy alternate pickups: https://alcasthq.com/gta-6-randys-wish-list/ . Poolside vehicles rotate; no fixed spawn guarantee.
- Pending map crosswalks: https://leonidaguide.com/guides/gta-6-cocaine-flamingo-locations (125 route stops), https://game-checklists.com/gta6/meteorites-checklist/ (139 entries), https://www.gtabase.com/gta-6/map/?feature=meteorite (144 markers). Counts differ and existing coordinates and paired markers need identity-level reconciliation before new slots can be allocated.
- BURG meteorites: IDs 5296–5299 correspond to facility 1 exterior and facilities 3, 4 and 5 interiors, respectively. The existing 3643 and 3644 IDs remain the facility 1 safe and facility 2 interior. Facility discovery IDs are separate from pickup IDs. References: https://game-checklists.com/gta6/meteorites-checklist/ and https://leonidaplayers.com/guides/gta-6-underwater-research-facilities-all-5-locations-meteorite-safe-code-80085 . No new slots for unresolved general wrecks or vague map pins.


## November 30 title update reconciliation

- Officially fixed: phone first-person and Xbox resume frame-rate. Community reports from December 1 and user confirmation identify the Hamlet teddy-bear van reset as patched; other sites repeat old warehouse claims without a current test. Top wardrobe method reported patched by its discoverer; lower wardrobe method reported working.
- Insider Gaming independently reproduced stash duplication and Mandy house clipping after the update. Exact two-bag full-copy variant and other location-specific exploits not independently retested. No new progress IDs or map pins allocated. Existing ID 222 also identifies a vehicle; preserved its NFC links.
- Historical sources and changelog retained; active instructions superseded. No firmware build or console testing performed.
- December 1 bag-value reset report is not a universal cap; Scooter Bros duplication footage lacks a game build and vehicle-loss reports prevent recommending it as reliable. Both are labeled appropriately.

## Collection reachability and wildlife links (2026-12-01)
- Compiled the exploration registry with a host C compiler and traversed its menu tree. All 87 collection TSVs have exactly one reachable leaf, with 2,723 checklist rows; the wildlife reference is a separate special leaf. No collection records or progress IDs changed. The 63 catalog TSVs include auxiliary lookup tables that are not standalone checklists.
- All 255 wildlife records have NFC links: 214 GTA6GPS references (60 species heat maps, 33 fish pins, 10 animal search pins, 87 reported venues or regional/hunting areas, 24 general directories); 41 use alternate wildlife references, including a Karkinos-specific search map. Search areas are not fixed spawns. No new checklist IDs allocated.
- Wildlife groups index contiguous rows and open individual read-only records on demand. Existing NFC handoff is reused; the temporary wildlife row index is not a saved progress ID. Host menu registry compilation and data checks are not full firmware compilation or device testing.

## Wildlife location reconciliation — December 1, 2026
- Updated 50 existing records. The actual input ZIP contains 215 GTA6GPS-linked species (the previous technical note said 214); this revision contains 236. Added map references to 21 previously alternate-only records and replaced 24 generic directory links with narrower search regions or landmarks. These links identify search areas or nearby venues, not individual spawn pins.
- The current GTA6GPS fishing directory lists 38 pins and omits Channel Catfish and Great Barracuda, although older indexed pages mentioned both. Used the current Buckskin and Key Lento regions instead; no retired pin or other species pin presented as an exact match.
- Pet sightings: GTA Town lists Ocean Beach, Starfish Island, Casanova Island and Waning Sands. Game Checklists reports the Diva Poodle at Onyx Salon, the capuchin at Wildland Zoo, the Oceanarium orca, and the Soot-Spotted Cottontail hunt along Pelican River/Gullet Marsh/Buckskin. Existing M7 Compound pin is a landmark for Patriot Cat only.
- Sources: https://gtatown.com/wildlife/dogs-and-cats ; https://game-checklists.com/gta6/animals-checklist/ ; https://battleroyalefanatics.com/all-gta-6-animals-and-wildlife-spawn-locations/ ; https://gta6gps.com/map/game/fishing ; https://gta6gps.com/map/regions ; https://gta6gps.com/map/places/onyx-salon .
- Remaining alternate-only records (19): Bengal, Blotched Tabby, Bullworth Longhair, Chocolate Longhair, Cream Longhair, Mackerel Tabby, Ragdoll, Russian Blue, Atlantic Bluefin Tuna, Atlantic Sailfish, Moon Jellyfish, North Atlantic Swordfish, Portuguese Man O' War, Baby Bonnet Cat, Bob-cut Maltese, Police Poodle, Pretty Pig, Snowbird Raccoon, Star-Spangled Raccoon. No new IDs, code or collection rows.

## Wildlife location reconciliation — December 1, 2026
- Revised the 19 alternate-only species and two fish records (21 total). 250/255 records now contain a GTA6GPS URL, up from 236/255. This is link coverage, not species-specific spawn coverage. Of the 14 additions, eight cats and five aquatic animals have broad fallback searches (Moon Jellyfish also has a reported Lummox sighting); Snowbird Raccoon has a named GTABase random event in Key Lento with a regional GTA6GPS link.
- GTABase fishing map lists named Great Barracuda (Hamlet) and Channel Catfish (Ambrosia) hotspots, while GTA Boss reports Key Lento and Buckskin/South Kelly respectively. Retained GTA6GPS regional references; added GTABase fishing map with named entries. No individual GTA6GPS pin was verified for these two species.
- The eight cats have no breed-specific hotspot in GTA6 Compass or GTA Town. Port Gellhorn is a general cat route, not a verified spawn for each breed. The deep-water route east of Lummox is likewise broad for tuna, sailfish and swordfish. Portuguese Man O' War uses the general coastal map.
- Remaining alternate-only species: Baby Bonnet Cat, Bob-cut Maltese, Police Poodle, Pretty Pig and Star-Spangled Raccoon. Their encounter sites remain Unconfirmed. No unrelated marker was assigned.
- All 255 row identities, group ordering, collection files, C sources, progress IDs and NFC implementation retained. Sources listed in more_sources.md.

## Wildlife encounter and map precision — December 1, 2026
- Updated 18 existing species records and the wildlife study guide. GTA6GPS URL coverage is 251/255; the new Pretty Pig regional link is based on an uncorroborated user comment displayed on GTABase (marked pending moderation). The exact trailer park is unknown. No guaranteed spawn or new progress ID was assigned.
- GTABase's December 1 Easter Egg directory lists the Cat House in Capri; GTA Map Explorer has a dedicated location guide. Added the guide to eight unresolved cat breeds while preserving their Port Gellhorn regional links. Breed-specific sightings remain unconfirmed. A November 29 Reddit thread reports different cats on repeated visits, including failed attempts to locate Bullworth Longhair.
- GTA6GPS's currently opened fishing list still omits Channel Catfish and Great Barracuda; indexed gamersky URLs mention the fish but the current live text does not confirm the selected pins. Retained regional GTA6GPS links and added species-specific GameMapa pages instead. The barracuda page includes a heatmap near Key Lento; the catfish page has no heatmap. Five additional aquatic species have individual heatmap references.
- Remaining alternate-only records: Baby Bonnet Cat, Bob-cut Maltese, Police Poodle, Star-Spangled Raccoon. No dependable new encounter report located for those four.

## Wildlife map and release reconciliation — December 1, 2026
- Updated 23 existing wildlife records in this revision. The current GTA6GPS directory still omits Channel Catfish and Great Barracuda; indexed older pin pages resolve to the generic map, so those retired links were not assigned. Visitaleonida lists individually linked hotspots at (-2098, 4510) and (-3484, -2895), respectively; retained GTA6GPS regional references. Prior GameMapa species guides remain in the source history.
- Verified existing GTA6GPS alternate Black Drum and Greater Amberjack pins via the directory; added the GTABase American Shorthair heatmap, and GTA Town reported dog sightings. Four costumed animals and eight breed-specific cat locations remain Unconfirmed. No new progress IDs.
- Release 2.3 comprises all changes since the supplied Expanded Collections v2.2 archive, including the post-patch exploit revisions. Original v2.2 changelog preserved.


## Wildlife heatmap reconciliation — December 1, 2026
- Added 36 individual GameMapa/GTABase heatmap references and refined 10 existing location descriptions across 37 distinct species. All GTA6GPS links and group ordering retained. Heatmaps are distribution references, not fixed pins.
- Vice Atlas and GTA6 Compass still lack distinct locations for the four costumed animals and eight cat breeds. No unsupported assignments made.
- GameMapa heatmaps originate from GTABase and are not independent confirmation. Alternative named areas remain reported leads. GameSpot source was inaccessible directly; additional coastal and reptile leads were checked in its syndicated reproduction.
- Prior secondary references superseded by individual heatmaps:
  - American Quarter Horse: https://battleroyalefanatics.com/all-gta-6-animals-and-wildlife-spawn-locations/
  - White-Headed Capuchin: https://game-checklists.com/gta6/animals-checklist/
  - White River Otter: https://game-checklists.com/gta6/animals-checklist/

## Wildlife remaining-location reconciliation — December 1, 2026
- Map Craves lists Ragdoll at cats-dogs-4; it does not establish a repeatable spawn. Added this marker in place of the generic Cat House link for Ragdoll only; regional GTA6GPS reference retained. Seven other cat breeds still lack species-specific mapped sightings. PowerPyx describes domestic cats as random encounters; the Bullworth Longhair player report describes different cats appearing at previously reported sites.
- Added mapped sightings for Balinese, Gloriana Dog, Labrador Retriever and Rottweiler, five species heatmaps, the mapped tiger van event and a Gopher Tortoise search area. The tiger retains both existing NFC destinations; the event map is in more_sources.md.
- GameMapa explicitly lacks spawn maps for Baby Bonnet Cat, Bob-cut Maltese, Police Poodle and Star-Spangled Raccoon. Current GTA6GPS fishing list remains at 38 markers without either missing fish. Archived search snippets do not prove active pin identity. No speculative map assignments or new progress IDs.


## Wildlife collection normalization — December 1, 2026
- Replaced the special wildlife guide UI and two obsolete catalog assets with nine standard collection TSVs. All 255 original species descriptions and map links retained; fishing uses Caught, other species Studied. Species tracking is separate from existing contracts/hunts.
- Verified all 3,077 existing collection/vehicle IDs, the active range manifest, numeric link/index keys and source declarations in the complete supplied v2.3 archive before allocating 5337–5591. No original IDs changed. Progress includes 255 new checkmarks; save format and Dispatch index unchanged.
- The shared NFC resolver retains both original URLs and labels; species heatmaps are classified as targeted maps. No plugin API changes. The old `assets/catalogs/wildlife.tsv` and `assets/catalogs/guide_wildlife.tsv` are obsolete and should be deleted when applying an overlay.
- Host registry and data checks only; no full firmware or device testing. Collision verification applies to the complete supplied archive, not unpublished changes in another working tree.


## December 3 reconciliation
- Baseline: supplied normalized v2.3 archive. No live RM working tree available. New IDs 5592–5597 checked against numeric TSV keys and progress ranges; existing IDs retained.
- Frampton scene counts differ between guides; do not specify a universal count. Black-hole discovery is a Four Horsemen video lead, not proof of a portal or reward; separate from the alien dream globe.
- Three-bag creator reports retesting PS5 on 01.003.000; Xbox unconfirmed. Save/reload trunk variant is a community report. No direct gameplay tests.
- Garage guide links are used for three new properties without verified GTA6GPS pins; Southside uses the existing reward pin. Existing card and poster map links retained.
- No new verified cheat inputs or costumed animal encounters.

## December 3 — Flamingo route and map reconciliation
- Matched 27 existing flamingo IDs to distinct numbered route stops by location and object clues. Guide numbers are not game IDs. No new progress IDs assigned; uncertain matching of broad leads remains unresolved. The complete guide documents 125 figures, while the archive contains 118 entries including potentially overlapping leads. The GTA6GPS directory lists 70 map entries, not 125 independently matched figures.
- Guide route crosswalk: 1536 → #28, 1537 → #29, 1538 → #30, 1539 → #34, 1540 → #33, 1541 → #35, 1542 → #15, 1543 → #6, 1544 → #22, 1545 → #24, 1546 → #23, 1548 → #5, 1549 → #68, 1550 → #1, 1563 → #79, 2416 → #88, 3645 → #31, 3648 → #9, 3670 → #102, 3738 → #16, 5161 → #11, 5162 → #97, 5165 → #110, 5166 → #111, 5307 → #64, 5308 → #71, 5310 → #61.
- Added direct GTA6GPS links where there was no existing individual GPS pin: 1344, 1354, 1358, 3757, 3670, 5165, 5162. Map providers are community sources; individual linked map destinations were obtained from directory entries, but live map rendering and exact browser text anchors have not been device-tested. The remaining twelve No Flusher identities require coordinate or screenshot reconciliation against the street-based records.
- Raul’s pistol is now documented as post-finale; the exact timing comes from the December 2 weapon directory. Randy screenshots describe one playthrough, not guaranteed spawn positions. No new wildlife location or exploit compatibility claims.

## December 3 — Additional collectible reconciliation
- Matched all 12 remaining street-named No Flusher tags to individual GTA Boss map pages; retain the three existing GTA6GPS pins and all original references. The 12 alternate maps do not resolve the corresponding GTA6GPS business-name pins. GTABase lists Downtown Pawn and Peewee’s Rockridge bathroom as extra markings; collectible credit Unconfirmed. No new IDs.
- Flamingo crosswalk: 1555 → #118, 1556 → #119, 5163 → #105, 5164 → #106, 5300 → #48, 5301 → #49. The paired park and Oceanarium entries are assigned distinct walkthrough stops within their shared encounter sites; verify the counter separately. Little Hardin south-end lead compared with #107–108, not assigned a new identity.
- Added GTA6GPS individual weapon references for EJ, Pete and Kirk. Gun Nut spawn and upstairs location refined. The FIB/FBI SM-69 name mismatch and UFO unlock are Unconfirmed as a match to ID 3709; no new pin assigned.
- No source changes or new IDs. Archive/data validation only; browser map rendering, firmware compilation and device testing not performed.

### Card and flamingo reconciliation

Card slots refer to the in-game progress menu, not app IDs. Slot matching uses the named card, color and location. Prior flamingo reconciliation notes are retained below; route numbers do not establish new checklist IDs. The two additional possible matches remain unconfirmed.

- ID 793: previous location: Kelly County, Gellhorn. On the fridge in the Starlet Motel kitchen.
- ID 915: previous location: Leonard County, Belville. In the garage northwest of Xero Food Mart. It can also turn up in a box on the pier south of Lake Leonida.
- ID 957: previous location: Kelly County. In the men's toilet in the northeast of Manifest Canyon.
- ID 958: previous location: In a toilet stall southeast of Bunch Farms.
- ID 959: previous location: Northern Riquezas Keys; small island, search sand beside lone chair (best-supported reported site).
- ID 960: previous location: Vice-Dale County. In a small garage in the northwest of South Vice-Dale County.
- ID 961: previous location: The Sandbars. On top of the pier on the largest northern Sandbars island. A meteorite sits under the same pier.
- Flamingo 1555: Beach beside wreck of Meerwunder on north side of southeast Featherstone island. | One of three nearby flamingos. In-game marker. At Meerwunder, begin beside the low rocks and sweep toward the water past the SCOOP container. The wreck guide identifies a figure in the shallows beside a fallen steel beam and rope coil; compare the three existing beach stops. Alternate wreck markers: Lummox County. Alternate search lead ID 4375 is a likely alias (same GPS steel-bar marker; compare figure at wreck); do not count it twice. At the east side of the wreck, inspect the ground beside the long fallen metal arm. 125-location route: #118.
- Flamingo 1556: Beach beside wreck of Meerwunder on north side of southeast Featherstone island. | Second of three nearby flamingos. In-game marker. Continue the search past the SCOOP container along the sand beside the hull. A second illustrated target is on the waterside edge of a white container marked BILGECO; compare the existing three beach stops. Alternate wreck markers: Lummox County. Alternate search lead ID 4374 is a likely alias (same GPS container-top marker; compare figure at wreck); do not count it twice. Leonida Guide stop 19: climb from adjacent container onto the BILGECO container holding the figure. Compare existing container-top marker before counting. Climb the adjacent container to reach the top of the BILGECO container. Climb onto the container just west of the fallen-arm pickup. 125-location route: #119.
- Flamingo 1563: Port Gellhorn / Draper Bay; summit of burning rubbish mound, beneath dark cabinet near three stacked waste blocks; older guide says refrigerator. | Community map pickup. Reported: this roughly 400 m southwest of Container Crane (2). labels the same fridge-and-rubbish-mound location Draper Bay, X -8032, Y 4300. Reported: the rubbish heap on a small island west of Port Gellhorn; approach by boat if necessary. A newer GPS trash-pile marker describes a dark cabinet by three stacked rubbish blocks; compare the fridge and cabinet clues before marking the pickup. GPS describes the top of the burning rubbish mound beneath a dark cabinet, near three stacked rubbish blocks; the other guides call the covering object a discarded refrigerator. district Draper Bay, game coordinates -8032, 4300 (provider system). Same rubbish-heap reference; not an extra pickup. County: Kelly. The Nov 26 GPS description instead identifies a black cabinet beside three stacked rubbish blocks at the top of the burning pile; compare the fridge landmark rather than assuming another pickup. current directory specifies cabinet beside three stacked waste blocks at the summit of the burning mound; compare older fridge landmark. Search the summit first; the cabinet and earlier refrigerator descriptions are competing landmarks for the same reported mound. 125-location route: #79.
- Flamingo 2416: Northern Port Gellhorn: yellow bungalow on Gellhorn Avenue; compare the rooftop map pin. | Search southeast of the Old Post Road water tower. The other rooftop marker lies about 100 m northwest of Car Wash. Shoot from the street or climb to the roof. County: Kelly. 125-location route: #88. North of Wasteland Off-Road; roof by a couch.
- Flamingo 5165: Grayson, Lummox; map X -5502, Y 6976. | Search outside the residence near the station. Community map lead; verify the breakable figure. 125-location route: #110. Northeast of Ledford Motorcycle Workshop.
- Flamingo 5166: Moreau, Lummox; map X -3812, Y 7442. | Look for the ornament lying horizontally on a riverside boulder. Community map lead. 125-location route: #111. North bank northeast of 247 Gas - West Kalaga.
- Flamingo 1536: Southeast Belpoint island, at the end of the docks. | Look along the dock planks at the water edge. One of six separate Belpoint pickups; shoot the black-and-white-beaked figure. Check beside the body at the pier tip. A filmed Mariana route also identifies the hanging sign over the dock; inspect the space between the posts. GPS labels this dock under Capri; compare the Belpoint source map. 125-location route: #28.
- Flamingo 1537: Southeast Belpoint island, among the houses where flamingos are being burned. | Search in front of the large white house, away from the burning beach container. This is distinct from the small-white-house pickup. Check near the raised front steps; the filmed route shows a pickup beside the steps. GPS labels this house under Capri; compare the Belpoint source map. Reported: the Max Manhours sign as the landmark at the burning-house group. 125-location route: #29.
- Flamingo 1538: Southeast Belpoint island, at the houses near the burning flamingos. | Check the outer corner of the smaller white house. The large white house has another separate flamingo. Inspect the side window and nearby bin at the corner; the filmed route shows a lit window. GPS labels this house under Capri; compare the Belpoint source map. Reported: a motto sign at the smaller house; distinguish from the Max Manhours sign. 125-location route: #30.
- Flamingo 1539: Southeast Belpoint, beach with the burning cargo container. | Look INSIDE the burning beach container; a separate pickup lies outside near the campfire and chair. Approach the open end of the container on the sand; look low inside. Reported: the container beach halfway along the western side of the island; older guides call it southeast. Use the burning cargo rather than compass wording. 125-location route: #34.
- Flamingo 1540: Southeast Belpoint beach, outside the burning flamingo container. | On the ground near the fire, a body and an overturned camp chair; the pickup inside the container is separate. The filmed route shows beach furniture beside the overturned chair. For a complete Belpoint sweep, check the pier, both white houses, and then the three beach-area figures; verify six total in Progress. Alternate search lead ID 2535 is a likely alias (same fire-side pickup and GPS pin); do not count it twice. The western-halfway-beach route in groups this campfire with the burning container; older sources describe southeast Belpoint. 125-location route: #33.
- Flamingo 1541: Southeast Belpoint beach, shallow water beside the burning container. | Look ON TOP of the yellow shipping container in the water, not the burning one on shore. Distinct from the two shore pickups. A filmed route approaches the offshore container from the water; check the top first and the opening if needed. If only five of the six southeast Belpoint figures counted, revisit the small house corner and the separate yellow offshore container. The route groups the shallow-water figure with the western-halfway-beach burning-container site; direction differs from older descriptions. 125-location route: #35.
- Flamingo 1542: Eastern edge of Watson Bay, beside the motel building. | Search the motel southwest corner among trash. The table, candlelit room and damaged-wall flamingos elsewhere in Watson Bay have separate entries. Look behind motel in rubbish heap. The screenshot-based guide places the rubbish against the southwest wall. Barred window and rubbish bags/boxes mark the motel corner. County: Mariana. GPS landmark: southwest motel corner nearest Paradise RV Park Bar, among discarded rubbish. 125-location route: #15.
- Flamingo 1543: Garden of the eccentric house in central Key Lento. | Eccentric house with lights, inflatables and lawn ornaments. Shoot the single black-and-white-beaked bird from the street; yellow-beaked figures are decorations. GPS also describes the right-hand staircase; Reported: the house about 100 m southeast of Chip's Body Shop. Separate GPS entrance-stair marker 918220 is another search lead; exact overlap unknown. Look for purple and blue lights at the stair rail, multicolored porch rails and a giant pink inflatable. GPS marker 918185 locates the decorated-house stairs. The Surfside Drive guide identifies the right-hand figure at the decorated house. An illustrated route shows a decorated property near the Wonder Whale area with a large rooster ornament. Compare the house and the actual breakable bird; the location match is provisional. Push Square stop 5 identifies only the right-hand bird; the entrance-stairs lead ID 3794 is not proven to be a second figure. County: Mariana. video: map 1:13, porch at 1:18; this is a different property from the northern white-house stop. Leonida Guide illustrated stop 3: look in the crowded yard beside a large rooster ornament near Wonder Whale. 125-location route: #6. South of The Wonder Whale.
- Flamingo 1544: Capri, Fortuna Street: front garden south of Tortoise Lake. | Look for pumpkins, hay bales, coffin and decorated driveway car. About 250 m northwest of Xero Gas Station; Chang Thai & Sushi is nearby. Identify the breakable figure among the ornaments. 125-location route: #22. North of Capri Classic.
- Flamingo 1545: Front garden of locked house immediately west of Volcano Coffee Co. | Clovis Way lawn northwest of La Costa is an alternate reported location; it may be the same figure. The house is reported blue; inspect the middle of the lawn ornament group. Alternate pin is district-level only; use the existing pickup marker and written clues for the actual search. Clovis Way alternate: look for a peacock ornament beside a curved driveway on the northwest peninsula; overlap remains unresolved. 125-location route: #24.
- Flamingo 1546: Outside La Costa, southwest Capri, about two blocks southwest of Hair By Clair. | Vela Rota Drive, in the lawn display outside La Costa; look for the white-and-black beak. Reported: this a hotel entrance garden (marker 60). Alternate pin is district-level only; use the existing pickup marker and written clues for the actual search. The curved brick drive beside the La Costa sign lies southwest of the green roundabout. Reported: the La Costa footage includes a collection notification; use the counter to distinguish it from nearby lawn ornaments. 125-location route: #23.
- Flamingo 1548: Shoreline near the bridge toward Key Lento. | Also search a shoreline puddle on the small key toward Mile Zero; route reports may describe the same figure. Reported: the break in the low seawall; aim into the rocky shallows from the shore. Alternate pin is district-level only; use the existing pickup marker and written clues for the actual search. The illustrated route approaches the southern shore below the inland lagoon. screenshot identifies the rocky shallows within the low seawall gap. 125-location route: #5.
- Flamingo 1550: Riquezas Keys. Enter the house beside the radar dish on the large southwest island. | Marker 918017. Check the accessible bunker beside the radar dome on the southern road loop, west of Mile Zero Air Station. Look for bird-warning graffiti and a sink in the candlelit room. Door number may be B-207 or D-207; minimap: Warehouse. Check the other candlelit pickup before counting. County: Mariana. 125-location route: #1.
- Flamingo 3645: Belpoint Island; climb the lighthouse. | Climb the ladder to the gallery around the lighthouse lamp. Check for the black-and-white beak and destruction credit. Separate from the six southeast beach and house pickups; the other lighthouse-top map lead may match this one. 125-location route: #31.
- Flamingo 3648: Surfside Drive, south of the north-bridge yard. | Look outside the house for a standing flamingo. Route-video report; compare with the eccentric-house and fire-hydrant pickups. Additional Key Lento map leads: mailbox (GPS 918472) and wall (GPS 918097); check whether these are separate from the existing yards. GPS also lists pin 918098 (X -4151, Y -7427); compare nearby yards. A separate filmed stop on the eastern side of Key Lento shows a planted corner near a pale building and a short fence rail by the docks; compare with this and nearby yards. Reported: a pale green house near the waterfront bend; inspect the grass below the window by the low palms. separately maps an eastern front garden (IG6_000822) and a western waterfront garden (IG6_000820); compare the eastern pin with the Surfside stop. The illustrated route locates a white-house corner south of Key Lento Kahuna; compare the existing Surfside pin before marking. Reported: a white house corner south of Key Lento Kahuna as a possible match; confirm the pictured property before checking this entry. video: Surfside Drive map 1:03, white-house mailbox and stone-edged flowerbed at 1:08; compare mailbox lead 3793. GPS directory pin 918097: Fleeca wall. 125-location route: #9. South of Key Lento Kahuna.
- Flamingo 3738: Watson Bay; large excavation behind house. | Inspect the construction pit. Map-reported pin 918628. County: Mariana. The updated GPS list identifies Globe Oil Gas (Watson Bay) as the nearby landmark. GPS nearest landmark: Globe Oil; compare the excavation behind the house. 125-location route: #16. Southeast of Globe Oil.
- Flamingo 5161: Corsair Key, Mariana; map X -1637, Y -4853. | Check among the living birds for a breakable ornament. Community map lead; compare the Key Lento northeast shoreline report before counting. 125-location route: #11. Southern tip of Corsair Key.
- Flamingo 1549: La Perle, Vice City. Northwest of Tyrone's apartment, inside the C-shaped building's courtyard. | At ground level near the middle of the C-shaped block. Look for the black-and-white beak; do not confuse it with ordinary decorative flamingos. County: Vice-Dale. 125-location route: #68.
- Flamingo 5162: Belville, Leonard; map X -1314, Y 2989. | Check the front of the mapped residence, near the commercial district. Community map lead; confirm a separate counter increase. Nov 27 GPS places the Belville front-yard report near Empowered Electronics, approximately X -1308 Y 2984; compare prior coordinate before marking. 125-location route: #97. North of Empowered Electronics.
- Flamingo 5163: Richard Barebone State Park; map X -83, Y 5723. | One of two reported figures at the shared park marker. Check both ornaments and verify each separate destruction. County: Leonard. East shore near the wreck: inspect the rock just north of the wreck. 125-location route: #105.
- Flamingo 5164: Richard Barebone State Park; map X -83, Y 5723. | Second reported figure at the shared park marker; separate placement is undocumented. Check the counter before marking. County: Leonard. East shore near the wreck: search the ground inside the wreck itself. 125-location route: #106.
- Flamingo 5300: Vice City Oceanarium. | Inspect the green storage box beside the railing. Inside the aquarium, check the north edge of the long flamingo pond near the green cart. 125-location route: #48.
- Flamingo 5301: Vice City Oceanarium. | Check behind the green box, separately from the figure beside it. Check the second figure by the same green cart on the north side of the long pond. 125-location route: #49.
- Flamingo 5307: Bayside, building with chess game. | Take the elevator to the chess area. 125-location route: #64. Sumerian Hotel, floor 5, south side.
- Flamingo 5308: Vice Decor District, Nola building. | Reach the roof via the east ramp. 125-location route: #71. Stairs and escalator east of Nola.
- Flamingo 5310: Vice City, Zotico's Bar. | Check outside the entrance. 125-location route: #61. Roadside barrier south of Zotico’s.

### Prior card location notes

- Card 912: 912 | J.D. Wild | South West Lummox County, Grayson. Yellow box on the back deck of one of the houses north of the Pay 'n' Spray. | Alternate J.D. Wild pickup: northwest of Manatee Motel, follow the short curved side road to the ruined shack near Aminita Road. Search inside the dead alligator's mouth, not the shelves. The Grayson and shack copies satisfy the same card entry; check it only once. Map image marks the Grayson pickup; the second reported map shows the Grassrivers shack. Additional named Hamlet marker places the card in a wooden shed beside a dead alligator; compare the existing alternate shack report. Progress slot: 11. Pawn value: $20. Push Square independently identifies the Aminita Road settlement south of Hamlet and the decapitated reptile as the landmark. The Grayson container remains an alternate for the same card.
- Card 913: 913 | Shovel | Kelly County, Port Gellhorn. Trailer on Wild Hog Point. | Inside the beach trailer, inspect the small table between the living-room chairs. Named marker describes a pickup between two small sofas; compare with the beach-trailer living-room table. Push Square places the isolated trailer on the western portion of Wild Hog Point.
- Card 914: 914 | Blood Smith | Kelly County, Manifest Canyon. At the top of a treehouse. | The treehouse has a red tarp; inspect the floor next to the magazine pile. Approach the camp east of Rodgers Ranch & Shooting Range; ascend both ladders to the red-covered treehouse. map #427: Kelly County; red-tarp treehouse floor near magazines.
- Card 915: 915 | Chico Bonez | Leonard County, Belville. In the garage northwest of Xero Food Mart. It can also turn up in a box on the pier south of Lake Leonida. | Alternate copy: Lake Leonida, southern shore. Follow the T-shaped jetty to its right-hand side and inspect the container. This and the Belville garage are two reported locations for the same Chico Bonez card; mark it only once. Additional reported pickup: Grisette Ave, Hamlet; behind the green-and-white home, search the wooden spectator stands at the backyard wrestling ring. This is the location marked by; other reported copies remain alternatives. The individual Hamlet marker corroborates the spectator-stand report; search near the drink can. Photo guide places the wrestling venue behind a white/green Grisette Ave house; check the timber spectator stands. Push Square confirms the Hamlet ring east of Boone Speedway; inspect its spectator benches. Prefer this illustrated lead to the unresolved garage/pier alternatives. map #173: Hamlet; wrestling ring seating.
- Card 916: 916 | Judas Sterling | Vice City. On the roof of the abandoned stadium south of Gloriana Key. | Check the stone canopy over the waterside bleachers, beside a gnome. County: Vice-Dale. Enter Aqua Stadium, climb from the seating area to the elevated platform, then take the ladder; the card is immediately left on reaching the roof. map #198: Gloriana Key; stadium upper walkway ladder, hammer and gnomes.
- Card 917: 917 | Axel Hughes | West Ambrosia. Backyard of a green and white mobile home. Black couch. | County: Kelly. The photographed mobile home is southeast of Biff's Gun Supply; inspect the discarded sofa outside. map #368: Port Gellhorn.
- Card 918: 918 | Cherry O'Glade | Check inside the abandoned train car on the tracks at the southern corner of Breakwater Quarry. | Pawn value: $75. Push Square identifies Seabell Avenue beside the abandoned yellow railcar; the card is on the interior floor. map #339: Mariana County; disused railway car.
- Card 919: 919 | Chrissy Deangelo | Front porch of Boulder Cabin by the door and a backpack, east Mount Kalaga National Park, near a river. | Push Square corroborates the porch pickup beside the entrance to Boulder Cabin.
- Card 920: 920 | Danny McLean | East part of Watson Bay's north island. Beneath the punching bag by a magazine in a small workout area beneath a red house. | Pawn value: $20. Push Square describes the same red-house gym pickup but calls the area western Watson Bay; Warp Pipes places it on the eastern side of the northern island. Use the building and workout-area landmarks rather than the broad direction alone.
- Card 921: 921 | Katie K | Rockridge. Corner of a roof ledge above the entrance of the Harper Simmons Legal Services building. | County: Vice-Dale. Enter Harper Simmons near Fleeca Field, use the elevator just inside on the right, then take the roof doorway opposite the stairs. Turn back toward the outdoor chairs and radio; inspect the wall.
- Card 922: 922 | L.Heavy | Northwest Watson Bay. Ledge under a crane by a ladder over the water. | County: Mariana. Reported pawn sale: $20 (source L. Heavy, same set and Watson Bay location). Climb the crane ladder and follow the walkway to the ledge with an ashtray and discarded cans. map #047: La Perle; portable blue toilet.
- Card 923: 923 | Luke X | South West Lummox County. Dresser by a bed inside a red and gray mobile home near SR-73. | Push Square corroborates the bedroom bedside cabinet in the southwestern Lummox trailer. map #490: Lummox County; trailer bedroom.
- Card 952: 952 | Kalvyn | Vice City, Crosstown. rooftop of Big House Storage Inc / small phone box by the stairwell door. | Alternate pickup: Decor District, accessible building west of Roval Jewelry. Check the yellow container against the north wall. The Crosstown rooftop and Decor District copies satisfy the same Kalvyn card entry. Progress slot: 1. County: Vice-Dale. Contest year: 2016. A third reported pickup is on the low central rooftop of Harmony Plaza, Atlantic Avenue, Ocean Beach. All reported copies must match the same standard slot. Alternate illustrated pickup: Harmony Plaza on Atlantic Ave, lower central roof in southern Ocean Beach.
- Card 953: 953 | Chastity | Vice City, Decor District. On a table at the back of a neon-lit garage full of robots, northeast of Stockyard Speedshop. | GPS corroborates the table at the back of the robot room. Progress slot: 2. County: Vice-Dale. Robot-doll encounter: a warehouse north of Stockyard with MVP PARKING signage. A Jason visit around 02:39 was reported; robots emerge from crates and may block the exit. Look for the Chastity card at the rear and verify the card name. Timing is a reported example, not a confirmed requirement. Contest year: 2015. A separate photographed Salton lead is the red bin below the display mannequin at Lusting Sensations, Westbrook Drive; retain the robot garage as the other reported copy. Alternate illustrated pickup: outside Lusting Sensations on Westbrook Dr, Salton; red trash bin beneath mannequin hand.
- Card 954: 954 | Kalisha (Silver) | Lummox County, Bonanza. At the end of a dock southwest of the town. | Progress slot: 11. Contest year: 2013. map #488: Lummox County.
- Card 955: 955 | Drake (Silver) | Mariana County. Beside a tent on the small island east of the Key Lento Pay 'n' Spray. | Reported: sand beside the tent and chair on a small island southeast of Key Lento; compare with the east-of-Pay n Spray clue. Other card variants: Gold, Bronze. Each grade counts separately. Pawn value: $300. Contest year: 2019.
- Card 956: 956 | Drake (Gold) | burnt-out hut east of MacAlister Gold Mine. | Reported: the wooden workbench in the ruined mine-area house. The named Gold marker confirms a ruined enterable house in Lummox County; retain the mine-area directions. Other card variants: Silver, Bronze. Each grade counts separately. Contest year: 2019. Illustrated guide describes the mine-area derelict house’s wooden workbench; compare the existing burned hut.
- Card 957: 957 | Drake (Bronze) | Kelly County. In the men's toilet in the northeast of Manifest Canyon. | Reported: the men's restroom at Three Needles Recreational Area on Moonstone Highway; compare with the Manifest Canyon clue. Reported: the Bronze card in a Kelly County men’s restroom; compare the named guide location. Other card variants: Silver, Gold. Each grade counts separately. Contest year: 2019. map #439: Kelly County; bathroom.
- Card 958: 958 | Crystal | In a toilet stall southeast of Bunch Farms. | Reported: a red barn off SR-27, bathroom floor. Contest year: 2008. A player also reports a Port Gellhorn house with breakup graffiti after three encounters, but the images do not establish the pickup or trigger. Prefer the photographed SR-27 barn; three visits are not a verified requirement. Alternate illustrated pickup: restroom floor inside large red barn in northern Kelly County near SR-27.
- Card 959: 959 | Beverly (Gold) [reported] | Northern Riquezas Keys; small island, search sand beside lone chair (best-supported reported site). | America’s Next Top Hooker: Beverly gold legacy card, 2014 winner. The extracted game-text roster lists Beverly in bronze, silver and gold; and Reported: the gold slot. Earlier app name Dominant remains a disputed guide label, not a second slot. Search candidates: northern Riquezas islet by a chair; Watson Bay chair; older eXputer southwestern Riquezas island by sun lounger, radio and abandoned jet ski. Reported: X -7994 Y -5403 with a conflicting identity. Do not assume these locations are identical. If previously checked as Dominant, confirm Beverly Gold in Record before relying on the checkmark. Silver ID 960 and Bronze ID 968 remain independent. supplies an individual northern Riquezas island search marker (IG6_000506);, and favor this same chair-side site. Treat it as the first search, not proof that all older location reports refer to it. Reported pawn-shop value: $2,700 for this card.
- Card 960: 960 | Beverly (Silver) | Vice-Dale County. In a small garage in the northwest of South Vice-Dale County. | Reported: a cabinet in the detached garage behind the deserted Farmers Walk house. Other card variants: Bronze. Each grade counts separately. Contest year: 2014. Gold is represented by existing formerly Dominant; exact pickup disputed. Alternate illustrated pickup: barn-style garage behind abandoned house on Farmers Walk, northwest Bluegrass; second-lowest cabinet shelf. map #213: Vice-Dale County.
- Card 961: 961 | Angel (Bronze) | The Sandbars. On top of the pier on the largest northern Sandbars island. A meteorite sits under the same pier. | The Sandbars pickup is on top of the pier on the largest northern island; the meteorite fragment is beneath that same pier. Collect both separately. Reported: the front ledge of the oyster kiosk at Blue Shell Oyster Farms; compare with the Sandbars pier clue. County: Kelly. Contest year: 2009. Illustrated guide points to Blue Shell Oyster Farms on the northern Sandbars island, ledge outside oyster kiosk; compare pier location.
- Card 962: 962 | Angel (Gold) | Middle of Catalan Island. Rooftop railing of a large mansion. | Other card variants: Bronze, Silver. Each grade counts separately. Contest year: 2009. map #187: Rialto Islands.
- Card 963: 963 | Angel (Silver) | Small walled electrical yard by the road, behind the Dome Depot buildings in Big Pine. Ground under a chair. | Other card variants: Bronze, Gold. Each grade counts separately. Contest year: 2009. map #332: Mariana County.
- Card 964: 964 | Bambi | Western Ocean Beach. Harborside Ave. Ledge at the top of a staircase in the alley behind Ciao Mangione!. | County: Vice-Dale. Contest year: 2011.
- Card 965: 965 | Boris (Bronze) | Northern Washington Beach. Atlantic Ave. Staff break room behind the 247 store and Xero station. Dirty mattress. | County: Vice-Dale. Contest year: 2017. map #214: Vice-Dale County.
- Card 966: 966 | Boris (Gold) | Southeastern North Mariana County. NW 3rd Ave. Ledge at the entrance of a small building in an abandoned lot. | Other card variants: Bronze, Silver. Each grade counts separately. Contest year: 2017. map #336: Mariana County.
- Card 967: 967 | Boris (Silver) | Southern Millport. Chestnut Dr. Big empty tank. Metal latch. | Other card variants: Bronze, Gold. Each grade counts separately. County: Lummox. Contest year: 2017. map #477: Lummox County.
- Card 968: 968 | Beverly (Bronze) | Above the burning fields in western Belville. At the top of a cell tower next to a fallen chair. | County: Leonard. Contest year: 2014. Other grades: Silver ID 960; Gold reported roster identity, exact pickup disputed.
- Card 969: 969 | Diego | Northern Tequesta. South Vice Ave. Tucked inside a magazine on the ground floor of the bridge control tower by the river. | Contest year: 2018. map #113: Tequesta.
- Card 970: 970 | Kalisha (Bronze) | Eastern Mount Kalaga National Park. Sleeping bag at a small woodland camp near Forest Mill Rd. | Other card variants: Silver, Gold. Each grade counts separately. Contest year: 2013. map #487: Lummox County; Mount Kalaga camp sleeping bag.
- Card 971: 971 | Kalisha (Gold) | Southeastern Capri. Capri water tower. | Contest year: 2013.
- Card 972: 972 | Sapphire (Bronze) | Western Ambrosia. Sycamore Ave. Basement bedroom of a large red farmhouse. Nightstand. | Other card variants: Gold, Silver. Each grade counts separately. County: Kelly. Contest year: 2012.
- Card 973: 973 | Sapphire (Gold) | Central Grassrivers. Small ledge of the stone tower on the west side of the road. | Other card variants: Bronze, Silver. Each grade counts separately. County: Mariana. Contest year: 2012. map #363: Mariana County; tower, use vehicle to reach damaged ladder.
- Card 974: 974 | Sapphire (Silver) | Check inside the trunk of a car crushed by a landslide at the MacAlister Gold Mine in Moreau. | Other card variants: Bronze, Gold. Each grade counts separately. County: Lummox. Contest year: 2012.
- Card 975: 975 | Skyla | Tequesta. SW 4th Ave. Beneath the pink chair at the reception entrance of the Velvet Palm Executive Motel. | County: Vice-Dale. Contest year: 2010. map #269: Key Lento; rooftop yellow container.
- Card 992: 992 | Vicki | Kelly County, Gellhorn. On the floor by the toilet in the Starlet Motel office bathroom. | Reported copy available through Chapter 2. Alternate mapped copy: Southside, at SW 10th Ave and SW 11th St; reach the tallest apartment roof and look beneath a chair. Vice Keys reports the same standard card can be picked up after Checking Out. Enter the side passage of the tan Southside apartment block, use the red compact car to reach the low roof, then climb to the skylight and blue patio chair. Do not count both copies separately. Progress slot: 1. Open Reported: a Vicki card copy on the Starlet Motel reception bathroom floor beside the toilet; compare the existing Gellhorn copy, not a new card slot. map #106: Southside. directory #464: Starlet Motel office bathroom behind reception; reported inaccessible after Chapter 2. Treat as an alternate lead, not an established cutoff.
- Card 993: 993 | Mario | Southside. On the edge of the roof of the Vice-Dale County Water and Sewage building on the edge of VCIA and Southside. | Alternate location: X -2154.7, Y -1876.2. Card profile: ladies-night performer. map #225: Vice-Dale County.
- Card 994: 994 | Harley | Kelly County, Port Gellhorn. On the seat of a small booth on the east wall Delights strip club; can still be collected later by re-entering. | Progress slot: 3. Pawn value: $20. Alternate location: X -6363.3, Y 3578.9. map #200: Bluegrass; funeral home roof.
- Card 995: 995 | Cyrus | VCIA. On the side of the fridge in the kitchen of the second to last apartment on the right side of the top floor of the Park Apartments building in eastern VCIA. | Alternate location: X -1637.8, Y -580.8. Card profile: ladies-night performer. VicePulse identifies a Park Apts third-floor Cyrus pickup beside Octane Plutus; El Joven Blvd is the additional street clue. map #085: Salton.
- Card 996: 996 | Amber | Kelly County, Draper Island. South edge, yellow phone box on the north side of a building near the road guard posts. | Alternate Amber pickup: Ocean Beach, west of Cafe Orquidea. Climb the stairs in the adjoining building farther west, drop onto the target roof, and check its yellow container. This is another copy of the Draper Island card, not a second checklist item. Another named map report places Amber at the Agricore mining tower in South Leonard County, beneath a chair on the entrance ledge. Progress slot: 5. Alternate location: X -1854.8, Y 1565.9. map #531: Leonard County.
- Card 997: 997 | Lance | Ocean Beach. On top of the desk in the lifeguard stand on the south coast of Vice Beach. | County: Vice-Dale. Alternate location: X 2188.4, Y -497.8. Card profile: ladies-night performer. map #159: Ocean Beach.
- Card 998: 998 | Crystal | Downtown. On top of a stone balcony under a chair in an alleyway off of East Royale St in Downtown. | Alternate location: X -478.3, Y -163.7. map #027: Downtown.
- Card 999: 999 | Tracy | Vice City, Salton. rooftop room on the upper floor of the building east of the Hit 'n' Run VC - Salton race start. | Alternate map report: east Salton, the riverside Vice-Dale Water Dept. building, upstairs storage-room floor. For free roam access, the rear ladder of the Water Department reaches the rooftop level; check the upstairs room near the folding chair. Progress slot: 8. Alternate location: X -1235.8, Y -413.6. map #097: Salton.
- Card 1000: 1000 | Nevaeh | Lummox County, Bonanza. South of town, building half falling off a cliff. | Search the workbench in the damaged barn. Progress slot: 9. Alternate location: X -3896, Y 8338.1. map #495: Lummox County.
- Card 1001: 1001 | Kandi | Little Cuba. On top of the toilet in the bathroom of the first apartment on the second floor above Farmacia Tu Salud on the corner of Northbrook Dr and NW 4th Ave. | County: Vice-Dale. Alternate location: X -1204.8, Y -40.2. map #059: Little Cuba.
- Card 1002: 1002 | Perla | Balsero. On top of an electrical box against the control building above the trainyard in northern Balsero. | County: Vice-Dale. Alternate location: X -2331.2, Y 1471.5. map #544: Leonard County.
- Card 1003: 1003 | Lucky | La Perle. On top of a dresser next to a bed in the bedroom of the mobile home on the corner of Caldonia Blvd and NW 9th Ave in La Perle. | Alternate location: X -729.7, Y 1573.5. Card profile: ladies-night performer. map #049: La Perle.
- Card 1004: 1004 | Daisy | La Perle. On the side of a cork board on the wall of the kitchenette in the back of the Xero gas station in northern La Perle. | County: Vice-Dale. Alternate location: X -607.3, Y 1917.9. map #040: La Perle.
- Card 1005: 1005 | Jason | Port Gellhorn. Delights Cabaret restroom counter. | Help the Delights dancers during Chapter 2; after the Chapter 3 reopening text, search the restroom counter. County: Kelly. Alternate location: X -6381, Y 3587.5. map #384: Port Gellhorn.
- Card 1006: 1006 | Thelma | Key Lento. Find the gray tower between the waterfront and highway, near Nifty Threads Islandwear. Climb over the chain-link gate by the Badger building and enter the warning-marked gray tower door. | Climb the interior ladder to the control room. Thelma is on the desk between the control cabinet and small TV, beside a pink magazine. The SM-69 Sniper is outside on the balcony. Alternate report places the pickup at the top of the tower rather than the control room a floor below; inspect both. eXputer lists slot 4 for the Key Lento control tower pickup. Confirm displayed identity and grade. County: Mariana. Pawn value: $20. Alternate location: X -2644.2, Y -6033.4. map #272: Key Lento. directory #273: Key Lento; rear yellow container (alternate). Possible alternate or duplicate marker; no additional collection credit. A pawn-shop map screenshot reports $20 after this pickup; the illustrated tower approach uses stairs and two ladders.
- Card 1007: 1007 | Nicole | Vice-Dale County, Hamlet. In the top right apartment of the middle row of buildings south of the prison. | On Formosa Ave, check the middle apartment block, second unit from the right; search the bedroom nightstand. Alternate location: X -2686.1, Y -3176.5. map #182: Hamlet.
- Card 1008: 1008 | Chip | Watson Bay, Kingston Rd riverside house; bathroom toilet-seat report. Alternate guide places Chip in a bedroom of the north-end house. | Alternate report: the riverside house off Kingston Rd, bathroom toilet seat. Room location differs between guides. Alternate location: X -4928, Y -2996.3. Card profile: ladies-night performer. map #305: Watson Bay.
- Card 1009: 1009 | Cleo | Lummox County. building south of Kalaga Reservoir. | Reported at Dawson Dam near Kalaga Reservoir; check the supply closet. At the reservoir building, inspect the large battery against the rear wall of the supply closet. Alternate location: X -2879.4, Y 6549.1.

### Card progress and meteorite reconciliation (2026-12-04)
Progress numbers follow the in-game-order lists; route numbers were not used. Georgia (Purple) matched Georgina by construction-site location; color terminology otherwise retained. Immigrintasma (Blue) and Oskar Wolff (Teal) match the location for slots 24 and 5 respectively; source color labels differ or are absent. No IDs allocated. GTABase lists 153 markers; GTA6GPS lists 51. Counts include groups or alternate reports and are not a game total. The helicopter and toilet wreck references remain separate pending identity confirmation.

Prior mixed card notes:
- 634: reported slot 18 for this pickup. Guide Pink variant matches the apartment; confirm Dusty Pink artwork.
- 1075: eXputer lists slot 20 for the Permit Keys boat party; source does not name grade pickup. Confirm displayed identity and grade.
- 1104: eXputer lists slot 6 for the Deep Red, Hoffman Observatory pickup. Confirm displayed identity and grade.
- 1107: eXputer lists slot 17 for the rear of construction building; source does not name grade pickup. Confirm displayed identity and grade.
- 1113: reported progress-list slot 15 (guide spells name Captain Kreuks; catalog Krueks).
- 1176: eXputer lists slot 5 for the hunting-supplies noticeboard; source does not name grade pickup. Confirm displayed identity and grade.

Prior meteorite notes (retained for reconciliation):
- 2419: Approach the whale to trigger the reported burst; search the sand among the objects it expels.\nAmong the expelled debris, look by the wheelchair on the sand. The GPS region label differs from the Capri report; verify the actual whale site.\nAlternate location: beached whale.\nCurrent GPS directory describes a beached whale near Gellhorn International Raceway expelling a fragment; this district differs from the Capri shoreline report. Do not use the raceway marker to certify the Capri site.
- 3654: Enter the main fuselage and inspect the seating area. Map-reported pickup.\nThe aircraft report specifies a seat inside the main fuselage.\nCounty: Mariana.\nAlternate location: jet dive site (seat).\nAlternate location: fragment at the jet dive site — Seat in the Fatal Incursion fuselage.\nReported fragment rests on a passenger seat within the main fuselage.
- 5296: Dive from the yellow platform; collect the fragment under the structure before entering the hatch. Separate from the safe pickup.
- 5299: Dive from yellow platform with scuba gear. Fragment beside the computer.
- 5320: Search the cargo hull southeast of the helicopter wreck.
- 5321: Dive beneath the submarine.
- 2050: Selkie Hole has five separate underwater fragments. With scuba gear, enter the underwater tunnel from the entrance-dock side; search the passage for the first two fragments before surfacing inside the cave. Mark this entry only for one pickup actually obtained. Check near the mouth of the submerged passage before swimming deeper. The map also reports a fragment near the cave entrance. Five individual community map pins are available from Chunk 1. Map order is not collection order; exact numbering is unresolved. Mark each entry only after obtaining a distinct fragment.\nCounty: Kelly.\nmaps only the cave entrance search area; this is not a sixth pickup and does not assign an individual cave pin to Chunk 1.\nA filmed route shows a pickup amid pale rock formations before the Explorer's Knife; another appears in a low, dark passage afterward. Their numbering against the five map markers is uncertain.
- 2051: Second pickup reported in the initial submerged tunnel at Selkie Hole. Search the tunnel passage before surfacing inside the main cave. Guide gives no individual coordinates for either tunnel fragment; count each actual pickup separately. The five community map pins describe a shared cave route; the app retains up to four references per entry. Map order is not collection order; exact numbering is unresolved. Mark each entry only after obtaining a distinct fragment.\nCounty: Kelly.\nThe additional cave-access map is under ID 2050; the cave group pins describe shared navigation and their pickup order is not established.
- 2052: After finding two pieces in the entrance tunnel, surface inside Selkie Hole, face the deep central pit, and dive again. Search the lower waterways for three more fragments; precise positions of pieces 3-5 are not individually mapped. Mark only when collected. The five community map pins describe a shared cave route; the app retains up to four references per entry. Map order is not collection order; exact numbering is unresolved. Mark each entry only after obtaining a distinct fragment.\nCounty: Kelly.\nThe additional cave-access map is under ID 2050; the cave group pins describe shared navigation and their pickup order is not established.\nNov 27 GPS route: surface after the previous pickup, then dive through the central hole again to reach the third piece.
- 2053: One of three separate fragments reported in the deep central pit waterways of Selkie Hole. Surface inside the cave after the first tunnel, turn toward the large pit, dive again and sweep the submerged branches. Individual placement is not confirmed. The five community map pins describe a shared cave route; the app retains up to four references per entry. Map order is not collection order; exact numbering is unresolved. Mark each entry only after obtaining a distinct fragment.\nCounty: Kelly.\nThe additional cave-access map is under ID 2050; the cave group pins describe shared navigation and their pickup order is not established.\nNov 27 GPS route: surface and return through the central opening to reach the next piece rather than assuming the previous position is the next credit.
- 2054: Last of five reported Selkie Hole underwater pickups. After the two initial-tunnel fragments, use the deep central pit for the remaining three; search unvisited branches and verify each pickup in-game. Exact per-fragment coordinates are unavailable. A map reports a fragment near the cave exit before the lake; compare collected pieces. The five community map pins describe a shared cave route; the app retains up to four references per entry. Map order is not collection order; exact numbering is unresolved. Mark each entry only after obtaining a distinct fragment.\nCounty: Kelly.\nThe additional cave-access map is under ID 2050; the cave group pins describe shared navigation and their pickup order is not established.\nNov 27 GPS route: take another surface-to-centre dive for the final reported piece; verify that the fifth distinct fragment was obtained.
- 2073: Guide-listed chunk #26; inside the downstairs office of the Sands of Time retirement home, beyond the pool table. Another current route guide places a meteorite here; use Focus at night if it is hard to see. Full game total unknown. The office pickup is beside the pool table; the outdoor pool has a separate reported fragment. Map reference: about 250 m north of Leith River. now lists the fragment itself, rather than only a nearby landmark.\nInspect the office desk for the reported fragment.\nCounty: Leonard.\nReported: the lower office desk beyond the pool table.\nNov 27 GPS identifies the downstairs office beyond the pool table at Sands of Time.
- 2521: Look for the glow indoors after dark. Map reference: about 450 m north of Emerald Springs; GPS describes a second-floor pickup. Reported: the Emerald Springs Country Store area; the fragment is reported on the second floor after entering from the roof.\nCounty: Kelly.\nAlternate location: Ambrosia 7 (roof entry).
- 3656: Search the outdoor pool behind the building. This is separate from the office fragment.\nCounty: Leonard.\nAlternate location: pool (outside rear).\ndistinguishes the outdoor pool from the office pickup.
- 3657: Look beneath the partially buried concrete pipe.\nCounty: Leonard.\nlabels the partially buried pipe site Millport rather than Waning Sands. Compare these reports before counting separately.\nAlternate location: Waning Sands 6 (concrete pipe).
- 4288: Reported individual fragment below the rocket engine nozzle (pin 918818). Reported: the engine-adjacent search area; verify separate pickup in game. WAiNK scan is ID 1277.\nNew GPS route places the fragment at the rocket engine nozzle’s foot, near Moreau Hunting Ground.


### December 4 — Liberty City cards, fragment locations and flamingo routes
Map list numbers are not progress-menu slots. The three Liberty City sets remain incomplete for verified in-game slot numbering. Random yellow-box finds are not fixed pickup evidence. The 156 meteorite map markers do not establish a unique fragment total. The Sands of Time roof, Facility 5 southeast seabed, additional fishing-boat cabin and cave-exit locations require identity reconciliation before new IDs are allocated.

Previous wording retained for reconciliation:
- 672: Leonard County, Belville. In a phone box on the back of the Cellerica warehouse (large building east of Brilliant Cuts jewelry store). | Progress slot: 2.\nReported alternate standard Garth Buxton copy: check the southwestern dock of Little Hardin Island. Same card identity if the in-game grade matches.\nPawn value: $20.\nCard family: illustrated.\nNew illustrated alternative: Seabell Ave, Watson Bay, a red-and-white waterside trailer. Inspect beneath the porch chair; the Belville and Little Hardin reports remain separate leads.
- 675: Vice City, Port Vice City. On the big wooden table just Storage doors at Port VC Terminal on Gulf St, reached through the open warehouse shutter during the Chapter. | Map guide does not specify a color; the Port VC Terminal table matches. Reported: a Terminal E baggage-room central table; the earlier map refers to Port VC Terminal. Treat these as alternate reported pickups for this same card.\nThe warehouse access report names Chapter 5, Doggie Bag.\neXputer lists slot 23 for the Silver, Port VC Terminal pickup. Confirm displayed identity and grade.\nCounty: Vice-Dale.\nIllustrated guide independently names Terminal E baggage room at the northwest end of Port Vice City; use the central table. The older Chapter 5 shutter route remains a separate access report.
- 676: Key Lento, Mariana County. box in a garage in the middle of the island. | Alternate report: North Vice Avenue A bus stop, ground beside bench; Key Lento garage pickup: unknown.\nThe complete photo roster favors the North Vice Ave A stop in Downtown; inspect ground beside the bench. Do not assume the Key Lento garage is a second required pickup.\nmap #029: Downtown.
- 677: East Lummox County. Shoe rack at the back entrance of a gray house on the east side of Lake Tallaloko. | Other card variants: Gold, Silver. Each grade counts separately.\nThe illustrated roster corroborates the gray Lake Tallaloko east-shore house, specifically the top of the rack by its rear door.
- 679: Northwestern Capri. Second shelf of a storage cabinet on the garage wall of a pink house on Clovis Way. | The map directory identifies the Silver variant, but its marker URL retains the Purple label; verify the card color in-game.\nmap #426: Kelly County; bedroom in blue house with Buddy Krever ads.
- 682: Southwestern Watson Bay. Ledge under the privacy wall behind the blue apartment building on Longship Dr. | County: Mariana.\nReported pawn sale: $125 (source label Blue; variant match by name, set and location).\nmap #306: Watson Bay.
- 690: Shore Dr. Ocean Beach. Outdoor hallway on the second floor of the Atlantis Hotel. Half wall. | Other card variants: Gold, Bronze. Each grade counts separately.\nmap #158: Ocean Beach.
- 691: Oldby Island. Vineyard Dr. Beneath the chair on the middle roof by the roof door, behind Sole Bros Discount Footwear. | map #133: Vice Beach.
- 692: Eastern Belville. Corner of the garage of a white villa at the end of the Caravel Ct cul-de-sac. Counter. | Other card variants: Deep Red, Silver. Each grade counts separately.\nCounty: Leonard.\nmap #542: Leonard County.
- 694: Southwestern Balsero. Wooden table against the wall at the east end of the Tisha-Wocka Flea Market. | map #006: Vice City; market desk by radio.
- 713: Vice-Dale County, Hamlet. back room of LTD Food Mart. | Map guide calls this variant Blue; the Food Mart location matches. Reported: Alexander Avain inside the Hamlet shop; the guide identifies the Navy Blue variant.\nProgress slot 8; alias: Blue.\nPhoto guide places the LTD on Cicada Ave.
- 717: Key Lento, Mariana County. Enter the rectangular building immediately south of the Rusty Anchor and check the box inside. | Alternate reported location: upper rear balcony of the tan waterfront house on Catalan Blvd; check the corner sofa. This differs from the Key Lento report; verify the card identity before marking it found.\nComplete illustrated roster corroborates the Catalan Blvd waterfront-house balcony in Waning Sands; retain the Rusty Anchor lead as an unverified alternate.\nmap #514: Waning Sands.
- 719: Mariana County, Riquezas Keys. In the northern watchtower on the large southwestern island. | Another guide points to the rusted tower near the western shore of the southernmost island; verify the gold variant. Reported $3,150. Reported: a blue plastic chair on the tower platform as the pickup reference. A named Gold marker describes a pylon-top pickup without a specific region. Compare this with the existing Riquezas Keys tower report before counting another location.\nThe gold Noah Marcus guide identifies the radar-dome island as the landmark for the northern lookout; compare the existing western-shore tower clue.\nPawn value: $3,150.\nThe illustrated roster places the blue-chair pickup on the tower near the western shore of the southernmost Riquezas island; verify against the older radar-island report.
- 722: SW 4th St. Tequesta. Ledge of the top parking level by a pay kiosk, under the Vice Seven Condominiums. | map #110: Tequesta.
- 724: Ocean Beach. Thompson Ave. Beneath the folding chair by the roof door on top of the large commercial building. | Other card variants: Gold, Bronze. Each grade counts separately.\nmap #145: Ocean Beach.
- 727: NW 9th Ave. La Perle. Second-lowest shelf by the TV in the fourth apartment, third floor of the Imperial Plaza. | Other card variants: Gold, Silver. Each grade counts separately.\nPhoto guide: face southeast when locating the fourth unit.\nFacing southeast on Imperial Plaza's third floor, enter the fourth apartment; inspect the shelf beside the TV.
- 729: Garage home gym in front of a large villa on the peninsula northwest of Capri. Corner of the counter. | Other card variants: Bronze, Gold. Each grade counts separately.
- 735: Longship Dr. Southwest Watson Bay. Electrical box on the platform over the water between Yellow Jack Sports Bar and a shed. | Alternate clue: behind the ATM by a door at Yellow Jack Sports Bar.\nPawn value: $20.\nCard family: illustrated.\nFind the ATM off Longship Dr; the platform and electrical box lie behind it between the bar and shed.\nmap #321: Watson Bay.
- 753: Vice Beach, Washington Beach (Oldby Island). On a board in the upper hallway of Ajax Gym; reach it via the rooftop from Lucia's private room or the door behind the. | Map guide calls this variant Red; the Ajax Gym location matches. Map calls the card Red rather than Deep Red and places it on the wall during Blood Sweat and Gear; compare the Ajax Gym board.\nAt the upper gym level, search the board behind the treadmills.\nProgress slot 11; alias: Red.\nPhoto guide names Ajax Gym on Vickery Dr; third floor, door behind treadmills into staff corridor.\nVickery Dr Ajax Gym route: staff hallway accessed from the third-floor treadmill area; inspect the side of the corkboard.
- 755: Key Lento, Mariana County. On the fireplace of the break-in house in north-central Key Lento, the same house that holds Trigger Happy (Issue 99). | Inside the break-in house in north-central Key Lento, inspect the fireplace. The same Sunset Dr waterfront house also contains a Trigger Happy magazine copy on the dining table. Read the magazine separately. Reported: a cabinet beside the bookcase in the upstairs room; compare this with the fireplace report. Atlas lists the named pickup near Wonder Whale at X -2824, Y -6217; confirm against the existing house directions. A named Key Lento marker reports the card beneath an upstairs TV stand in a house requiring entry; compare the fireplace and cabinet reports.\nPush Square also reports a pickup beneath the TV; prioritize checking that position over the older fireplace report, but verify the card.\nPawn value: $20.\nThe complete illustrated roster favors the white Sunset Dr waterfront house in southwestern Key Lento, shelf beneath the television; fireplace is an older conflicting report.
- 761: Gulf St. Port Vice City. Staff hallway behind reception at Fire Rescue Station 35. Uniform shelf. | Photo guide names Fire Rescue Station 35 on Gulf St; staff corridor behind reception, top of uniform shelves.\nCheck the top of the corner uniform shelving in the staff corridor behind reception.
- 771: Check inside the safe on a dresser in the bedroom of a brown and tan camper under the I-97 bridge, between Crosstown and La Perle. | Named Gold marker reports a safe-side pickup; existing camper safe directions remain the primary clue.\nOther card variants: Silver, Bronze. Each grade counts separately.\nGPS reports a code clue at the door and a dog at the Gold safe site; compare the camper safe report before treating this as a separate location.\nThe illustrated roster corroborates the safe in the bedroom corner of the brown-and-tan camper beneath I-97; verify the local combination.
- 773: Grayson. Graveyard in front of the rundown church off SR-45. Leaning against an unmarked gravestone. | Other card variants: Gold, Silver. Each grade counts separately.
- 774: Longship Dr. Western Watson Bay. Glass ledge atop the tallest tower over the water of the Bitehouse restaurant. | Pawn value: $3,150.\nmap #320: Watson Bay; Bitehouse north roof tower top.
- 775: Eastern Gellhorn. Front porch railing of a large blue farmhouse near US-183. | A named Silver marker is near Leonida State Prison; compare the eastern Gellhorn farmhouse before marking.\nOther card variants: Bronze, Gold. Each grade counts separately.\nCounty: Kelly.\nmap #463: Kelly County.
- 2054: Selkie Hole / Emerald Springs | Search the remaining lower tunnels and the passage near the cave exit before reaching the lake. Exact position Unconfirmed.
- 2073: Waning Sands. Sands of Time retirement home. | Downstairs office beyond the pool table: inspect the desk. Separate fragment in the outdoor pool. Use Focus after dark.
- 2413: Watson Bay. Check the small cave just off the road. | Reported breakable flamingo inside the cave. A matching small roadside cave is mapped in Northern Grassrivers at X -4760, Y -2408. Compare the Watson Bay marker before marking.\nCounty: Mariana.
- 2513: Key Lento. Search the sand beside the washed-up carcass near a small water inlet. | meteorite pin 008. Reported: the carcass at Abismo Key, near the inlet.\nCounty: Mariana.\nSearch the seaweed on the sand a few steps inland of the water.\nAlternate location: Key Lento 7 (inlet carcass).\nAlternate location: Key Lento 7 — Sand near carcass and inlet.
- 2514: Goose Key. North shore near Mile Zero Air Station. | Check next to the carcass used for the WAiNK scan. pin 009. Also inspect trees by the air-station peninsula north-shore carcass. Map reference: about 500 m north of Weather Radar.\nAlternate location: Watson Bay 1 (Goose Key carcass).\nAlternate location: Watson Bay 1 — Goose Key carcass; source groups under Watson Bay.
- 3588: Watson Bay beach: under an overturned wooden dinghy near a partly submerged boat; pin #4. | Map reference: about 350 m west of Permit Keys.\nCounty: Mariana.\nAlternate location: Watson Bay 3 (dinghy).\nReported: a half-submerged boat beside the overturned dinghy.\nAlternate location: Watson Bay 3 — Upturned dinghy beside partly submerged boat.
- 3591: Key Lento: beneath spreading tree canopy at meteorite pin #10. | County: Mariana.
- 3595: Capri shoreline: dive or search below dock at meteorite pin #19. | Potential matching community report describes a small dock beside a hut and a pointing green figure; compare lead ID 4290 before treating these as separate fragments.\nAlternate location: Capri 6 (dock).\nAlternate location: Capri 6 — Beneath dock.
- 3644: East of Little Hardin Island, Leonard County. | Dive from the yellow platform, enter hatch and search the laboratory interior.
- 3656: Waning Sands, pool house with the pool-table office. | Search the pool behind the retirement home. A woman sunbathing there may offer a meteorite (Unconfirmed). Separate from the office pickup.
- 3671: Northern shore of Hyde Island. | Check beside the overturned white rowboat. Separate reported map stop from the western inlet bridge.\nCounty: Lummox.\nAlternate location: Ambrosia 11 (overturned white boat).\nAlternate location: Ambrosia 11 — Overturned white rowboat; source uses Ambrosia region rather than Hyde Island.
- 3672: Small rocky island in the Featherstone channel. | Climb to the summit and check for the glowing fragment; mapped search area.\nAlternate location: Ambrosia 12 (islet summit).\nAlternate location: Ambrosia 12 — Small-island summit; source uses Ambrosia region rather than Featherstone.
- 3741: Mariana County; paired flamingos at GPS pin 918457. | Look inside the wooden crate. One of two reported figures. Both records intentionally share one map pin near Boone Speedway; the guide describes two ornaments, one in a crate.\nThe updated GPS list explicitly places the two-figure site near Boone Speedway elimination races; the crate contains one figure.\nGPS now labels the crate pair near Boone Speedway: Elimination Races; preserve the Mariana region as a source label, not a verified county.
- 3742: Same paired site as the wooden crate; GPS pin 918457. | Look around the crate for the second figure; verify both breakable birds separately. Both records intentionally share one map pin near Boone Speedway; the guide describes two ornaments, one in a crate.\nMap: the paired site near Boone Speedway elimination races; compare the second figure with the crate pickup.\nGPS now labels the shared two-figure pin near Boone Speedway: Elimination Races; look for separate counter credit after the crate pickup.
- 3743: Port Gellhorn; mapped wooden terrace. | Check beneath the deck. Port Gellhorn route #2; reported site.\nCounty: Kelly.\nAlternate location: Port Gellhorn 8 (terrace).
- 3744: Port Gellhorn; water near a crate. | Dive beside the crate. Port Gellhorn route #4; distinct from the land crate report.\nCounty: Kelly.\nAlternate location: Port Gellhorn 10 (submerged crate).\nAlternate location: Port Gellhorn 10 — Submerged crate.
- 3746: Ambrosia; mapped roadside or terrain ditch. | Look for red glow in the ditch. Ambrosia route #18; Reported. Map reference: about 350 m southwest of Saint Attaway Islands.\nCounty: Kelly.\nAlternate location: Ambrosia 9 (ditch).\nAlternate location: Ambrosia 9 — Red-glowing ditch.
- 3782: Mount Kalaga; small cavern below a waterfall. | Inspect the cave behind or beneath the falls; exact waterfall unknown. The source is a community comment only; no exact map or waterfall name is confirmed.\nCounty: Lummox.
- 3793: Key Lento; GPS marker 918472. | Inspect behind the mailbox at the marked property. Compare with Surfside Drive and the north bridge yard; mark only if the counter advances. The illustrated property has a white mailbox on the eastern docks bend; look under the window in the planted rock bed.\nThe illustrated mailbox stop shows the figure in a front yard near the street-facing mailbox; compare the property before counting another mailbox target.\nCounty: Mariana.\nvideo 1:08 matches a mailbox beside the white-house corner; compare Surfside Drive ID 3648; no separate destruction established.\nGPS nearest landmark: Key Lento Kahuna.\nGPS nearest landmark: Kahuna; check near the mailbox.
- 3794: Key Lento; GPS marker 918220. | Check beside the entrance steps. Compare with the decorated-house pickup and nearby yards; distinct counter credit is unknown.\nCompare the decorated-house stairs in ID 1543; GPS pin difference alone is insufficient for independent credit.\nCounty: Mariana.\nGPS nearest landmark: Wonder Whale; the decorated property is the reference, not an extra pickup.\nGPS nearest landmark: Wonder Whale; inspect the entrance stairs.
- 3795: Watson Bay; GPS marker 918625. | Check directly at the doorway. Compare with the Kingston Road backyard and other Watson Bay stops; mark only for a new destruction.\nCounty: Mariana.\nGPS nearest landmark: Boiled Peanuts Stand; check the doorway.\nGPS nearest landmark: Boiled Peanuts; search at the doorway.
- 3796: Watson Bay; GPS marker 918627. | Look in the flower bed at the map pin. Verify the black-and-white beak and a new counter increase; may overlap a nearby yard.\nCounty: Mariana.\nMap: Jim's Mini Mart as the nearby landmark; inspect the flower bed.\nGPS nearest landmark: Jim’s Mini Mart; inspect the flower bed.
- 3911: Port Gellhorn; Gellhorn Outfitters, X -6763 Y 3937. | Position-only report. Check the marked property; may overlap another Port Gellhorn entry.\nCounty: Kelly.\nThe Nov 26 GPS directory identifies Gellhorn Outfitters as the nearest landmark; verify the marked property.\nThe Nov 27 map names Gellhorn Outfitters and shifts the listed coordinate to X -6763, Y 3937; original coordinate retained as an approximate prior reading.\nCurrent directory gives X -6763 Y 3937 for Gellhorn Outfitters, rather than earlier X -6756 Y 3927. Use existing map pin to compare.\nCurrent Gellhorn Outfitters landmark promoted to location field; older coordinate remains in notes.
- 5314: Little Hardin Island, Leonard County. | About 200 m south of St. Lucia Lighthouse; nearby yellow loot box.\nTwo figures lie in separate rocky shore hollows south of the lighthouse; compare the existing marker with route #107 and #108 before marking. Exact match Unconfirmed.
- 5318: Southeast of Gloriana Key. | Dive beside the tentacles surrounding the wreck.
- 5319: South of Key Lento. | Dive beneath the fishing wreck, east of Mile Zero.
- 5322: Southeast of Shoeless Keys. | Scuba dive at the yacht wreck.
- 5323: Southeast of Shoeless Keys. | Scuba dive at the sailing wreck.

## Weapon acquisition reconciliation — December 4, 2026

Monty’s later pool pickup and McClane access across endings remain unconfirmed. The Dumpster Lawyer guides disagree on encounter numbering; the three-location route is retained as a search route, not a mandatory fixed sequence. The GTABase weapon map links resolve to the shared directory in the available browser; only independently resolved item links were added as individual maps.

Previous descriptions retained for reference:

- 401 Mercenary LMG 6: Port Vice City cargo yard; northern yellow Scoop container. Approach from the waterside or climb the container stacks. | Machine gun. Sweat School cites a reported container identifier PCNU 623405 near the Bilgeco stacks, reached from the quay; the guide reports a Chapter 3 lock-cutting tool requirement. Container color differs between reports. / Reported in-game ratings: damage 6.8; accuracy 3.6; handling 2.3 (out of 10). / County: Vice-Dale.
- 422 Little Friend W-10 (Micro SMG): Sunlite Motel, Shore Drive, Ocean Beach; blood-stained room on the second floor. | Reported named micro SMG pickup; the unnamed Micro SMG lead may refer to another weapon. Sunlite Motel: reported crime-scene room on second floor. / County: Vice-Dale. / reported game ratings: damage 4.2, accuracy 3.4, handling 6.6, range 3.2, capacity 50. / enter via stairs below the red awning; right-hand upstairs room.
- 3751 Brian's 1922: Hamlet; rear of a ventilation business. | Reported personal sidearm; exact entry route unknown. / Published game stats: capacity 8; damage 5.5, accuracy 5.1, handling 8.1, range 4.6 (game ratings). / Unconfirmed / County: Vice-Dale. / Reported variant appearance: worn finish.
- 3752 Convict Kalinga .50: Barn north of Leonida State Prison. | Use the escaped-prisoners barn entrance; follow the collapsed underground passage to the dead prisoner. Reported free pickup. / Published game stats: capacity 7; damage 7, accuracy 4.2, handling 7.4, range 5. The collapsed tunnel is also reported as a direct approach near the prison. / Unconfirmed
- 3755 EJ's K17: Manifest Canyon; railway tracks. | Reported beside dirt racer EJ's body; exact spot unknown. / Published game stats: capacity 17; damage 4, accuracy 4.5, handling 8.5, range 3.8 (game ratings). / Unconfirmed / County: Kelly. / After the Chapter 2 armored-truck job, retrace the route to EJ’s crash site. Collect his K17 and $4,000. Exact recovery window Unconfirmed.
- 3756 Low Point Nipper .38: Little Cuba; roof opposite the Payday Loans store. | Look inside the ventilation shaft for Lucia’s prologue pistol. / Capacity: 8; damage 2.8, accuracy 3, handling 9, range 3 (game ratings). / County: Vice-Dale.
- 3766 Copperheads W-14: Millport; sporting-goods shipping container. | Reported suppressed rifle with Copperheads design; exact container unknown. / Published game stats: capacity 20; damage 5.8, accuracy 7.9, handling 5.2, range 6.3 (game ratings).
- 3760 Midlife Crisis VF5: Kelly County airstrip; smuggling operation. | Search the weapon case in the rear of a passenger van with two rear doors. / Capacity: 40; damage 4.2, accuracy 5.3, handling 6, range 4.5 (game ratings).
- 3748 Shack Attack W-14: Richardson Hunting Supplies, Big Pine. | Store variant; price unknown. Map: weapon retailer. / Published game stats: capacity 30; damage 5.8, accuracy 7.2, handling 5.5, range 6.8 (game ratings). / Reported variant appearance: tropical colors.
- 3753 DWNPLY's K17: DWNPLY encounter. | Reported white-and-gold pistol; acquisition trigger unknown. A guide points to Headliners as a possible acquisition encounter; the exact variant and pickup remain unknown. / Game stats: capacity 20; damage 4, accuracy 4.5, handling 8.2, range 4.1 (game ratings).
- 3754 Dumpster K17 MCD: Dumpster-dwelling NPC; location unknown. | Reported gift; encounter requirements unknown. Reported: the reported NPC gift; other guides still list the location as unknown. / Game stats: capacity 40; damage 4, accuracy 3.7, handling 7.1, range 4.5 (game ratings).
- 5269 Novak Laurent Haute Grandeur (Lacquered Blue): Northeast Millport port, off US-28. | Climb the container stack and search the rear of the closed upper container. Platinum and lacquered blue finish.


## Garage and northern flamingo reconciliation — December 4, 2026
- Baseline: Weapon Acquisition Refinement full archive. IDs 5598–5603 absent from all TSV first fields and existing progress ranges. Garage count 21; flamingo rows 123 (including unresolved leads); Endings rows 14.
- Five named pickups (routes 104, 114–117) have no matching named entries in the baseline. Unnamed legacy search leads may overlap; the total is not a unique-pickup count. Saint Attaway’s two figures share a cave-entry map.
- PowerPyx describes McClane access in Chapter 2; GTABase lists post-story access. Both retained with the earlier access marked Unconfirmed.
- Garage coordinates are community map values, not in-game navigation input.

### Previous runtime descriptions
- garages.tsv / 80: Mitchell Auto Center | Historic Route 628, Kelly County. | Buy price $5,000 regular / $4,000 discounted; 1 parking slot; Available after Daily Driver (Chapter 2) through Vice City Real Estate.
- garages.tsv / 81: Persistence Road Garage | Persistence Rd, Belville, Leonard County. | Buy price $9,500 regular / $7,600 discounted; 1 parking slot; Available after Daily Driver (Chapter 2) through Vice City Real Estate.
- garages.tsv / 82: 7th Avenue Garage | Salton, Vice City. | Buy price $15,000 regular / $12,000 discounted; 1 parking slot; Available after Daily Driver (Chapter 2) through Vice City Real Estate.
- garages.tsv / 83: Store n' Bolt | Ambrosia, Kelly County. | Buy price $21,000 regular / $16,800 discounted; 1 parking slot; Available after Daily Driver (Chapter 2) through Vice City Real Estate.
- garages.tsv / 84: Wyatt Motors | Allied Crystal, Ambrosia. | Buy price $27,000 regular / $21,600 discounted; 1 parking slot; Available after Daily Driver (Chapter 2) through Vice City Real Estate.
- garages.tsv / 85: Vela Rota Drive Garage | Capri, Mariana County. | Buy price $30,000 regular / $24,000 discounted; 1 parking slot; Available after Daily Driver (Chapter 2) through Vice City Real Estate.
- garages.tsv / 86: Bonita Court Garage | Washington Island, Vice Beach. | Buy price $42,500 regular / $34,000 discounted; 1 parking slot; Available after Daily Driver (Chapter 2) through Vice City Real Estate.
- garages.tsv / 87: Atlantic Court Garage | Ocean Beach, Vice Beach. | Buy price $50,000 regular / $40,000 discounted; 1 parking slot; Available after Daily Driver (Chapter 2) through Vice City Real Estate.
- garages.tsv / 88: Port Gellhorn Station Garage | Port Gellhorn, Kelly County. | Free story garage. 1 parking slot. Moses gives it after Daily Driver (Chapter 2).
- garages.tsv / 89: Thompson Court Garage | Ocean Beach, Vice Beach. | Free story garage. 2 parking slots. Unlocks after Company Cars (Chapter 4).
- garages.tsv / 90: NE 15th Street Garage | Stockyard, Vice City. | Free story garage. 2 parking slots. Unlocks after Operation Savage Glory (Chapter 5).
- garages.tsv / 91: Pegassi Residences Garage | Tequesta Retreat, Vice City. | Free story garage. 3 parking slots. Unlocks after Operation Savage Glory (Chapter 5).
- garages.tsv / 92: Shore Court Garage | Shore Dr, Ocean Beach. | Vintage Vice City Pack pre-order bonus. Available in Chapter 3. 1 parking slot, '55 Vapid Stanier and a weapon locker.
- garages.tsv / 93: Paradise Garage | Paradise RV Park, Watson Bay. | Ultimate Edition. Chapter 2 Wyman exploration task. 1 parking slot, '67 Vapid Dominator Buggy and a weapon locker. Source marks Paradise Garage.
- garages.tsv / 94: GTA+ Crosstown Garage | Caledonia Boulevard Garage, Crosstown, Vice City; beside Shunters body shop. Reported map location X -664 Y 1386. | Available to GTA+ members from Chapter 3. One slot, weapon locker, fencing access and '90 Annis Venturas BLVD Elegy. Claim through the membership menu. The named garage map is reported by GTA-6-Map; Dutch Courage is a nearby landmark, not the garage itself. Follow the garage icon in-game; the named map reports the garage about 170 m north of Dutch Courage.
- garages.tsv / 5217: Del Rio Boulevard Garage | La Perle, Vice City. White garage behind Auntie's Place, east of Twa Ponya Tattoo and behind Aline's Thrift Store. | Free hidden garage; 1 parking slot. Chapter 3 missable. Unlock Vanessa’s laptop in Boobie Ike’s apartment (Muffins, Queen, 15), read the WhatUp message and enter 92665 at the pink-bow garage. Claim Vanessa’s Pink Pfister Growler before leaving the chapter.
- garages.tsv / 5592: Southside Storage | Southern Salton, Vice City; east of airport, near Slator Towing. | Free 1-slot garage. Photograph all five 1010 murals; follow the reward clue and enter 1010 to claim the Cheetah and garage.
- garages.tsv / 5593: Domestic Timbers | Balsero, Vice City. | Free 1-slot garage. Finish Randy’s vehicle questline, including Dale Mamba, Mansion Thrax and Delivery Day; follow the reward message to collect the Tempesta.
- garages.tsv / 5594: McClane Garage | East Hamlet, near Big Shots; McClane Ventilation Specialists. | Return as Jason after the finale. Follow the narrow warehouse alley to the shutter and reclaim his ’70 Ganado; check the back office for Brian’s 1922 pistol. Ownership unlocks with the vehicle; parking capacity Unconfirmed.
- garages.tsv / 5595: Scuttlebutt Drive Garage | Key Lento, Mariana County; behind the kayak business on Sunbelt. | Finish Cal’s fishing challenges as Jason. Catch a cobia over 21 lb 1 oz and send Cal a photo; talk to Joey at Coastal Auto Care for the Blazin’ Phoenix. Cal’s message gives the separate garage location. Capacity Unconfirmed.
- standouts_sedans.tsv / 2316: Dinka Ahol Blista | Reward after completing Ahol Geographies of Trash street-art discoveries. | Reported unique glue-themed Blista. Complete the artwork series before looking for the reward; not a free roam spawn.; Map: Scan all 112 Ahol pieces for the reported reward. Source 2 is a partial street-art map, not a Blista pickup pin; the reward handoff location is unknown.; Standout set: Fine Art.; Speed rating: 5.6/10.; Menu ratings: acceleration 6/10; asphalt handling 3.9/10.; Comparison score: asphalt 516/1000, off-road 310/1000; 2 seats.; Menu ratings: strength 3/10.; Story/activity reward; check vehicle retention.; Off-road handling: 4.2/10.; Road composite: 5.2/10.
- special_weapons.tsv / 3751: Brian's 1922 | East Hamlet; McClane Garage beside Big Shots. | After finishing the story, reclaim Jason's original Ganado at McClane Garage. Go through the blue double doors at the back and check the office desk. Access for every ending Unconfirmed.; Game stats: capacity 8; damage 5.5, accuracy 5.1, handling 8.1, range 4.6 (game ratings).; County: Vice-Dale.; Appearance: worn finish.
- flamingos_inland.tsv / 5162: Belville - Front Yard | Belville, north of Empowered Electronics. | Front lawn of the large accessible house.; Route: #97.
- flamingos_inland.tsv / 5164: Richard Barebone Park - Figure 2 | Richard Barebone State Park, east shore. | Inside the wreck.; Route: #106.
- flamingos_inland.tsv / 5300: Oceanarium - Railing | Catalan Key, Oceanarium. | First figure beside the green cart on the north side of the pond.; Route: #48.
- flamingos_inland.tsv / 5301: Oceanarium - Rear of Box | Catalan Key, Oceanarium. | Second figure beside the same green cart.; Route: #49.
- flamingos_north.tsv / 5166: Moreau - River Rock | Moreau, northeast of 247 West Kalaga. | Rock in the junk area north of the river.; Route: #111.

## December 5 — Collection map reconciliation

- GTA6GPS's December 4–5 changelog lists 414 additions across nine categories: 199 cards, 57 flamingos, 55 style unlocks, 40 meteorites, 31 underwater discoveries, 24 yellow loot boxes, five Randy locations, two Kenton markers and one missing tourist. The category totals are not unique game checklist IDs. https://gta6gps.com/map/whats-new
- 64 new per-record map URLs and 14 additional direction notes were applied across 64 existing progress IDs; 46 checked marker/record matches already had the same numeric pin. No new IDs were allocated.
- Underwater: 26 discovery map references and five related Kenton wreck references were added. Unresolved wreck aliases and conflicting locations remain separate research candidates; do not assign them by elimination.
- No Flusher: all 15 map URLs were retrieved, but only Banana Hole, High Tide Hotel and Hotel Sapphire could be matched to existing street-name IDs with sufficient confidence; all three were already present. Twelve aliases remain unresolved.
- Flamingos: 123 existing records remain, including overlapping search leads. The complete route describes 125 targets while the GPS directory has 126 pins. Three coordinate/landmark matches were added; do not infer two missing identities simply from row count.
- Cards: the retrieved category page exposed 326 locations although the newer map shell lists 525. Two new links were added from exact identity matches. The full 199 new-marker batch was not available as an enumerated export.
- Meteorite, random loot box, AHOL, wildlife, standout vehicle, Randy and missing-tourist reconciliation remains incomplete; no speculative new entries were introduced.
- Magazine tattoo records are checked individually (22 entries); the game’s 17 physical magazine credits are a separate metric. Shared-design IDs and save format are unchanged.
- Container network access could not retrieve the raw map database, so URLs were resolved individually through public category pages. Static validation only; no firmware or device test was performed.


## December 6 — Catalog wording and location checks

- The map update dated December 6 lists 306 new markers: 117 vehicles, 82 AHOL, 55 random events, 27 weapons, 13 safes and 12 Easter eggs. The street-art directory retrieved during this check still exposed only 28 of 110 map markers. https://gta6gps.com/map/whats-new
- Checked the 125-flamingo route and the current meteorite and legendary-animal directories against existing entries. Previously stored pins were not counted again. Unresolved aliases retain their existing progress IDs.
- Standardized uncertainty labels and removed selected publisher names from player-facing TSV text. Unconfirmed locations remain explicitly distinguished from confirmed identities.

- Nine individual vehicle pins matched existing named variants. Yago’s Elegy and the Blazin’ Phoenix were withheld because map regions conflict with the current mission descriptions. No additional progress IDs were allocated.


## December 6 — Editorial maintenance

- Corrected incomplete sentences, inconsistent labels, source attribution in gameplay directions, duplicate instructions and selected confidence statements.
- Preserved record keys, progress IDs, input sequences, existing links and application code. Uncertain details remain explicitly labeled; this was an editorial review rather than gameplay testing.

### Archived technical notes

- `assets/collections/flamingos.tsv` (row 20, field 4): Shared individual map marker with Flamingos - Capri Dock Pins.
- `assets/collections/flamingos.tsv` (row 20, field 4): GPS 918147 is the waterside half of ID 2537; the other marker 918146 is ID 3915. The map labels this dock northern Belpoint.
- `assets/collections/flamingos.tsv` (row 27, field 4): Shared individual map marker with Flamingo - Watson Bay Table.
- `assets/collections/flamingos_north.tsv` (row 9, field 4): Shared individual map marker with Flamingo - Gellhorn House.
- `assets/collections/location_leads.tsv` (row 3, field 4): Shared individual map marker with Watson Bay - Table Inside Building.
- `assets/collections/location_leads.tsv` (row 5, field 4): Shared individual map marker with Port Gellhorn Highway House.
- `assets/collections/location_leads.tsv` (row 6, field 4): Shared individual map marker with Capri Under Dock.
- `assets/collections/stickup_leads.tsv` (row 96, field 4): Save-file research: possible robbery key 0xcbcf59dd; source classifies Dutch Courage as convenience and explicitly flags it inferred, contrary to the liquor-store directory. Verify before relying on this match.

## December 6 — Collection notes

- The map update lists 306 additional markers: 117 vehicles, 82 AHOL pieces, 55 random events, 27 weapon variants, 13 safes and 12 Easter eggs. Individual identities require reconciliation; marker totals are not checklist totals.
- The optional Ferris wheel victim is Unconfirmed; it does not receive a separate progress ID.
- AHOL Fridge 207 and Buckets 437 remain unresolved because the source location or object label differs.
- Kenton has seven sets; the eighth map marker is not a verified additional set.

Sources: https://gta6gps.com/map/whats-new, https://gta6gps.com/map/game/street-art, https://gta6gps.com/map/game/missing-tourists, https://gta6gps.com/map/game/no-flusher-tags, https://www.powerpyx.com/gta-6-all-kenton-sets-locations-search-the-dive-sites

### December 11 weapon and watch map crosswalk

- [Weapon location directory](https://gta6gps.com/map/game/weapon-variants): 138 map markers include shared pickups, duplicate store locations, unnamed leads and regular pickups. The marker count is not the 130-slot in-game Variants count. [Alternate directory](https://www.gtabase.com/gta-6/map/?feature=unique-weapon) lists 125 locations; it is not a complete identity roster.
- [Style map](https://gta6gps.com/map/game/style-unlocks): 90 mixed style markers; [watch directory](https://www.wikigtavi.com/map/luxury-watches) has 39 locations including alternatives. Neither establishes additional watch slots.
- Existing weapon and watch IDs remain unchanged. Approximate mission pins and alternate identity leads are labeled accordingly.

## Numbered flamingo route crosswalk

Primary entries use the county-ordered [route guide](https://gtaplaybook.com/gta6/answers/cocaine-flamingos/). Older comparison entries retain their progress IDs; the numbered entry is the navigation target, not proof that an older checkmark matches it. Route #2 keeps ID 5036 in the flamingo collection.

| Route | Progress ID | Entry |
| --- | ---: | --- |
| 1 | 1550 | Riquezas Keys SW Island |
| 2 | 5036 | Permit Keys - Beach Party Shack |
| 3 | 3649 | Mile Zero - Island Shed |
| 4 | 3602 | Mile Zero - Rocky Shore |
| 5 | 1548 | Abismo Key Southeast Coast |
| 6 | 1543 | Key Lento - Eccentric House |
| 7 | 1565 | Key Lento Beach |
| 8 | 3788 | Key Lento - Birdbath |
| 9 | 3648 | Key Lento - Surfside Drive |
| 10 | 2412 | Key Lento - Rusty Anchor Roadside |
| 11 | 5161 | Corsair Key - Live Birds |
| 12 | 1551 | Grassrivers - Cottonmouth Burnt Buildings |
| 13 | 3742 | Gullet Marsh - Fallen Figure |
| 14 | 3741 | Gullet Marsh - Wooden Crate |
| 15 | 1542 | Watson Bay Motel |
| 16 | 3738 | Watson Bay - Construction Pit |
| 17 | 5663 | Watson Bay - Candy Shore Deck |
| 18 | 3796 | Watson Bay - Flower Bed Lead |
| 19 | 1547 | Watson Bay - North House East Corner |
| 20 | 5679 | Watson Bay - White House Deck |
| 21 | 2413 | Watson Bay - Roadside Cave |
| 22 | 1544 | Capri Halloween House |
| 23 | 1546 | Capri La Costa |
| 24 | 1545 | Capri Volcano Coffee |
| 25 | 5664 | Capri - Grant Ashley Gallery |
| 26 | 5665 | Capri - Inlet Bridge |
| 27 | 2526 | Capri - Painted House |
| 28 | 1536 | Belpoint Southeast Docks |
| 29 | 1537 | Belpoint Big White House |
| 30 | 1538 | Belpoint Small White House |
| 31 | 3645 | Belpoint Lighthouse |
| 32 | 1562 | Belpoint - Capsized Boat |
| 33 | 1540 | Belpoint Beach Campfire |
| 34 | 1539 | Belpoint Beach Container |
| 35 | 1541 | Belpoint Yellow Container |
| 36 | 3915 | Belpoint - North Stilt Dock |
| 37 | 1564 | Belpoint - North Dock Red Crate |
| 38 | 5666 | Power Station - Swamp Strip |
| 39 | 5680 | Hamlet - Police Station Green House |
| 40 | 5681 | Hamlet - L-Shaped Houses |
| 41 | 3663 | Hamlet - BMX Junkyard |
| 42 | 5607 | Bluegrass - Nursery Container |
| 43 | 5608 | Peacock Bay - Church Pond |
| 44 | 5609 | Southside - Joyeria House |
| 45 | 5610 | Southside - Reggie’s Corner Lot |
| 46 | 5611 | Southside - Community Center House |
| 47 | 5612 | Peacock Bay - Colossus House |
| 48 | 5300 | Oceanarium - Railing |
| 49 | 5301 | Oceanarium - Green Cart 2 |
| 50 | 5613 | Gloriana Key - Treatment Plant Bay |
| 51 | 5614 | Tequesta - Rock Water Feature |
| 52 | 5615 | Salton - Yellow House |
| 53 | 2415 | Salton - Riverside Workshop |
| 54 | 5682 | West Vice-Dale - Green Restrooms |
| 55 | 5648 | West Vice-Dale - Construction Corner |
| 56 | 5616 | Little Cuba - Beige House |
| 57 | 5303 | Downtown - Orange Tents |
| 58 | 5649 | Balsero - Electrical Box |
| 59 | 5650 | Balsero - Stall Walkway |
| 60 | 5651 | Balsero - Corridor Shelf |
| 61 | 5310 | Zotico's Bar |
| 62 | 5683 | Rockridge - Salon Belle Riverbank |
| 63 | 3739 | Rockridge - Dorado Pawn Shop |
| 64 | 5307 | Bayside - Chess Game |
| 65 | 5720 | Crosstown - Tattoo Shop Lot |
| 66 | 5667 | Crosstown - Vacant Corner Lot |
| 67 | 5617 | La Perle - Aunt Zola Garden |
| 68 | 1549 | La Perle C-Shaped Building |
| 69 | 5668 | Balsero - Bridge Walkway |
| 70 | 5669 | La Perle - Warehouse Yard |
| 71 | 5308 | Vice Decor - Nola Roof |
| 72 | 5684 | Ocean Beach - Narrow Apartments |
| 73 | 5685 | Ocean Beach - Callus Balcony |
| 74 | 5686 | Ocean Beach - Park House |
| 75 | 5168 | Rialto - Vespucci Construction Shore |
| 76 | 5687 | Washington Island - Building Bush |
| 77 | 5688 | Buckskin - Wrecked Campsite |
| 78 | 5689 | Buckskin - Fallen Tree |
| 79 | 1563 | Port Gellhorn Dump |
| 80 | 5690 | Port Gellhorn - Dirt Merchants Pink House |
| 81 | 5691 | Port Gellhorn - Moses Green House |
| 82 | 3666 | Port Gellhorn - Avery Inn Office |
| 83 | 3780 | Port Gellhorn - Purple Trailer |
| 84 | 5670 | Port Gellhorn - Empty Pool |
| 85 | 5692 | Port Gellhorn - Railway Shack |
| 86 | 3781 | Port Gellhorn - Drive-In Building |
| 87 | 3668 | Port Gellhorn - North Rear Garden |
| 88 | 2416 | Port Gellhorn - Rooftop |
| 89 | 5693 | Port Gellhorn - Manifest Canyon Mudbank |
| 90 | 5671 | Ambrosia - Railway Bridge Slab |
| 91 | 5618 | Ambrosia - Blue Farmhouse |
| 92 | 5169 | Ambrosia - Indoor Market |
| 93 | 5619 | Ambrosia - Buddy Krever Neighbor |
| 94 | 5620 | Ambrosia - Biff’s South Yard |
| 95 | 5621 | Ambrosia - Green Townhouse |
| 96 | 5622 | Belville - Bank South Backyard |
| 97 | 5162 | Belville - Front Yard |
| 98 | 5652 | Waning Sands - River Mud Patch |
| 99 | 5653 | Waning Sands - Pool Pond Yard 1 |
| 100 | 5654 | Waning Sands - Pool Pond Yard 2 |
| 101 | 5655 | Waning Sands - Alpha Sports Houses |
| 102 | 3670 | Waning Sands - Pink House Garage |
| 103 | 5623 | Waning Sands - Pink House Garden |
| 104 | 5599 | Lake Leonida - North Islet |
| 105 | 5163 | Richard Barebone Park - Figure 1 |
| 106 | 5164 | Richard Barebone Park - Figure 2 |
| 107 | 5314 | Little Hardin - Southern Rock Hollow |
| 108 | 5672 | Little Hardin - Northern Rock Crack |
| 109 | 3782 | Mount Kalaga - Waterfall Cave |
| 110 | 5165 | Grayson - House Front |
| 111 | 5166 | Moreau - River Rock |
| 112 | 3737 | Moreau - Railcar Fire Pit |
| 113 | 5656 | Moreau - Ranger Station Shore |
| 114 | 5600 | Saint Attaway - Cave Entrance |
| 115 | 5601 | Saint Attaway - Inner Cave |
| 116 | 5602 | Bonanza - Pier Rocks |
| 117 | 5603 | Bonanza - Southwest Islet |
| 118 | 1555 | Meerwunder Beach 1 |
| 119 | 1556 | Meerwunder Beach 2 |
| 120 | 1557 | Meerwunder Beach 3 |
| 121 | 5715 | Meerwunder - Western Beach 1 |
| 122 | 5694 | Meerwunder - Western Beach 2 |
| 123 | 1554 | Featherstone - Ornament Beach |
| 124 | 1553 | Featherstone - North Beach Bay |
| 125 | 1552 | Featherstone - Northeast Shallows |

The cave branch count remains unresolved; the 327-marker directory does not independently verify its pickups. The four regional leads are search checkmarks only. Dodo slot 7 and Karkinos slot 10 have documented identities; their exact Study/mission credit triggers still require gameplay verification.

## GTA6GPS meteorite coordinate comparisons

Map positions are comparison targets, not unique fragment identities. The distances are in map coordinate units. References for full items remain here instead of expanding their NFC selectors.

| Entry | GTA6GPS | X | Y | Distance / relationship | Reference |
|---:|---|---:|---:|---|---|
| 5677 | [Pin 919466](https://gta6gps.com/?p=pin-919466) | -4264 | -6013 | 22.6 | NFC added |
| 5673 | [Pin 919453](https://gta6gps.com/?p=pin-919453) | -5881 | 5552 | 16.1 | NFC added |
| 2523 | [Pin 919457](https://gta6gps.com/?p=pin-919457) | -6799 | 5817 | 6.7 | documentation only (four existing URLs) |
| 5329 | [Pin 919443](https://gta6gps.com/?p=pin-919443) | 244 | 5577 | 28.0 | NFC added |
| 3743 | [Pin 919447](https://gta6gps.com/?p=pin-919447) | -9272 | 3922 | 3.0 | documentation only (four existing URLs) |
| 5794 | [Pin 919458](https://gta6gps.com/?p=pin-919458) | -4020 | 5967 | 2.2 | documentation only (four existing URLs) |
| 5323 | [Pin 920253](https://gta6gps.com/?p=pin-920253) | -1009 | -5730 | 11.7 | NFC added |
| 5324 | [Pin 920258](https://gta6gps.com/?p=pin-920258) | -1120 | -5489 | 34.1 | NFC added |
| 5760 | [Pin 920259](https://gta6gps.com/?p=pin-920259) | -1387 | -5669 | 39.6 | NFC added |
| 5661 | [Pin 919465](https://gta6gps.com/?p=pin-919465) | -1568 | 7787 | 5.0 | NFC added |
| 5794 | [Pin 920231](https://gta6gps.com/?p=pin-920231) | -1069 | 7880 | 4.1 | documentation only (four existing URLs) |
| 2516 | [Pin 919456](https://gta6gps.com/?p=pin-919456) | -6388 | 696 | 5.1 | documentation only (four existing URLs) |
| 5675 | [Pin 920263](https://gta6gps.com/?p=pin-920263) | -7586 | -574 | 33.5 | NFC added |
| 2048 | [Pin 919459](https://gta6gps.com/?p=pin-919459) | -1505 | 2987 | not established | documentation only (identity not established) |
| 2068 | [Pin 920260](https://gta6gps.com/?p=pin-920260) | -1038 | 8369 | 23.9 | documentation only (four existing URLs) |
| 5797 | [Pin 919448](https://gta6gps.com/?p=pin-919448) | -7659 | -4713 | separate search position | NFC added |
| 5798 | [Pin 920254](https://gta6gps.com/?p=pin-920254) | -6062 | -4911 | separate search position | NFC added |
| 5799 | [Pin 920262](https://gta6gps.com/?p=pin-920262) | -4553 | -5713 | separate search position | NFC added |
| 5800 | [Pin 919757](https://gta6gps.com/?p=pin-919757) | 462 | 4533 | separate search position | NFC added |
| 5801 | [Pin 920266](https://gta6gps.com/?p=pin-920266) | -20 | 5997 | separate search position | NFC added |

## Coastal and Belpoint search comparisons

These map positions are grouped by search area, not counted as distinct pickups.

| Entry | Coordinates | Individual map |
|---:|---|---|
| 5802 | -8047, 3781 | [Map](https://gta6.dexo.gg/place/gb-meteorite-217) |
| 5802 | -7996, 3781 | [Map](https://gta6.dexo.gg/place/gb-meteorite-218) |
| 5802 | -7922, 3783 | [Map](https://gta6.dexo.gg/place/gb-meteorite-219) |
| 5803 | -8928, 2655 | [Map](https://gta6.dexo.gg/place/gb-meteorite-220) |
| 5803 | -8823, 2711 | [Map](https://gta6.dexo.gg/place/gb-meteorite-221) |
| 5803 | -8915, 2548 | [Map](https://gta6.dexo.gg/place/gb-meteorite-222) |
| 5804 | -7594, -645 | [Map](https://gta6.dexo.gg/place/gb-meteorite-177) |
| 5804 | -7545, -515 | [Map](https://gta6.dexo.gg/place/gb-meteorite-178) |

The [office-area GTA6GPS marker](https://gta6gps.com/?p=pin-919455) at X 333, Y 4413 is approximately 13 map units from the existing Sands of Time desk coordinate (2073); the four stored links remain unchanged. The [reservoir GTA6GPS marker](https://gta6gps.com/?p=pin-919461) is approximately 7 map units from 5755 and is its primary map. Neither establishes an extra pickup.

## Southern coastal and wildlife references

- [Crude Islands and Kelly County meteorite directory](https://gta6.dexo.gg/collectibles/meteorite): 314 mapped positions; 300 visible in the directory. Entries 5805–5810 cover ten additional search positions; the count of distinct pickups is not established.
- [Under-deck marker](https://gta6.dexo.gg/place/L6464) and [Draper shoreline marker](https://gta6.dexo.gg/place/gb-meteorite-153) supplement 5647 and 5636 as landmark comparisons.
- [Animal log](https://vifieldguide.com/guides/animal-log/) and [legendary hunt guide](https://leonidawaypoint.com/guides/legendary-animals): study each living unique animal before hunting; wait for the clue and dry weather. The eight standard unique hunts are separate from the extra golf course alligator and secret hunts.

## Flamingo and meteorite reconciliation

The 125 primary flamingo entries remain in the destruction checklist. The 53 older comparisons have moved to Flamingo Search Leads, with saved IDs unchanged. Dispatch includes all 125 primary routes once; no legacy comparison is a destruction target. Older checkmarks are not reassigned.

The [coordinate crosswalk](meteorite_reconciliation.tsv) records all 300 visible positions from the December 14 [meteorite directory](https://gta6.dexo.gg/collectibles/meteorite). Exact coordinate matches are references, not pickup verification. Nearby markers and matching map identifiers are comparisons. The remaining positions are grouped into 54 geographic search leads; the trash-labeled marker is excluded pending confirmation. Fourteen indexed positions are not visible in the listing. The Selkie Hole count remains uncertain.
