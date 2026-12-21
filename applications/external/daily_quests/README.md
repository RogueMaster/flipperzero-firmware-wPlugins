# Daily Quests for Flipper Zero

A Flipper Zero application for tracking 3 daily quests with XP and leveling. No external hardware is required.

## Features
- **3 Daily Quests Every Day**: Automatically picks 3 unique quests from your quest pool whenever a new calendar day begins (detected via Flipper's RTC, with a manual **New Day (Roll 3)** fallback if RTC is unsynced).
- **XP & Leveling**: Mark quests as complete to earn each quest's XP reward, advance levels (100 XP per level), and track all-time completions.
- **Feedback**: Plays Flipper's success notification (LED, sound/vibration per system settings) when completing quests and celebrates when all 3 daily quests are done.
- **Persistent & Editable on SD Card**: Saves progress and lets you customize your quest list in plain text.

## Usage
1. Open the app from **Apps -> Tools -> Daily Quests**.
2. Use **Up/Down** and **OK** to open one of the 3 daily quests:
   - Press **Right** (**Complete**) to finish the quest and earn XP.
   - Press **Left** (**Back**) or the **Back** button to return to the menu.
3. Select **Stats & Progress** to view the current day, level, XP progress, and completion counts.
4. Select **New Day (Roll 3)** and press **Right** (**Roll 3**) to manually generate 3 new quests.
5. Select **Exit** (or press **Back** on the main menu) to close the app.

## Customizing Quests
Edit **/ext/apps_data/daily_quests/quests.txt** using any text editor (or qFlipper). If the file does not exist, the app creates a default one automatically on first run.

Each line uses the format **XP|Quest title**, for example:
- 25|Drink 2L of water
- 50|Run 5 km
- Walk the dog

Lines without a vertical bar default to 25 XP. Lines starting with # and blank lines are ignored.

## Save Data
Progress is stored in **/ext/apps_data/daily_quests/state.txt**:
- **day**: Current day index
- **xp**: Total XP earned
- **total_done**: Total quests completed
- **seed**: RNG state used for rolling quests
- **q0_title / q0_xp / q0_done** (through q2): Today's 3 active quests and completion flags
