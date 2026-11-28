# Cobalt Dungeon Zero

A turn-based dungeon crawler for the Flipper Zero, ported from the mobile game Cobalt Dungeon.
Delve into randomly generated floors, defeat every enemy, and chase a high score.

## Screenshots

![Gameplay](screenshots/1-gameplay.png)

![Splash Screen](screenshots/2-splash.png)

![Main Menu](screenshots/3-main-menu.png)

![High Scores](screenshots/4-high-scores.png)

![Game Ove](screenshots/5-game-over.png)

![Help](screenshots/6-help.png)

![App Listing](screenshots/7-listing.png)

## How to Play

Move through the dungeon with the D-pad.
Moving into an enemy attacks and kills it.
After each of your actions, every enemy takes its own turn.
Clear all enemies from a floor to advance to the next level.

Each floor is a fresh randomly generated layout.
Later floors contain more enemies, with stronger types gradually replacing weaker ones.

## Controls

- D-pad: Move or attack an adjacent enemy
- OK: Wait in place for one turn
- Hold OK: Use a bomb
- Back: Open the quit confirmation dialog

## Enemies

- Mushroom: Worth 1 point. Moves every other turn.
- Eyeball: Worth 2 points. Acts every turn, turning up to 90 degrees toward you or moving forward.
- Skeleton: Worth 3 points. Moves toward you every turn using pathfinding around walls and other enemies.

Enemies blink when they are about to act on the following turn, so you can plan around their movement.

## Bombs

You start each run with three bombs.
Using one kills all enemies in the eight tiles surrounding your position.
Every fourth consecutive kill combo awards another bomb.

## Combos

Killing enemies on consecutive turns builds a combo.
The combo multiplier applies to all kills in that turn, including every enemy killed by a single bomb.
The current combo is shown in the HUD from COMBOx2 onward.
Moving without killing or waiting resets the combo.

## Traps

Spike traps appear on each floor in three phases.
The first phase is pretty subtle.
The second phase is more visible and blinks; moving to the tile at this stage will kill the player or enemy.
The third phase shows two large spikes.
Kills from traps do not award points.

## High Scores

Every run ends on the Game Over screen. If your score can reach the top ten, enter three initials to save it; otherwise just continue.
The top ten scores are kept on the device and can be browsed from the main menu.
Each entry shows initials, score, level reached, and cause of death. Scroll with up and down.
Press right on the high scores screen to delete all saved scores.
Deaths are recorded by cause: mushroom, skeleton, eyeball, spike trap, or voluntary quit.
