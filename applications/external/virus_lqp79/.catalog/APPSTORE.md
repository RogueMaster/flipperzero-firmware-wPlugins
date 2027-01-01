# VIRUS LQP-79

A top-down zombie shooter on the 128x64 one-bit screen. Rescue every survivor on the map, then reach the exit before the timer runs out. Zombies keep spawning, your gun overheats, and the door starts eating your health once the counter hits zero.

This project is a fork of the original [VIRUS LQP-79](https://github.com/Team-ARG-Museum/ID-40-VIRUS-LQP-79) project by TEAM a.r.g., written for the Arduboy in 2016. The main goal of this fork is to port the game from the Arduboy console to **Flipper Zero**. The port by ApertureFox Technology is native Flipper code: the original game logic on a one-bit framebuffer drawn straight onto the Flipper canvas at 60 frames per second, sound effects on the speaker, and progress saved to the SD card.

## A level

Every level is a walled map four screens wide and four screens high. There are 32 maps, drawn in one of three tile sets, and a normal game plays them in order, four times over, for 128 levels. Levels 1 to 32 hide two survivors each, 33 to 64 three, 65 to 96 four and 97 to 127 five, and clearing level 128 wins the game.

Walk into a survivor to rescue them. When the last one is safe, the exit opens and its countdown starts at 255, dropping by one every sixth of a second, about 42 seconds in all. At zero the exit costs you a point of health, and another one every four seconds or so for as long as you stay. Whatever is left of the countdown when you walk through is paid out as a bonus.

## Zombies

- **Two kinds** - one goes down after two hits, the other after three.
- **The chase** - zombies walk straight at you and are stopped only by walls and by each other.
- **A touch** - costs a point of health, followed by a second in which you cannot be hurt again.
- **More of them** - every three seconds a new zombie tries to arrive at a random spot, and it does if that spot is at least a screen away from you. Up to 24 can be on the map at once.

Kills leave pickups behind in a fixed pattern that repeats every ten kills: six coins, one heart and three kills with nothing. A pickup blinks and disappears after about three seconds.

## The gun

You fire in any of the eight directions you can walk, one shot every sixth of a second with up to six bullets in flight. The line under your health is the heat of the gun: it rises while you fire and falls while you do not, and once it is full the gun overheats, the line blinks, and nothing comes out until it has cooled down all the way.

## Score

- **Zombie killed** - 100 points
- **Coin picked up** - 100 points
- **Survivor rescued** - 500 points
- **Countdown left at the exit** - 5 points per step

Health starts at 5 and goes up to 8, and a heart gives back 2.

## Game modes

- **New** - start from level 1 with 5 health and no score.
- **Continue** - pick the game up at the start of the last map you reached, with the score and health you had then. It is saved every time a level starts.
- **Mayhem** - a random map every level, five survivors every time, zombies four times as often, no end and no save.

## Controls

- **D-pad** - move, diagonals included
- **OK** - shoot, turning to face the way you move
- **Back** - shoot without turning (strafe)
- **OK + Back** - pause; then OK resumes and Back returns to the main menu
- **OK or Back** - move on from the level and game over screens

In the main menu Up and Down choose between Help, Play, Info and Sound FX, OK opens the entry, and BACK leaves the game. Play offers New, Continue and Mayhem. In Sound FX Up switches the sound off and Down switches it on, and sound starts off when the Flipper is in stealth mode.

## Credits

Original Arduboy game by **TEAM a.r.g.** (2016): FUOPY, JO3RI, STG, CASTPIXEL and Justin Cyr - [Team-ARG-Museum/ID-40-VIRUS-LQP-79](https://github.com/Team-ARG-Museum/ID-40-VIRUS-LQP-79). Flipper Zero port by **ApertureFox Technology**. Released under the MIT license.
