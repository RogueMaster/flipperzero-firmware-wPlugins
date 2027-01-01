A top-down zombie shooter for the Flipper Zero. Every level is a walled map four
screens wide and four screens high, and the zombies in it never stop coming.
Find the survivors hiding somewhere on the map and walk into them to rescue
them; once the last one is safe the exit opens and a countdown starts, and you
had better be out before it runs down.

This is a port, not an original game. **VIRUS LQP-79** was made by **TEAM a.r.g.**
for the [Arduboy](https://www.arduboy.com) in 2016. This repository carries it
over to the Flipper Zero: the Arduboy compatibility layer is gone, and the game
now talks to the Flipper API directly, drawing into its own framebuffer on the
firmware's canvas, playing its sound effects on the speaker and keeping its
progress on the SD card.

<p align="center">
  <img src=".catalog/screenshots/1.png" width="45%"/>
  <img src=".catalog/screenshots/2.png" width="45%"/>
</p>
<p align="center">
  <img src=".catalog/screenshots/3.png" width="45%"/>
  <img src=".catalog/screenshots/4.png" width="45%"/>
</p>

## A level

There are 32 maps, each 512 by 256 pixels and drawn in one of three tile sets. A
normal game plays them in order, four times over, for 128 levels. Levels 1 to 32
hide two survivors each, 33 to 64 three, 65 to 96 four and 97 to 127 five, and
clearing level 128 wins the game.

The top of the screen shows your health on the left, the survivors still waiting
in the middle and the score on the right. When the last survivor is rescued, the
middle of the bar turns into the exit countdown. It starts at 255 and drops by one
every sixth of a second, about 42 seconds in all. At zero the exit costs you a
point of health, and another one every four seconds or so for as long as you stay.
Whatever is left of the countdown when you walk through the exit is paid out as a
bonus.

## Zombies

Zombies walk straight at you and are stopped only by walls and by each other. One
kind goes down after two hits, the other after three. A touch costs a point of
health, followed by a second in which you cannot be hurt again. Every three
seconds a new zombie tries to arrive at a random spot, and it does if that spot is
at least a screen away from you; up to 24 can be on the map at once.

Every kill can leave something behind, in a fixed pattern that repeats every ten
kills: six coins, one heart and three kills with nothing. A pickup blinks and
disappears after about three seconds, and no more than three lie around at once.

## The gun

You fire in any of the eight directions you can walk, one shot every sixth of a
second with up to six bullets in flight. Shots stop at walls and at the edge of the
screen. The line under your health is the heat of the gun: it rises while you fire
and falls while you do not, and once it is full the gun overheats, the line starts
to blink, and nothing comes out until it has cooled down all the way.

## Scoring

| Event | Points |
|---|---|
| Zombie killed | 100 |
| Coin picked up | 100 |
| Survivor rescued | 500 |
| Countdown left at the exit | 5 per step |

Health starts at 5 and goes up to 8. A heart gives back 2.

## Game modes

- **New** - start from level 1 with 5 health and no score.
- **Continue** - pick the game up at the start of the last map you reached, with the score and health you had then. It is saved every time a level starts.
- **Mayhem** - a random map every level, five survivors every time, zombies four times as often, no end and no save.

## Controls

| Key | Action |
|---|---|
| Arrows | walk, diagonals included |
| OK held | fire, turning to face the way you walk |
| Back held | fire without turning, to strafe |
| OK + Back | pause |

In the pause screen **OK** resumes and **Back** returns to the main menu. On the
level and game over screens **OK** or **Back** moves on.

In the main menu **Up** and **Down** choose between Help, Play, Info and Sound FX,
**OK** opens the entry and **Back** leaves the app. Play offers New, Continue and
Mayhem, and **Back** goes back to the main menu. In Sound FX **Up** switches the
sound off and **Down** switches it on. Sound starts off when the Flipper is in
stealth mode.

## How it works

The game logic is the original VIRUS LQP-79, kept close to the Arduboy code. Every
screen is one state of a table-driven state machine. A map is stored in 16 bytes:
it is a grid of eight by four blocks, each byte packs the numbers of two blocks,
and each of the 16 blocks is an eight by eight patch of tiles.

The port replaces everything under that logic. Every frame the game redraws the
whole screen into a 1 KB framebuffer through its own 1bpp sprite routines, and the
draw callback copies it into the firmware's canvas buffer. Input arrives as
Flipper key events through a message queue and is folded into the button bitmask
the game expects, with OK as the Arduboy's B button and Back as its A button. The
frame loop runs at 60 frames per second, and the random numbers come from an
xorshift generator.

Bullets are drawn as a short bolt of three dots rather than a single 2x2 dot,
because the Flipper LCD is too slow to show a dot that moves two or three pixels
every frame. Sound effects are single short tones on the speaker. The save, with
the level, the score and the health, lives at
`/ext/apps_data/virus_lqp79/eeprom.bin` in place of the Arduboy's EEPROM.

## Building

The easiest way is [qUnleashed Desktop](https://github.com/DarkFlippers/qUnleashed)
and its Flibler tool (Tools > Flibler): point it at this repository, either the
Git URL or a local folder, pick the firmware channel, and it builds the `.fap`
on your computer when the SDK and toolchain are ready, or on the build server
otherwise, and can install it straight onto the connected Flipper.

The manual way is the firmware's build tool. Put the repository in
`applications_user/` of an Unleashed (or compatible) firmware tree and run:

```
./fbt fap_virus_lqp79
```

## License

The Flipper Zero port and all modifications in this repository are released under
the [MIT License](LICENSE). The game code is derived from the original Arduboy
game and stays under the MIT License of TEAM a.r.g.

## Credits

**VIRUS LQP-79** is the work of **TEAM a.r.g.** (2016): FUOPY, JO3RI, STG,
CASTPIXEL and Justin Cyr -
[Team-ARG-Museum/ID-40-VIRUS-LQP-79](https://github.com/Team-ARG-Museum/ID-40-VIRUS-LQP-79).

The Flipper Zero port is by ApertureFox Technology.
