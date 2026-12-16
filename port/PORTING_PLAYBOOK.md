# Porting playbook: Xbox 360 (XBLA) games to the PS Vita

How the Bejeweled 3 port was done, what went wrong and how it was fixed, and how to start the next one (Bejeweled
Twist, Bejeweled 2, ...). The detailed day-by-day log is `OPTIMIZATIONS.md`; the hard rules are
`OPTIMIZATION_RULES.md`; this file is the condensed method. Last updated 2026-12-16.

---

## 1. The pipeline in one picture

```
XBLA package (your own copy)
  └─ decrypted .xex (PowerPC game code)
       └─ ReXGlue codegen ──► C++ for every guest function (app/generated, ~144 MB, never shared)
                                  │
  ReXGlue SDK (the "Xbox kernel" in C++: threads, memory, files, XAM, audio/XMA, input)
  Renut renderer (Xenos GPU commands → plume API)  ── plume_gxm (our GXM back end for the Vita)
  App layer (bejeweled3-nx: per-game hooks, touch, menus, native hot functions)
                                  │
                         VitaSDK GCC (Thumb-2, Cortex-A9) ──► eboot.bin ──► VPK (code only)
Game data (from the package) ──► ux0:data/bejeweled3/ on the card, never in the VPK
```

- **Static recompilation**, not emulation: every PowerPC function becomes a C++ function. The game's logic runs as
  native ARM code; only the Xbox system (kernel, GPU, audio) is reimplemented.
- We started from **bejeweled3-nx** (a Switch port on the same SDK). The Switch port gave us: the recompiled game
  working, Renut, touch controls, native "hot" replacements of slow functions, and a newlib/console code path.
  **Twist and Bejeweled 2 have no such head start**: the codegen, kernel coverage, game hooks and renderer
  correctness must be brought up first, on the PC (Linux build), before any Vita work.

## 2. Ground rules (the user's, binding)

- Local only: never push, never open PRs/issues, never touch other people's remotes. No commits unless asked.
- **Never** put game data, the decrypted executable, anything derived from them (generated code, compiled game
  shaders/GXP) or Sony modules (e.g. `libshacccg.suprx`) in a repo or in the VPK. The VPK = eboot + LiveArea only.
- Game logic must not change: bit-exact recompiled code, RNG untouched, no fast-math, fixed update rate
  (`OPTIMIZATION_RULES.md`). Workarounds only for port bugs, and documented with evidence.
- Must run on a **stock** modded Vita: stock kubridge (v0.3.1_hotfix), no DMR/CapUnlocker, never patch plugins.
- Always hand over a **VPK** (an eboot swap leaves no LiveArea bubble). Copy over USB with sync + direct-I/O
  read-back sha256 check (`~/vita_copy.sh`), the cable is slow and flaky.
- 32-bit (RGBA8) textures only: 16-bit (4444/565) gradients looked bad to the user.
- The PC (15 GB RAM): **one heavy job at a time** (Vita3K, a native game run, or a build). Three at once OOM-killed
  VS Code on 2026-12-16.
- sudo: ask; never store the password. Normal TLS; never install a company CA.

## 3. Where things live

| What | Where |
|---|---|
| Notes, patch scripts, Vita sources | `~/Documents/bejeweled3-vita/port/` (`patches/`, `vita/`, `tools/`, `tests/`) |
| The working tree (git, built) | `~/bj3vita` (`out/vita` = Vita build, `out/linux_win` = native Linux build) |
| VitaSDK | `~/vitasdk` (`export VITASDK=~/vitasdk PATH=$VITASDK/bin:$PATH`) |
| Local Vita3K (patched, can run the port) | `~/vita3k_src/build/linux-ninja-clang/bin/Release/Vita3K --frontend sdl -r BJWL00003` |
| Vita3K's card | `~/.local/share/Vita3K/Vita3K/ux0` (game files in `ux0:data/bejeweled3/`) |
| Rebuild everything from scratch | `port/handoff/restore.sh` (applies every patch in order) |
| Console logs | `ux0:data/bejeweled3/logs/*.log` |
| Hardware handoff | `~/bj3_runs/handoff_1216/` (VPK + data to copy) |

## 4. The working method

1. **Every change to the SDK / app is an idempotent patch script** `port/patches/apply_<topic>.py <tree>`: it finds
   an exact anchor, replaces it, refuses if the anchor is missing or ambiguous, and only writes when the content
   changes (otherwise every build recompiles FFmpeg: ~5 min). The tree can be rebuilt from the upstream repo +
   scripts at any time; nothing lives only in `~/bj3vita`. Each script's docstring says *why*, with the evidence.
2. Vita-only behaviour goes under `#if defined(__vita__)`; other platforms keep their code, so the PC reference
   build stays comparable.
3. **Log every finding** in `OPTIMIZATIONS.md` (what was seen, the cause, the fix, how it was verified, numbers).
4. Prefer **settings over code**: many problems were a cvar sized for a PC/Switch (`port/vita/bejeweled3_vita_defaults.toml`
   is applied on the Vita: render height, IO caches, audio queue, texture cap ...).
5. Measure before optimising: add a counter or a log line first, fix second, re-measure third.
6. Verify each fix the cheapest way that is still real: unit test on the PC (exhaustive where possible, e.g. all 2^32
   floats), then Vita3K with the same seed, then the console.

## 5. Bring-up order (what happened, what to expect next time)

### 5.1 Compile for 32-bit ARM
- Platform macros: `__vita__` → REX_PLATFORM_VITA (+ the Switch's newlib branches); REX_ARCH_ARM32.
- No `__int128` on 32-bit GCC: `mulhd/mulhdu` and a fast divide rewritten from 32x32→64 products (tested against
  __int128 on 50M+ cases).
- Missing libc bits (`roundevenf`, `timegm`, `creat`, `posix_memalign`): `vita_libc_supplement.c`, each tested
  against glibc.
- **Guest addresses must not depend on host pointer size**: the CRT heap (o1heap) stored host-pointer-sized headers
  in guest memory → different addresses from the first allocation. Fixed with a 64-bit layout on 32-bit.
- FFmpeg as plain C (config generated from the aarch64 one with the arch switches off).

### 5.2 CPU correctness (the self-check)
The SDK runs an instruction-forms self-check at boot (`bejeweled3_selfcheck_failed.txt` on failure). On the Vita:
- `fctiw/fctid` rounded halves away from zero → use `vcvtr` (FPSCR rounding mode) and an exact 2^52 trick.
- FPSCR.DN (default NaN) was on → NaN payloads lost. Cleared for every guest thread.
- Unaligned NEON load of a byte table (alignment fault on hardware only) → `alignas(16)`.
- Fused multiply-add only where the PowerPC op is fused (`-ffp-contract=off`).

### 5.3 Memory (the Vita has ~365 MB for everything; this was the first real blocker)
- The Xbox game expects ~512 MB of guest address space. **Compact guest window**: 46 slots of 16 MB (736 MB of
  *address space*), a 256-entry translation table, physical RAM only for pages the game actually allocates.
- **kubridge commit is unusable** with the stock plugin (committing inside a reservation hangs the shell at app
  close). Solution: find free address space with a no-fixed-address reserve, free it, then back each 64 KB chunk
  with an ordinary memblock at a fixed address inside that span. Fixed-address calls outside a known-free span
  *panic the kernel*. The game also reads memory it never allocated → commit-on-touch from the fault handler.
- Host thread stacks: 16 MB each on PC → measured real frame sizes → `max(1 MB, 2 x guest stack + 256 KB)`.
- The game heap was 135 MB: ~93 MB were PopAnim frames that copy every object state for every frame. **Frame
  sharing** (identical arrays share one refcounted copy, by link-wrapping the loader/resize/free) → −83 MB, verified
  by rehashing every shared array.
- Function table: 8-byte slots → host-pointer-size (4 bytes) on 32-bit: −8 MB.
- Host heap (newlib, 80 MB): an allocation recorder (`--wrap=malloc,...`, `[heap]` line with callers) found the
  owners: IO range cache (leaking 20 MB), ImGui font atlas, FFmpeg XMA decoders (5.7 MB each → 0.4 MB), Renut's
  capture pool. 56 → 26 MB at start.
- **GPU memory leak (2026-12-16)**: Renut's texture eviction policy defaulted on for the Switch only, and GXM reports
  no budget, so no texture was ever released (23 → 76 MB of the 96 MB CDRAM heap in 17 min). Fixed by settings:
  `banjo_renut_memory_policy = true`, `bejeweled3_renut_texture_cap_mb = 48`.
  **Lesson: grep for `REX_PLATFORM_SWITCH` defaults; the Vita needs most of the Switch's console limits, tighter.**

### 5.4 Renderer (plume_gxm.cpp)
- Milestone 1: clears only (boot + logic check). Milestone 2: real draws.
- Game shaders: XenosRecomp HLSL → `vita_cg.py` → Cg, compiled **once on the console** by libshacccg (vitaShaRK) into
  a GXP cache on the card (`ux0:data/bejeweled3/gxp`); missing shaders are captured at run time and added.
  Gotchas: vitaShaRK's size param is the *source length*; CgFX keywords (`pass`) are reserved; XenosRecomp's
  `FLT_MIN` is the lowest float (not C's) → white gems when wrong.
- plume_gxm records ops into lambdas and replays them at submit (Renut fills buffers late).
- Bugs that cost the most time: texture index bits carrying scale codes (mask `& ((1<<26)-1)`), shader cores freed
  while pipelines still used them, a libshacccg load race, uninitialised texture memory (garbage blocks: zero new
  textures), a bilinear 960x540→960x544 present (blur: draw 1:1 centred).
- Render at 960x540 (0.75 of 720p, nearest multiple of 180 to 544).

### 5.5 Audio
- **SDL3's Vita backend opened a stereo port with a 6-channel buffer** → glitchy slow-motion sound, also on hardware.
  Force stereo in the driver and clamp in SDL. Verified with an output dump (`audio_dump_output_s`) and
  `wav_check.py` (dropouts, clicks, frame seams).
- XMA (the 360's audio codec) through FFmpeg: contexts created lazily, sized to 1 stream / 2 channels.
- Audio threads must run above the game threads, and XMA should be decoded on the decoder thread
  (`audio_xma_in_worker = 1`, the Switch's setting); queue 16 frames (85 ms). Without this, heavy effects can delay
  or stutter sounds.

### 5.6 Input
- SDL gamepad: Cross = A (correct by default).
- Front touch: the app's touch layer (from the Switch) + `sceTouchPeek` (panel 1920x1088 → the 960x540 frame at y=2);
  the window's mouse forwarding off on the Vita (double touches otherwise).

## 6. Testing toolkit

| Tool | What it does |
|---|---|
| Local Vita3K build | Runs the real eboot. Patched: kubridge memblock + commit-on-touch, `runClocks` per thread. Use `--frontend sdl` and turn off update checks. |
| `bejeweled3_test_seed = 12345` + a save snapshot | Same board every run: deterministic comparisons. |
| `bejeweled3_input_script` | Timed button presses (`<s>s:BUTTON` / `<frame>:BUTTON`) to drive menus. |
| `bejeweled3_input_live_file` + `bot.py`/`board.py` | A bot reads the board from screenshots and plays real moves through a polled file. Long soak tests. |
| `ydotool` (own `ydotoold` socket) + KWin cursor feedback | Real mouse clicks into Vita3K = real Vita touch input. Pointer acceleration → move, read back, correct. |
| `pin.sh` (KWin script) | Keeps the game window at a fixed place for screenshots. |
| Native Linux build (`out/linux_win`) | Same game code on x86: gdb stack sampling (launch under gdb, SIGINT from outside: ptrace_scope=1), debug logs of kernel calls. |
| Lockstep gate (`OPTIMIZATION_RULES.md` 4.1) | Proves an optimisation did not change the game (draw-by-draw compare with a reference). |
| Console | USB copy with read-back check, the user installs the VPK, logs read back from `ux0:data/bejeweled3/logs`. |

**Built-in diagnostics (every 600 presents ≈ 10 s, in the game log / TTY):**
- `[renut] 10.0 s: N game frames (fps), render thread busy ...` — frame rate and render cost.
- `[gxm] ... draws, scenes, buffers MB, textures MB, host heap MB` — GPU memory and host heap.
- `[mem] free: user / CDRAM / phycont` — the system's own free memory: **the leak check on the console**.
- `[heap] ... caller=KB` — the largest live host allocations by caller (addr2line on `out/vita/bejeweled3`).
- `[cpu] <thread> <pct>%` — each thread's real CPU share from the kernel (`runClocks`); guest threads are named
  `X<entry address>` so a hot thread maps to `sub_<address>`.
- The instruction self-check at boot; `[pam_share]` frame-sharing totals.

## 7. Vita gotchas (each cost hours)

- Alignment faults happen on hardware but **not** in Vita3K.
- An unclaimed fault that calls `abort()` recursed ~7,900 times (abort ends in `udf`) and hung the console: the fault
  handler logs once and calls `sceKernelExitProcess`.
- Log lines must be synced (`sceIoSyncByFd` + `sceIoSync`) or a kernel panic loses them.
- The eboot's load address varies per run: print a known function's address to recover the offset.
- `printf` does not reach Vita3K's TTY; `sceClibPrintf` does.
- Hand-written "hot" native copies of guest functions exist (`app/generated/hot/n_*.h`): instrumenting the generated
  `sub_` body does nothing when a native copy replaces it.
- Vita3K's audio and timing are not the console's: judge sound glitches on hardware or from an output dump.
- zsh does not word-split `$VAR` (use `${=VAR}`); `pgrep -f` matches itself (`pgrep -f "nam[e]"`).

## 8. Starting the next game (Twist, Bejeweled 2)

Order of work, with what Bejeweled 3 taught:
1. **Confirm the package**: own copy, XBLA (.xex inside an STFS package), title ID, `XGameplay` imports list.
   Bejeweled 2 on Xbox 360 is an XBLA title (2006) and the same path applies; the PC (SexyApp, Win32 x86) version
   would need a different recompiler entirely.
2. **PC first (Linux build)**: run ReXGlue codegen, build the SDK + generated code on x86, get to the title screen
   with the generic renderer. Expect missing kernel/XAM exports (implement or stub with the console's behaviour),
   and per-game hooks the Switch port gave us for free for BJ3 (touch, input remaps, menus).
3. **Reference + gate**: record a deterministic reference (seed + input script) before optimising anything.
4. **Vita build**: reuse every `apply_vita_*.py` here; most are game-independent (platform, memory window, stacks,
   FPSCR, fcti, XMA, audio, GXM renderer, touch, diagnostics). Game-specific ones: PopAnim sharing (any PopCap
   PopAnim game benefits: check the heap walk first), hot natives, render scale.
5. **Memory budget early**: heap walk on the PC (`heapwalk.py`), cold-page probe, then the console's `[mem]` line.
6. **Renderer**: capture the game's shaders on the PC, convert to Cg, precompile on the console.
7. **Soak test** with a bot for an hour before handing over; watch `[gxm]` textures, `[heap]`, `[mem]`.

## 9. Leaderboards (done, 2026-12-16)

Local, in the game's own Leaderboards screens. Code: `sdk_extra/xam_leaderboards.cpp`, patch `apply_vita_live.py`.

- **Sign-in**: cvar `xam_live_signin` (on in `bejeweled3_vita_defaults.toml`) makes the profile report state 2
  (Live). Nothing else Live is emulated: Show Gamer Card is a no-op.
- **Which views and columns**: from the game's own XDBF ('XVC2' block): column records of 0x20 bytes
  (u32 property, u32 flags, u16 column id, u16 string id), blocks split by 'XPBM', and a view table of 0x10-byte
  records {u32 view id, u32, u16 block index, u16 name}. Find the table by the block-index run 0,1,2,..., not by a
  fixed offset (a fixed offset gave every view Classic's columns).
- **Writes**: XGI 0xB0025 `XSessionWriteStats`. The real buffer is 24 bytes: {u32 session, pad, u64 xuid @8,
  u32 numViews @16, u32 pViews @20}. The SDK read it 4 bytes early, got ~3 billion views and flooded the log: read
  the 24-byte layout and cap at 16 views.
- **Before writing** the game calls XUserReadStats (own XUID) and XLIVEBASE 0x0005000D. 0x5000D was unimplemented,
  which showed "Error writing to leaderboards": answering X_E_SUCCESS is enough.
- **Reads**: `XamUserCreateStatsEnumerator` type 1 = pivot on rank (Overall), type 0 = pivot on own XUID (My Score
  and the results-screen mini board). The enumerator writes the whole XUSER_STATS_READ_RESULTS once.
- **Store**: `<user_data_root>/leaderboards/<titleid>.txt`, top 10 per view. Player name: the Vita's account name
  (`sceAppUtilSystemParamGetString`, read lazily; calling `sceAppUtilInit` in the UserProfile constructor gave a
  white screen at boot).

## 10. Trophies (done, 2026-12-16)

Achievements and the game's badges become Vita trophies (needs the NoTrpDrm plugin on the console; without it the
game runs without trophies). Code: `vita/core/trophies_vita.cpp`, patch `apply_vita_trophies.py` (calls
`RexVitaTrophiesStart` at the end of `KernelState::LoadAchievementsData`).

- **No pack is shipped** (it would be derived from the game): on first run a worker thread builds
  `app0:sce_sys/trophy/<COMMID>_00/TROPHY.TRP` from the XDBF (achievement names, texts, icons) and the game's
  `main.rsb` (badge art), and writes `PACK.VER`; a different `kPackVersion` rebuilds it. A console that already
  registered an older set keeps it until `ux0:user/00/trophy/conf|data/<COMMID>_00` are deleted.
- **TRP format**: big-endian header 0x40 (magic DC A2 4D 00, version 3, u64 file size, u32 count, u32 0x40, u32 1,
  SHA-1 over the whole file with the hash field zeroed at 0x1C), 0x40-byte entries (name[32], u64 offset, u64 size),
  data 16-byte aligned. TROPCONF.SFM / TROP.SFM are plain XML (`<trophyconf version="1.1" platform="psp2">`).
  Icons are 240x240 PNG, ICON0 320x176.
- **API**: `sceNpTrophyInit(NULL)`, `CreateContext` (comm id + 160-byte zero signature), `CreateHandle`,
  `UnlockTrophy`; 0x8055160F = already unlocked (normal during the catch-up at start). No RegisterContext on the
  Vita (NoTrpDrm handles it).
- **Set** (31): 000 platinum (Bejeweler diamond in the game's platinum badge frame), 001-012 the 12 achievements
  (grade by gamerscore: >=50 gold, >=20 silver, else bronze), group 001 "Badges" = 013-030, the 18 badges that are
  not already an achievement (Ice Breaker = Cold Feat, Heroes Welcome ~ Relics Revealed are left out); common badges
  in a bronze frame, elite in the elite frame.
- **Badge levels**: the profile setting 0x63E83FFF (file `<content root>/<title>/profile/<user>/63E83FFF`, 361 B,
  path from `ContentManager::ResolveGameUserContentPath`): badge j is a u16 LE at 0xB9 + 2j (0 none .. 4 platinum).
  The worker re-reads it when its mtime changes (polled every 3 s) and unlocks bronze-or-better badges.
- **RSB textures** (the Vita's repacked main.rsb): format 0 ARGB8 big-endian, 1 ARGB4444 BE, 256 DXT5 (Xenos
  8-in-16 swapped). Group header: p1off 0x28, p1z 0x2C, p1size 0x30 (zlib when p1z != p1size); ptx records at
  xbeg(0x58) + index * xeach(0x5C): {w, h, pitch, fmt}.
- Vita3K grants the platinum only when every trophy including group ones is unlocked; a real Vita counts the base
  set only.

## 11. Build gotcha: "segment 1 overlaps"

vita-elf-create appends SCE data after the text segment, and the data segment is 64 KiB aligned. A link whose text
happens to end within ~4 KB of a 64 KiB boundary fails with "Cannot allocate N bytes for SCE data ... segment 1
overlaps". `rexglue_vita.cmake` passes `--defsym=__sce_headroom=0x2000` (a hook in VitaSDK's linker script) so it
can never happen.
