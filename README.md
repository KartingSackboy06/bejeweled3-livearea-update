# Bejeweled 3 for PS Vita (from the Xbox 360 version)

An unofficial, work-in-progress port of the Xbox 360 (XBLA) release of Bejeweled 3 to the PlayStation Vita. It uses
static recompilation. The game's PowerPC code is translated to C++ ahead of time and built for the Vita's ARM CPU.
It is not emulation.

**This is an in-progress port.** It boots, the game modes play, and progress saves, but it is not finished. Expect
bugs, slowdowns and rough edges. See [Status](#status) for details.

## Please read first: this is a vibecoded port

Most of the code and documentation in this project was written with an AI coding assistant. I directed the work,
tested it and made the decisions, but I did not write most of it by hand.

I did it this way because I have a full-time job. I don't have the time to reverse engineer and port a game by hand,
and I just want to play Bejeweled 3 on the go. If you would rather not use or support AI-assisted software, that is a
fair position. Please don't download it, and no hard feelings.

## About this account

The account hosting this repository is a throwaway account, created only for this release.

- **Please do not send direct messages to this account** in any form. They will not be read or answered.
- **If you find a problem, open an issue in the [Issues](../../issues) tab** of this repository. Include your Vita
  model, firmware, plugins and what you did when it went wrong. Logs help (see [Logs](#logs)).

## Why the Xbox 360 version

The port starts from the Xbox 360 version because a Nintendo Switch port of it already exists:
[bejeweled3-nx](https://github.com/ChanseyIsTheBest/bejeweled3-nx). That project already recompiles the 360 game with
the ReXGlue SDK and solves most of the hard problems, such as the renderer, audio, file formats and save data. This
port builds on it and replaces the Switch parts with Vita ones.

The PC version would have meant recompiling a different executable for a different CPU and graphics API from scratch.
That would take far more time than adapting an existing, working port.

## No game files included

This repository contains **no game code or data**. That covers the executable, generated code, textures, sounds and
compiled shaders. You need your own legally obtained copy of Bejeweled 3 for Xbox 360 (XBLA). The build scripts take
the game files from your copy and keep everything derived from them out of the VPK. The VPK contains only the port's
own code. The game files go into `ux0:data/bejeweled3/` on your Vita.

Please do not ask for game files, prebuilt game data or links to them in the issues.

## Screenshots

| | |
|---|---|
| ![Main menu](docs/screenshots/menu.png) | ![Mode select](docs/screenshots/modes.png) |
| ![Classic mode](docs/screenshots/classic.png) | ![Dialog with Vita button prompts](docs/screenshots/prompts.png) |
| ![Controls screen with the redrawn Vita layout](docs/screenshots/controls.png) | |

The screenshots were captured in the Vita3K emulator at the Vita's native 960x544 resolution. They are screenshots of
the running game, for illustration only. The game's art belongs to its owners.

## Status

Working:

- Boots to the menus and plays the game modes, including Classic, Zen, Lightning and Quest.
- Saves and progress.
- Audio and music.
- Local leaderboards, using the game's own leaderboard screens.
- The Vita system username replaces the Xbox profile.
- Achievements as Vita trophies. There is one trophy for each badge tier (Bronze, Silver, Gold, Platinum) and a
  platinum trophy. Badges you already earned are synced on start. This needs the NoTrpDrm plugin, because homebrew
  can't sign a trophy pack.
- PS Vita button prompts. The Xbox button glyphs are replaced with Vita ones.
- A redrawn controller image on the Controls screen, for both control schemes.
- Front touch screen: you can swap gems by touch, and tap the on-screen button prompts.

In progress or known issues:

- **Performance is the main open problem.** The game runs, but well below 60 fps, and gameplay slows down (see
  [Performance](#performance)).
- A few messages that should never appear still mention Xbox LIVE (for example "connection to Xbox LIVE has been
  lost").
- Memory use and long-session stability are still being tested on hardware.
- The build steps below have not been re-tested from a clean checkout. They may need fixes.

Button mapping:

| Action | Vita |
|---|---|
| Select / swap gems (Primary scheme) | Cross |
| Swap left / up / right / down (Blitz scheme) | Square / Triangle / Circle / Cross |
| Move cursor | Left stick or D-pad |
| Swap direction | Right stick |
| Hint | L |
| Zen options | R |
| Pause | START |
| Restart | SELECT |
| Back | Circle |

## Performance

Measured on a real PS Vita. Vita3K numbers are not meaningful for this port and are not used.

| Scene | Stock clock (333 MHz CPU) | Overclocked (500 MHz CPU) |
|---|---|---|
| Main menu | about 10-12 fps | - |
| Level 1 (with the animated backdrop and particles) | about 7-11 fps | - |
| Level 2 | - | about 13-23 fps |

The target is a stable 60 fps at stock clocks. The port is not there yet.

**Why it is slow.** All the game's work runs on one thread, on one of the Vita's three CPU cores. That core is
90-98% busy. About three quarters of its time goes to building each frame on the CPU: the animated backdrop,
particles and sprites. The rest goes to the game logic. The GPU is mostly idle, waiting for the CPU.

**Game speed.** When the CPU can't keep up, the game slows down instead of skipping logic updates. It runs at most
2 logic updates per drawn frame. Gameplay can look like slow motion in heavy scenes, but scoring, timers and
the board stay exactly as on the Xbox 360.

**What has been done so far:**

- Shaders are precompiled for the Vita and loaded from a cache, so there are no compile stalls.
- The game's memory is mapped into one fixed window, so guest memory accesses are a single lookup.
- The hottest game functions run as hand-checked native C++ instead of the generic recompiled code.
- Faster floating-point paths where the result is provably identical.
- The game thread has a CPU core to itself; audio and the other threads use the other two cores.
- Being tested: the hottest code linked together, for fewer instruction-cache misses, and the game's small memory
  copies (6 per sprite) run inline instead of through a full function call.

Gameplay went from under 1 fps in the first hardware builds to the numbers above.

**What is next:** more hand-written native code for the sprite, particle and backdrop routines, which take most of
the frame time. An optional setting may draw the animated backdrop at a lower rate. The particle effects will stay as
they are unless there is no other way.

## Progress

| Area | State |
|---|---|
| Boot, menus, all game modes | Working |
| Saves | Working |
| Audio and music | Working |
| Trophies (NoTrpDrm) | Working |
| Local leaderboards | Working |
| Vita username in place of the Xbox profile | Working |
| Vita button prompts and controls art | Working |
| Touch screen | Working |
| LiveArea art | Working |
| Performance at stock clocks | In progress (see above) |
| Long-session stability | Being tested |
| Xbox LIVE messages | A few left |

## Requirements

- A PS Vita or PS TV on HENkaku/Ensō, or Vita3K for testing.
- [kubridge](https://github.com/bythos14/kubridge), the stock release, loaded as a kernel plugin.
- [NoTrpDrm](https://github.com/Princess-of-Sleeping/NoTrpDrm), only for trophies.
- Your own copy of Bejeweled 3 (Xbox 360, XBLA).
- A Linux PC to build. These tools were used:
  - [VitaSDK](https://vitasdk.org)
  - CMake, Ninja, Python 3, clang, zstd
  - `rsvg-convert`, from librsvg, for the controls art

## Building

The port is distributed as changes on top of bejeweled3-nx. The `port/` folder contains:

- `bj3vita_vita.patch`: the port's changes to bejeweled3-nx, at upstream commit `6d6f3d7`. It contains no generated
  game code.
- `patches/apply_*.py`: idempotent edits applied after code generation. Some of them edit generated or downloaded
  files and can't be in the patch.
- `vita/`: the Vita platform layer, the GXM renderer back end, the toolchain files and the LiveArea assets.
- `tools/`: setup, asset conversion, controls art, shader packing and test scripts.

### Steps

1. **Install VitaSDK**, including the kubridge, SDL3, opus and libshacccg stubs:
   ```
   export VITASDK=~/vitasdk PATH=$VITASDK/bin:$PATH
   git clone https://github.com/vitasdk/vdpm ~/vdpm && cd ~/vdpm && ./bootstrap-vitasdk.sh && ./install-all.sh
   ```

2. **Set up the work tree.** This step:
   - clones bejeweled3-nx;
   - applies the port patch;
   - fetches the third-party sources;
   - extracts the game from your package.

   ```
   BJ3_PKG="/path/to/your/Bejeweled 3 XBLA package" bash port/tools/setup_workspace.sh
   ```

3. **Generate the code** from your copy of the game, then apply the post-generation patches:
   ```
   bash port/tools/build_codegen.sh && bash port/tools/codegen.sh
   for p in port/patches/apply_*.py; do python3 "$p" ~/bj3vita; done
   ```
   The generated code stays in `~/bj3vita/app/generated`. Never publish it.

   Optional: `port/tools/vita_hot_order.py` makes a link order file (`out/vita/hot_order.ld`) from the profiler's
   `perf.log`, so that the hottest functions are linked together. Without the file the link is unchanged.

4. **Configure and build:**
   ```
   cd ~/bj3vita
   cmake -G Ninja -S app -B out/vita \
     -DCMAKE_TOOLCHAIN_FILE="$PWD/tools/vita/cmake/vita-arm.cmake" -DCMAKE_BUILD_TYPE=Release \
     -DBEJEWELED3_GUEST_WINDOW=ON -DBEJEWELED3_RNG_TRACE=OFF -DBEJEWELED3_NATIVE_RENDERER=OFF \
     -DREXGLUE_BUILD_TESTS=OFF
   cd out/vita && ninja
   ```
   This produces `out/vita/bejeweled3.vpk`, with title ID `BJWL00003`.

5. **Convert the game data for the Vita.** These steps work only on your local copy:
   - Repack the textures for the Vita's memory budget:
     ```
     python3 port/tools/rsb_vita_repack.py <game_root>/main.rsb main_vita.rsb
     ```
   - Replace the Xbox button glyphs and the controller image with the Vita ones. Download Kenney's
     [Input Prompts](https://kenney.nl/assets/input-prompts) pack (CC0) first. This step does not use any AI-generated
     art; the controller is drawn from vector shapes in `vita_controls_art.py`.
     ```
     python3 port/tools/rsb_vita_controls.py main_vita.rsb main.rsb --kenney <path to the unzipped Kenney pack>
     ```
   - Replace the Xbox-specific text, such as "LB"/"RB" and "Gamertag", with Vita wording. This edits the file in
     place:
     ```
     python3 port/tools/rsb_vita_strings.py main.rsb
     ```
   - Build the shader pack. The game's shaders are translated with XenosRecomp and compiled to Vita GXP. Run the
     game once; it saves any missing shaders to `ux0:data/bejeweled3/shader_capture/`. Copy those files into
     `out/renut_shader_dump`, then:
     ```
     cd ~/bj3vita
     X=out/linux_win/xenos_recomp/build/XenosRecomp/XenosRecomp
     C=app/thirdparty/reblue-XenosRecomp/XenosRecomp/shader_common.h
     mkdir -p out/vita_shaders/hlsl
     $X out/renut_shader_dump out/vita_shaders/hlsl_cache.cpp $C out/vita_shaders/hlsl
     cd out/vita_shaders && python3 <repo>/port/tools/vita_cg.py hlsl_cache.cpp hlsl vita_shaders.pack --cg-dir cg
     ```
     Copy `vita_shaders.pack` to `ux0:data/bejeweled3/`.

6. **Install:**
   - Install the VPK.
   - Copy the game folder, with the converted `main.rsb`, to `ux0:data/bejeweled3/game_root/`.

## Logs

The port writes logs to `ux0:data/bejeweled3/logs/`. Attach the latest one to bug reports, after removing anything
personal.

## License

GPL-3.0. See [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md). bejeweled3-nx is GPL-3.0, so this port is too. The
ReXGlue SDK parts stay under BSD-3-Clause.

The license allows you to study, change and share this code. If you share it, or anything built from it, such as a
VPK or a fork, you must:

- publish the full source under the same license;
- keep the license and the notices;
- credit the original work as described in [NOTICE.md](NOTICE.md);
- mark your changes.

Re-uploading this work without its source, without the license or with the credits removed violates the license.

## Credits

This port would not exist without:

- [bejeweled3-nx](https://github.com/ChanseyIsTheBest/bejeweled3-nx) and the ReXGlue Switch ports it comes from, by
  NebadasSwifty, ChanseyIsTheBest, StevenSND and contributors;
- the [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk), by Tom Clay;
- [Xenia](https://xenia.jp);
- [reNut](https://github.com/masterspike52/reNut), by masterspike52;
- [plume](https://github.com/renderbag/plume);
- [XenosRecomp](https://github.com/hedge-dev/XenosRecomp);
- [VitaSDK](https://vitasdk.org);
- [kubridge](https://github.com/bythos14/kubridge), by bythos14;
- [Vita3K](https://vita3k.org);
- [Kenney](https://kenney.nl)'s Input Prompts.

The full list is in [NOTICE.md](NOTICE.md).

## Disclaimer

Bejeweled and PopCap are trademarks of Electronic Arts Inc. PlayStation and PS Vita are trademarks of Sony Interactive
Entertainment Inc. Xbox and Xbox 360 are trademarks of Microsoft Corporation. This is a fan project. It is not
affiliated with, endorsed by or sponsored by any of them. It is provided as is, without warranty. Use it at your own
risk.
