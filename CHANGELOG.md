# Changelog

## 1.0.0

The first release with a ready-made VPK.

**New**

- The PopCap intro movie. START skips it.
- A screen that shows the progress while the shaders are prepared on the first launch.
- A small frame rate menu: hold SELECT. 30 fps is the default, 60 fps is the other choice.
- A sound engine made for the Vita. The crackling is gone.
- Windows, buttons and the lists in the game react to the touch screen.
- One command builds everything: the program and the game data for the Vita.

**Faster**

- The CPU runs at 444 MHz by default.
- The busiest parts of the game are native code now: the board, matches, gems, text, effects and menus.
- The compiler uses counts from real play on a Vita.
- Gem flames, glows, explosions and similar effects are recorded once and played back.
- Menus, pop-ups and quiet parts of the board are kept as pictures instead of being drawn every time.
- Animated backgrounds refresh 12 times a second.
- The Buried Treasure and Time Bomb quests, the ice columns and the drill in Diamond Mine run much smoother.
- Lightning: the score panel and the electricity around time gems cost half as much.
- The next level's background is loaded ahead, so the level change no longer stops for long.
- When a frame takes too long, the game skips pictures and keeps its normal speed.

**Fixed**

- Alchemy: squares turn to gold with their animation.
- Quest relics: no more black or grey pictures, and the violet glow after four quests is back.
- Balance: the trails from the gems to the weights are complete again.
- The long freeze at the start of an Avalanche quest is gone.
- The screen no longer flashes when a quest starts.
- Trophies work on a real Vita (with NoTrpDrm). Before, they only worked in the emulator.
- Leaderboards show the Vita's username instead of "User".
- Diamond Mine, Ice Storm and Poker: flickering and missing pictures.
- The PS button can no longer freeze the console during loading: it is locked until PRESS START appears.

**Known issues**

- Busy moments still drop below the chosen frame rate.
