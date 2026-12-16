# Optimization rules: Bejeweled 3 Vita port

The goal is speed and memory, never a different game. An optimization that breaks any rule below is
reverted, however much it gains. When a rule and a gain conflict, the rule wins.

## 1. What must never change

### 1.1 Game logic
- **No change to what the game computes.** Every recompiled guest function must produce the same
  results, the same memory writes and the same calls, in the same order, as the PowerPC original.
- **Native replacements** (hand-written C/C++ or NEON versions of hot guest functions) are allowed only
  if they are **bit-exact**: same outputs, same memory side effects, for every input the game can give.
  Each one ships with a runtime switch and must pass the verify mode (§4.2) before it is turned on.
- **No patching of game behaviour**: scoring, match rules, gem generation, cascades, special gems,
  timers, mode rules, difficulty, menus, save format. Workarounds for a *port bug* (a crash the
  console never had) are allowed only when they make the port behave like the console, and each one
  is documented with its evidence.

### 1.2 Randomness
- **The random number generator is untouchable.** No change to its algorithm, its seed, its state, or
  how many times and in what order it is called.
- **No skipped, merged, reordered or speculative logic updates.** If the game draws a random number in
  an update, that update runs, in order, every time.
- **No added calls to guest code** that consume random numbers (for example a "pre-warm" that runs a
  game function early).
- The board after N moves with a given seed and input must be identical to the reference (§4.1).

### 1.3 Timing and pacing
- **The game's update rate is fixed by the game.** No change to the logic tick, its delta-time, or the
  number of updates per second of game time. If the Vita is too slow, the game runs slower or drops
  *frames it draws*; it never drops *updates*.
- Animation speed, timer modes (Lightning, Zen pacing, etc.) and sound sync must match the console at
  the same game time.

### 1.4 Floating point
- **No `-ffast-math`, `-ffinite-math-only`, `-funsafe-math-optimizations` or reassociation on the
  recompiled game code.** Float results must match the PowerPC semantics the code generator emits.
- **Fused multiply-add only where the PowerPC instruction is itself fused** (`fmadd`/`fmsub` family);
  everywhere else `-ffp-contract=off` on game code.
- NEON vectorisation of game code is allowed only when it is bit-exact (flush-to-zero and NaN
  behaviour included) and verified (§4.2).

### 1.5 Visuals
Allowed: changes in **scale or encoding** that keep what is drawn the same.
- Rendering resolution (960x544 or lower internal resolution, upscaled), aspect-correct scaling.
- Texture downscaling, mipmap generation, texture compression (DXT/UBC/PVRTC) and format conversion.
- Shader precision and instruction-level optimisation, if the image stays within the tolerance of §4.3.
- Batching, culling of fully off-screen or fully occluded draws, state-change reduction, caching.

#### 1.5a Resolution and texture sharpness (the user, 2026-12-15: "I just don't want the textures to be blurry")
The Vita has one screen mode, ever: 960x544. The game was made for 1280x720, so everything on screen is shown
at 0.75 of its 720p size. From that:
- Render directly at 960x544 (no 720p render scaled down afterwards). No lower internal resolution for the
  final image.
- A texture may be downscaled to **no less than 0.75** of its original size in each axis: at that size it still
  has at least one texel per screen pixel where the 360 had one per 720p pixel, so it is as sharp on the Vita as
  the original is at 720p. Downscaling uses a high-quality filter (box/Lanczos on linear-light data), once,
  offline on the user's machine, mipmaps regenerated from the full-size image.
- Textures that are drawn magnified or at a fixed texel-to-pixel ratio (fonts, UI text, pixel-exact UI) keep
  their full size unless a measurement shows the on-screen scale allows less. When in doubt: full size.
- Compressed (DXT) textures stay in the same family (the Vita's GPU samples UBC1-3 = DXT1-5 natively): a
  re-encode only when a texture is downscaled, never a lossier format.
- Check: §4.3 image comparison against the 720p reference downsampled to 960x544 with the same filter.
- Exception (the user, 2026-12-15, "an afterthought for now"): a **user option** to render below 960x544 may be
  added late, for the worst effect-heavy boards. Off by default; the default build obeys every rule above.

#### 1.5b Performance is judged on the worst boards, not the calm ones
Late games are full of special gems (flame, lightning, supernova, hypercubes) going off together, with particles
and glows over the animated background. Frame-time claims are measured on such a workload (§3), not only on the
random-input board, which rarely makes a special gem.

Not allowed: changes to **what** is drawn.
- No removing or thinning particles, effects, glows, backgrounds, animations, transitions or UI.
- No changing colours, gamma ramp, blend modes, layout, fonts, text or timing of visual events.
- No cropping, stretching or moving of the playfield (letterbox/pillarbox for aspect is allowed).
- An effect may be rendered more cheaply (for example at lower internal resolution) but must still be
  visibly the same effect.

### 1.6 Audio
- Allowed: re-encoding (Opus/ADPCM, bitrate, 48 kHz), decoding on another thread, mixing on NEON
  (bit-exact not required for audio; audible equivalence is).
- Not allowed: removing sounds or music, changing volume balance, pitch or timing.

### 1.7 Content and legality
- No game data, decrypted executable, or anything derived from them in the repository or the VPK.
  The user supplies their own XBLA package; asset conversion runs on the user's machine.
- Sony modules (`libshacccg.suprx` etc.) are never shipped.

## 2. What is fair game
- Memory layout of the guest (page table, pools, compaction), host allocators, streaming and caching of
  `main.rsb` reads, texture residency.
- Code generation of the *host* code: register allocation, inlining, dead-store removal, devirtualising
  indirect calls whose target is proven, as long as guest semantics are kept (§1.1).
- The runtime (kernel/XAM emulation, threading, file I/O, audio, video decode, renderer).
- Thread placement and priorities, CPU/GPU clocks, compiler flags on the runtime and renderer.
- Dropping *drawn* frames under load (never updates, §1.3).

## 3. How every optimization is done
1. **Measure first.** A before number, on the same build, input script, seed and conditions.
2. **One change at a time,** behind a runtime switch (cvar) defaulting to off until verified.
3. **Pass the gates of §4.** All of them, every time.
4. **Measure after,** same conditions. Report the condition in full (device, clocks, scene, frames).
5. **Record it** in `OPTIMIZATIONS.md`: what changed, the switch, before/after numbers, gate results.
   Numbers from the PC or Vita3K are never presented as Vita hardware results.

## 4. Verification gates
### 4.1 Lockstep (logic and RNG)
Fixed test seed (`REX_BEJEWELED3_TEST_SEED`), fixed input script, fixed frame clock. Record the reference
once from the unoptimised build; every candidate must reproduce, frame for frame over the whole script:
- the board (every gem's colour and type) and the score after each move,
- the RNG state (or the sequence of its outputs) at the end of every logic update,
- the sequence of game-mode/state transitions.
A single difference fails the gate.

### 4.2 Native-replacement verify
`REX_BEJEWELED3_CPU_VERIFY=true` runs every native replacement against the recompiled original and
compares results and memory writes. Zero differences over the lockstep script and a 10-minute soak.

### 4.3 Image comparison
Same lockstep run, frames captured at fixed game frames, compared against the reference at the same
resolution (reference downscaled when the candidate renders lower). Gate: no structural difference
(missing or added elements); mean absolute difference within the threshold set from the reference's own
run-to-run noise. Every failure is looked at by eye before any threshold is relaxed.

### 4.4 Soak
30 minutes of scripted play per mode touched, no crash, no guest access violation, no memory growth
beyond the steady state.

## 5. Order of work
Correct first, then fast: the port must run the game correctly on the Vita before optimization starts.
Memory comes before speed, because the game does not fit yet (372 MB touched against a 365 MB budget).
