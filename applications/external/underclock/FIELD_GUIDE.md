# Underclock field guide

[Play and controls](README.md) · [Bosses and rematches](#bosses-and-rematches) · [Scoring](#score-and-overtime)

## Read the room

**Dots mean two turns. Brackets mean the hit lands after your next action.** A bar above a bot marks an armed attack. Overlapping warnings show the earliest impact. During a boss fight the boxed number beside the phase gives the countdown on your tile. A number after **Mid**, **Tail**, **Open** or **Jam** counts your remaining attack opportunities.

**Cracked walls** have a jagged seam. Bump one to open it in a single action, then step through. A Bolt, Blast, exploding shell or charging Ram can open one too. A breach can shorten a detour, expose a firing lane, extend a laser, or remove the obstacle you wanted to Blink over.

**Bots block wall lasers** without taking damage. The beam runs from the nozzle to the first live bot or body segment. Dashes give one turn of warning, followed by two hot turns and three off. Ending an action in a solid beam costs 2 HP, or 3 in Overtime. The current preview holds for your whole action, even if cover moves or breaks. Check the new line next turn.

**The courier races to the alarm.** Stand on the pad to block it or intercept the courier. If it gets there first, a Pincer joins the fight. The courier still has the key. Friendly fire can unlock a lift.

## Powers and upgrades

Hold **OK** to preview a power. **Back** cancels without using a turn. A check mark means ready. A power spends a turn and initially recharges after four more actions. It resets when you descend. Each power has a permanent mod for 3 scrap.

| Power | How to use it | Mod |
| --- | --- | --- |
| Bolt | Press a direction. Hit the first target within three tiles. Shots from three or more tiles away deal +1. | **Pierce** continues through kills up to the range limit. |
| Blast | Tap **OK**. Hit all eight neighbors once each, favoring exposed weak points. Reach extends the straight arms. | **Aftershock** pushes surviving single-tile bots outward and interrupts them when they move. |
| Blink | Press a direction to cross a wall or enemy and land on the farthest free ring in range. The lift is excluded. | **Phase** hits crossed bots once each for 2 base damage. |

Blink starts with three tiles of reach. **X** means the attack on your tile will land this turn and pins you. Walk out or interrupt it. **--** means no valid landing. Jump before the brackets close. A laser alone lets you Blink into cover. A failed jump costs nothing.

An ordinary kill pays 1 scrap, a boss pays 3, and summoned helpers pay none. At the workshop, browse with **Up/Down** and buy with **OK**. The cursor starts on **Descend** for a quick exit.

- **Power** increases bump, Bolt and Blast damage. The cap starts at 2 and rises by one every two cycles. **Reach** tops out at 9 for Bolt, 3 for Blast and 5 for Blink. **Coolant** reduces recharge to a minimum of one turn.
- **Shove** pushes single-tile bots on a bump. **Overkill** sends excess bump damage through a kill to the next tile. **Reactor** refreshes the tool after two or more kills in one action.
- **Repair** costs 2 scrap and works once per workshop. **Hull** raises capacity up to 10 HP without healing.
- After each boss lift, choose **Drive** for +1 power within the next cap, **Plating** for capacity and a repair, or **Counter** for +2 damage against bots with an attack armed. Core choices last all run.

## Field notes

| Bot | What to watch |
| --- | --- |
| Scav | Chases you and marks one adjacent tile for a bite. |
| Ram | Locks a straight lane. Dodge so it hits another bot or smashes a cracked wall. A missed charge costs it a turn. |
| Mortar | Lobs at one square after two actions. Two of every three locks aim beside you when there is space. |
| Howitzer | Marks your tile and all four sides. Move twice before impact or bait a bot into the blast. |
| Pincer | Marks all four diagonals as soon as it reaches a flank. Attack from a side. |
| Coil | The armored head reduces damage by one, down to a minimum of one. The hollow tail takes +2. |
| Volatile | Leaves a shell when scrapped. On the next action it blasts a cross for 2 player damage and can set off another shell. |
| Splitter | Releases up to two one-HP Sparks. They mark bites as soon as they close in. |
| Capacitor | Charges the nearest eligible bot when it dies. A small **+** means the next attack gets +2. From cycle four, a bot can start charged. |
| Warden | Absorbs one direct attack for adjacent allies, marked by a bar under their feet. Attacking restores its shield. Friendly fire bypasses it. |

## Bosses and rematches

Bosses have three armor banks. One opening can break at most one bank, even with a powerful build. Defeat the boss and enter the lift. On the first rotation a Howitzer covers the Furnace and Breaker. Rematches add escorts and change the arena.

Against the Furnace, **Bait** shows the head you need to approach. The arrow points to the part that will open next. Wait for the hollow ring before you strike.

| Boss | First fight | Rematch |
| --- | --- | --- |
| Furnace | **C1**. Bait a vent next to the head. Step sideways and find the hollow ring. Its diagonals fire first. You get three actions to hit the ring. Each surviving hit sends the boss away and leaves a one-turn explosive shell. The weak point alternates between tail and middle after successful hits. | **C4**. The moving tail leaves a trail that burns for two turns. |
| Switchboard | **C2**. Dodge a row and a column. Strike during the two-turn opening. A hit sends the core clockwise, calls a Pincer and marks a delayed cross around your old tile. Each jump reverses sweep order. The second sweep repeats the first line too. | **C5**. The vacated relay stays live until the next jump. |
| Breaker | **C3**. Bait a charge into a wall, the rim, or the locked lift. Get behind the open plate. An aftershock lands behind it in two actions. Strike from range or move in after the shock. Jams last five actions on Standard and four otherwise. Change the next charge direction to avoid the dent. | **C6**. It crashes through cracked walls. Check the entire marked lane before dodging. |

## Score and Overtime

A regular bot gives 10 points and a boss gives 150. Friendly fire adds 20 on eligible kills. Each extra kill in a chain pays 30, including follow-up shell kills. Defeat a boss in 20 actions or fewer for another 75. A lift pays 50, with 50 more if the room was damage-free.

The sixth boss lift is a win. **Back** finishes the run. **OK** takes your build into Overtime, where lifts pay 100, bosses bring seven escorts and powers take two extra turns to recharge.

The report shows your grade, turns, kills, clean rooms, best chain and mode record. S starts at 6,000 in Standard, 4,600 in Overclock and 2,000 in Gauntlet. Scores and settings use alternating checksummed files in the app's data directory. A run itself is not saved.
