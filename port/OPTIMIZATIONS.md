# Optimization log

Every entry follows OPTIMIZATION_RULES.md §3: switch, before/after numbers with the full condition, and gate
results. Status: `planned` → `measured` → `verified` (all gates passed) → `on` (default on).

## Findings that constrain the work

### F1. Fused multiply-add on a CPU without FMA (2026-12-15)
- The code generator emits PowerPC `fmadd`/`fmsub`/`fnmadd`/`fnmsub` (and the single forms) as `std::fma`
  in double precision: 4,319 sites in the generated code. On the PC reference, `std::fma` is correctly rounded.
- The Vita's Cortex-A9 (VFPv3 + NEON) has no fused multiply-add instruction, so `std::fma` is a software call.
- **Checked (VitaSDK 2026.08, newlib in `arm-vita-eabi/lib/libm.a`):** `fma` is one `vmla.f64` (multiply,
  round, add, round: **not fused**); `fmaf` widens to double and does the same. So on the Vita every
  double-precision `fmadd`/`fmsub` would round twice and differ from the 360 and the PC reference (rule 1.4).
- For the single forms it happens to be exact (see O1): float × float is exact in double.
- **Required fix before the first Vita run:** link a correctly rounded `fma` for the game code (FreeBSD msun
  `s_fma.c`, or an exact Dekker/TwoProduct implementation), with a host test against glibc's `fma` on edge
  cases (subnormals, huge exponents, cancellation, NaN/Inf, signed zero).
- Count by form (generated code, 2026-12-15): fmadd 505, fmadds 2843, fmsub 152, fmsubs 422, fnmadds 10,
  fnmsub 88, fnmsubs 548; 5,757 `std::fma` calls in all. The single forms are emitted as
  `double(float(std::fma(double, double, double)))` and can take full-double registers, so they need the
  correct double fma as well (O1 is therefore a run-time check, not a proof; it lives in the fma fast path).
- **Fix: `port/vita/rex_fma.c`** defines `fma` (linked ahead of libm). Fast path: multiplicands with ≤ 53
  significant bits between them and a normal finite product (exponent field > 1) → `x*y + z`, one rounding.
  Otherwise exact integer arithmetic on a 128-bit accumulator from `uint64_t`, round to nearest even.
- **Tested** (`port/tests/fma_test.c`, x86-64, against glibc `fma`): 40,004,096 cases, 0 failures; same count,
  0 failures with the fast path compiled out (`-DREX_FMA_NO_FAST_PATH`). Cases: 16³ specials, random bit
  patterns, everyday exponents, float-derived operands, near-total cancellation, subnormals, overflow edge.
  Compiles with arm-vita-eabi-gcc 15.2 (`-O2 -ffp-contract=off`). Not yet run on ARM or timed.
- Status: fixed in source, to be linked into the first Vita build and timed there.

## Gate 4.1: lockstep (working, 2026-12-15)
- Build: `-DBEJEWELED3_RNG_TRACE=ON` (link-time wrap of `MTRand::Next` = `sub_82528740`; the localized native copy
  owns the symbol, so a hook cannot sit there). Run: `tools/lockstep_run.sh <name> 150` (fps 30, seed 12345,
  input moves anchored to the 211th SRand with `bejeweled3_input_anchor_seed`). Compare:
  `tools/rng_compare.py ~/bj3vita/out/gate/ref_rng.bin <run>/rng.bin`.
- Why fps 30: at 60 the port gives each frame 1 or 2 logic updates by wall-clock time. Why the anchor: loading is
  paced by the wall clock, so the board appeared up to ~180 frames apart; the seeding order never changed.
- Calibration (two runs of the unmodified build): 31 generators with draws, 29 identical, among them the board's
  g182 (4,996,261 draws). g0 (global generator; consumers sub_82989A70, sub_82A3E778) and g90 (sub_82451028/88)
  differ between two identical runs and are ignored. With them ignored: 9,279,587 draws compared, PASS.
- **Update (fast menu prefix, 2026-12-15):** START every 40 frames 300-900, A every 40 frames 980-1500; the board
  at frame ~1113 (~40 s after launch, was ~80 s); anchor seed 205; runs of 100 s. Two runs of the unmodified build:
  every one of 181 generators identical, 5,376,207 draws compared (board generator g180: 4,450,697), with
  **nothing ignored**. Reference: ~/bj3vita/out/gate/ref_rng.bin (re-recorded from this run). The g0/g90 noise of
  the slow prefix is gone.
- **Update (g0 is back, 2026-12-15 afternoon):** g0 differs again between two runs of one binary (compact c1 vs
  c2; earlier win1 vs the reference). Every g0 draw is on the game's main thread, from sub_82A3E778 and its
  neighbours; one run drew g0 twice as often as the other (4,419 vs 2,068 at 0x82a40000) with the same values in the
  same order. The effect it feeds is updated by wall-clock time, so a branch that picks the next call site (a float
  compare in sub_82A3E778) can go either way. No other generator differs. **Verdict rule: `rng_compare.py --ignore 0`**. A g0-only
  difference is noise; anything else fails. Seen so far: 2 of 7 run pairs differ on g0, none on anything else.
- Limits: compares who drew which number, not the board itself; ~70 s of play after the anchor; a change that
  only affects g0/g90 consumers is not caught. A board/score probe would close that, not done yet.

## Memory (the Vita has 365 MB for everything; first blocker)

### M0. What the game uses (Linux reference, W1, 2026-12-15)
- Extent (tools/measure_extent.sh, one view per region): v00000000 0.4 MB at +768 MB; v40000000 155.3 MB in
  0-160 MB plus a little at +768 MB; xex 32.2 MB in 0-64 MB; physical 183.4 MB over 192-432 MB and the top.
- Cold-page probe (src_overlay/bejeweled3_cold_pages.cpp, every 30 s after 100 s, union of all physical views):
  physical touched 203.3 MB, of it **84.9 MB not accessed for 90 s**; v40 heap touched 155.5 MB, of it
  **149.0 MB not accessed for 90 s**. Hot set on a calm board: ~118 MB physical + ~6 MB heap (+ the 32 MB xex).
  0 violations, frame rate unchanged (~38 fps on llvmpipe), so the probe itself is safe to use.
- GPU side (Renut report): textures 159 MB, render targets 14 MB, upload rings 64 MB (host).

### M1. Plan (proposed, not built)
- Compacted guest window: each region a capped slice of one host block; translation by a 16-entry offset table
  on the top address nibble (extends REX_PHYS_HOST_OFFSET); the physical views alias one slice.
- Cold memory: a compressed swap on kubridge (v0.3+, firmware 3.60/3.65 for its memory calls): cold pages are
  compressed to a side store and decommitted; a fault re-commits, decompresses and resumes (the probe's mechanism
  on the Vita). Only pays if cold pages compress well and the fault rate stays low on screen changes
  Compressibility (measured 2026-12-15, the pages cold for 90 s after round 3: 84.9 MB physical + 148.0 MB heap
  = 232 MB raw): **LZ4 -1 → 58 MB (25%)**, zstd -1 → 49 MB; 3,039 pages (12 MB) all zero. So the swap would
  keep ~232 MB of guest memory in ~58 MB, a saving of ~174 MB. Fault rate on screen changes: not measured yet.
- Decision (the user, 2026-12-15: "my vita is modded"): kubridge is a hard requirement; no build without it.
  Its memory calls work on firmware 3.60/3.65 only; the target console's version is to be confirmed there.
  Boot check: weak stub plus a clear on-screen message when kubridge is missing (skill runtime.md §4c).
- Version: **kubridge v0.3.1_hotfix** (bythos14/kubridge, the latest release, checked 2026-12-15). The tag points
  at a4ef20f "Deadlock hotfix"; its kubridge.skprx was re-uploaded 2024-03-05 after that commit, so the download
  has the fix although the release shows 2024-02-29. The one later commit (417ddde, 2026-05-31) only bumps
  the CMake minimum. Has the exception handler API (v0.3), MemProtect/Reserve/Commit/Decommit (v0.2), SWP.
  Install: ur0:tai/kubridge.skprx under *KERNEL in ur0:tai/config.txt, then reboot.
- Textures: the 0.75 pack (O2) in CDRAM; the game's own copies are among the cold physical pages above.

### M2. Guest window design (2026-12-15; replaces the "compacted window" of M1)
- Address space, not RAM, is what the slices cost: kubridge MemReserve takes address space only, MemCommit backs
  pages. So each region gets a reserved slice covering its **measured extent** (M0) with margin, and only touched
  pages are committed; holes (the physical heap allocates top-down over 192-512 MB with 203 MB touched) cost nothing.
  Proposed slices: physical 320 MB (guest 192-512 MB: 0xA0000000-view offsets 0x0C000000-0x1FFFFFFF), v40 heap
  176 MB + a 16 MB window at +768 MB (stacks), xex 64 MB, v00000000 one 16 MB window at +768 MB. Total address
  space ~600 MB; committed RAM ~ hot set (~160 MB on W1) + the compressed swap store.
- Translation: `REX_PHYS_HOST_OFFSET(addr)` becomes `g_rex_window_off[(u32)(addr) >> 28]` on the Vita (a 16-entry
  table in L1; the guest regions are 256 MB-aligned, so one entry per nibble; A0/C0/E0 entries alias the physical
  slice, E0 keeps its +0x1000). In `sdk/resources/templates/codegen/pch_h.inja` it is one more branch of the
  `#if REX_PLATFORM_WIN32 || (REX_PLATFORM_MAC && REX_ARCH_ARM64)` that already routes the D-form accesses
  (REX_LOAD_D_*/REX_STORE_D_*) through the offset; REX_ADDR_D (no offset) is not used on such platforms.
- Runtime: `Memory::TranslateVirtual/TranslatePhysical/HostToGuestVirtual` (xmemory) use the same table; heaps
  get the slice limits as their sizes so the allocators never hand out an address outside a slice; guest
  alloc/free become commit/decommit; the cold-page swap (M1) works per committed 64 KB block.
- Guest addresses must stay exactly what they are today (the same allocator, same order), so nothing the game
  computes from a pointer changes: the window moves host memory, never guest addresses. Gate 4.1 checks it.
- Prototype on Linux first (mmap reserve + mprotect commit, same table), then the Vita (kubridge).
- Phase 1 done (2026-12-15, patches/apply_guest_window.py, CMake option BEJEWELED3_GUEST_WINDOW): every
  physical-view access goes through the 16-entry table; layout still identical (table holds today's offsets).
  Gate 4.1: window build vs reference PASS; window build A/A (two runs) PASS, 5,268,718 draws compared, nothing
  ignored. A first single run had shown g0 (a non-board generator, sub_82A3E778) drawing a different number of
  times; the A/A pair and a second reference compare both pass, so that was run-to-run timing noise, not the window.
- Phase 2 (2026-12-15, patches/apply_guest_window2.py) **done: gate PASS**. Compact c1 and c2 are each identical
  to c0 (the file-view layout of the same build): 5,392,564 and 5,392,338 draws, nothing ignored; reference vs c2
  PASS. The trap found 3 kinds of missed site in 3 short runs: the generated dispatch-table read (REX_LOOKUP_FUNC),
  base[a + b] indexing in hooks (touch, WMV, throw log), and none after that. Design: the table becomes 256 entries (addr >> 24, 16 MB
  granules) and `--guest_window_compact` lays the guest out as on the Vita: one host range of 46 slots of 16 MB
  (736 MB of address space), no file views; the table does all aliasing (A0/C0/E0 -> physical, 90 -> 80).
  Slots: v00 0x00 and 0x30; 0x7F alone (MMIO and writeback, below the physical base); physical 0 and 0x0C-0x1F
  linear from the physical base, with v00 0x30, v40 0x6F-0x70 (stacks) and xex 0x80-0x84 in its unused 16-192 MB;
  v40 0x40-0x4B (192 MB) after it; 3 guard slots. Granules outside the window are reserved in their heaps at start
  (allocators never return them). The rest of a 4.5 GB reservation stays PROT_NONE, so code that still adds
  base + guest without the table faults and is named in the log. View heaps do no host commit/protect (in the
  file-view layout those land on view mappings nothing else uses). Hand-written base + guest sites now use
  rex::memory::GuestPtr (hooks, WMV decoder, stack helpers, CRT heap, Renut's PhysicalOf). Not patched: src/me
  (the native renderer, off).

## Vita build (started 2026-12-15)
- Step 1, patches/apply_vita_arm32.py: `__vita__` is REX_PLATFORM_VITA (+ LINUX, as the Switch) and REX_ARCH_ARM32;
  ARMv7 FPSCR (vmrs/vmsr; RMode 22-23, FZ 24); portable vsl/vslo/vsro; no dynamic libraries; the generated loop
  barrier is a full memory clobber on 32-bit; fiber.h has an AAPCS32 context (r4-r11, sp, lr, d8-d15) for an
  assembly switch like the Switch's (fiber_vita.cpp, to write).
- Result: a generated file (bejeweled3_recomp.63.cpp, 1.1 MB) compiles with VitaSDK GCC 15.2
  (`-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -O2 -ffp-contract=off`) with no error: 43 s, 275 KB of
  Thumb-2 code. Extrapolated over the 144 MB of generated source: ~36 MB of code, ~90 min on one core of this PC
  (~45-50 min at -j2).
- Syntax map of the runtime (363 files, Linux compile flags with the Vita compiler): 249 with errors, from a few
  causes: no `-D_GNU_SOURCE` (strdup, posix_memalign, strtok_r, timegm: 188+136 hits), a missing `<cstdarg>`,
  64-bit Vulkan handles on a 32-bit target, RenderDoc's platform check, plume's RenderWindow, ucontext, signals.
- Step 2, the platform layer (2026-12-15). Route: as the Switch where newlib is the same (static executable, no
  dlopen, no host tools, the Switch's newlib branches of threading_posix.cpp, its compat headers), SDL3 from VitaSDK
  for window / input / audio (the desktop path), files of its own in port/vita/core:
  - patches/apply_vita_cmake.py: REXGLUE_PLATFORM_VITA (toolchain tools/vita/cmake/vita-arm.cmake = VitaSDK's +
    `-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -ffp-contract=off -D_GNU_SOURCE`), static libraries, the
    core file list, VitaSDK's SDL3 and opus, FFmpeg as plain C (vita/ffmpeg/config_vita_arm.h, generated from the
    Linux/aarch64 config: 15 architecture switches off).
  - patches/apply_vita_platform.py: an ARM32 HostThreadContext; threading_posix's newlib branches; xmemory's compact
    window through kubridge (reserve only: heaps commit what the guest allocates); small newlib fixes.
  - patches/apply_vita_app.py: the app's CMake (no X11, one ImGui, no PC-only run-time checks).
  - vita/core: memory_vita (kubridge reserve / commit / decommit / protect, a page table of its own for queries),
    exception_handler_vita (kubridge's handler; an unclaimed fault resumes in a function that logs and aborts),
    fiber_vita (AAPCS32 switch in ARM assembly), threading_vita (SceKernel ids, priorities, cores), seh, dynlib,
    socket stubs, posix_memalign (newlib declares it, VitaSDK's libc.a lacks it).
  - The CMake configure of the whole tree passes for the Vita.
- **Guest addresses on a 32-bit host (found 2026-12-15).** The CRT guest heap (o1heap) keeps its instance and
  fragment headers inside the guest arena, sized by the host pointer: a plain 32-bit build hands the game different
  addresses from the first allocation on. `O1HEAP_LAYOUT64` (Vita only) pads the headers to their 64-bit sizes and
  fixes the instance at its 64-bit footprint (576 bytes, measured). Also fixed: the SDK's O1HEAP_CLZ counted leading
  zeros over 64 bits, off by 32 for a 32-bit size_t. Check, tools/o1heap_layout_test.sh (gcc -m32 on the PC): 100,141
  allocations of a fixed random alloc/free sequence, 64-bit vs 32-bit with the define: **identical offsets**; plain
  32-bit: differs from the first allocation.
- Address space: the compact window needs 736 MB reserved. A Vita process maps main memory in UserMain,
  0x81000000-0xCFFFFFFF (1.25 GB; third-party write-up, bee-san/Rubi_for_vita docs/vita-memory.md), so it should fit;
  not verified on hardware. A failed reserve is reported on screen with the kubridge hint.
- Renderer (next, the largest part): plume needs a GXM back end (the deko3d one, 3,300 lines, is the model). The
  game's shaders come out of XenosRecomp as SM6 HLSL (bindless heaps, buffer addresses, spec constants). Plan for
  GXM: a Cg flavour of shader_common.h (heap index -> one of 16 fragment texture units bound per draw, constants in
  GXM uniform buffers), compiled once on the console by libshacccg (O4).
- Renderer milestone 1 (2026-12-15, written; syntax-checked with the Vita compiler, not run): vita/plume/plume_gxm.*,
  every plume interface. Buffers are CPU memory; the swap chain is two 960x544 framebuffers in CDRAM shown with
  sceDisplaySetFrameBuf; clears of a swap-chain image are applied; draws and copies are only counted (GxmStats).
  Enough for the game to boot and run its logic on the console with the renderer attached, not to show the game.
  - patches/apply_vita_renut.py: Renut's `Backend::Gxm` (the only one with a GPU on the Vita); its "was it created"
    checks answer yes; game and host shaders are placeholders until milestone 2.
  - plume's Vulkan back end is compiled too, as on the Switch without its driver, so Renut's shared code links
    unchanged; it never runs (volk has no loader on the Vita: volkInitialize fails).
- First runtime build (rexruntime + rexgpu-xenos, 532 steps): errors in FFmpeg opt.c (GCC 15 C defaults: flags
  added), filesystem_posix (no *64 forms, no d_type), threading_posix (pthread-embedded's pointer pthread_key_t, no
  pthread_{get,set}name_np, no CPU_SETSIZE), stfs (no timegm: vita_libc_supplement.c has one, checked against glibc
  on 2,000,000 random dates: 0 mismatches), window_sdl (Wayland/X11 surfaces). Also set for the Vita: the host clock
  is the kernel's process time in microseconds; the GPU plugin and opus are linked statically, as on the Switch.

- Full Vita build, pass 2 (WSL `~/bj3vita/out/vita`, `ninja -k 0 -j2`, log `~/vita_b2_ninja.log`; 259 steps,
  generated game files ~45 s each). First failure: `__int128` in the generated `mulhd` (2 sites, recomp.37); 32-bit
  ARM GCC has no 128-bit integers. **patches/apply_vita_mulh.py**: mulhd/mulhdu computed exactly from four 32x32->64
  products when `__SIZEOF_INT128__` is undefined (hosts with __int128 keep the original line, so the reference builds
  do not change); patches the generator and rewrites the lines already generated, so no codegen rerun.
  tests/mulh_test.c vs __int128 (x86-64): 50,000,225 cases incl. edge values, 0 failures.

- Move to another machine (2026-12-15 16:20): everything needed is in `port/handoff/` (start with HANDOFF.md;
  restore.sh rebuilds ~/bj3vita, checked by a test restore that matched the live tree file for file). Local only.

- **New machine (CachyOS, 12 cores; 2026-12-15 evening).** VitaSDK from vdpm (GCC 15.2; kubridge, SDL3, opus, vitaGL,
  libshacccg stubs all present). Builds at `-j10` under nice (the user's OK). restore.sh fixed along the way:
  the game repo's tag `v1.0.2` is deleted in the local clone (sdk/cmake/rex_version.cmake took it for the SDK's
  version: "floor 0.10 behind tag 1.0"); out/default_image.bin + out/renut_shader_dump are made by a codegen run
  (configure needs them; the patched app/generated is restored again after it); the port patches are re-applied after
  fetch_thirdparty.py (it replaces sdk/thirdparty and dropped what they copy or edit there: FFmpeg's
  config_vita_arm.h, the RenderDoc platform check, o1heap's 64-bit layout).
- Full Vita build, pass 3: **links, VPK made** (bejeweled3.vpk 29.6 MB: eboot.bin + LiveArea only, check_vpk 0
  errors). Fixed, each an idempotent patch:
  - patches/apply_vita_shader_cache.py: no XenosRecomp in the Vita build (a host tool; the ExternalProject got the
    Vita compiler) and no game shader in the VPK (O4): banjo_renut_shader_cache_override with an empty cache
    (port/vita/renut/shader_cache_vita.cpp; one zero entry, count 0, a valid empty zstd frame).
  - patches/apply_vita_mulh.py, section 3: FastDivwu in the hand-written native h_824D8FF8 (and its generator
    tools/hand_native_824D8FF8.py) without __int128: `(hi*n + ((lo*n) >> 32)) >> 32`, exact, no overflow.
    tests/fastdivwu_test.c: every d 2..256, edges + random, 558,534,250 cases vs __int128 and n / d: 0 failures.
  - patches/apply_vita_renut32.py: native_window.cpp has a Vita branch (no window; 960x544); the pipeline list
    stores the shader hashes before the key on 32-bit hosts (the pointer fields are 4 bytes). 64-bit code unchanged.
  - patches/apply_vita_link.py + port/vita: pthread last on the link line (CMAKE_*_STANDARD_LIBRARIES), plume links
    the SceGxm/SceDisplay/DMA stubs itself, glslang without PIC (vita-elf-create refuses R_ARM_BASE_PREL), creat and
    roundevenf in vita_libc_supplement.c (newlib lacks both; roundevenf is called by the game code, sub_822FF4E8).
    roundevenf is integer-only (rounding-mode independent); tests/roundevenf_test.c: equal to glibc on all 2^32
    inputs in round-to-nearest, and every 4096th input in the other three modes. memory_vita.cpp's duplicate
    IsWritableExecutableMemoryPreferred removed (memory.cpp has it).
- **First run in Vita3K (v0.2.1 4636, Linux AppImage; 2026-12-15 18:04).** Boots: the guest window maps through
  kubridge ("46 slots of 16 MB at 0x8A700000"), Renut's renderer starts on GXM (milestone 1). Two problems:
  - The instruction-forms self-check: fctid/fctiw round halves away from zero (0.5 -> 1, 2.5 -> 3, -2.5 -> -3): on
    32-bit ARM the helpers fell to simde's portable conversion. **patches/apply_vita_fcti.py**: fctiw by
    `vcvtr.s32.f64` (FPSCR's mode, saturating), fctid by the exact (v +- 2^52) -+ 2^52 in FPSCR's mode, then an exact
    conversion; asm volatile so nothing moves across a mode change. tests/fcti_arm_test.sh (qemu-arm, the blocks
    taken from diet_ops.h itself): all four modes, 7,392,312 cases, 0 failures (a vcvt control fails 606,092).
    The self-check printed 8 of its 12 differences; the rest are seen at the next run.
  - Host heap exhausted at start: XmaDecoder sets up all 320 XMA contexts, each with an FFmpeg decoder (~3 MB: 8 WMA
    Pro stream states), a frame and a 128 KB packet buffer; the 96 MB heap ended at context 29, then a write to 0.
    **patches/apply_vita_xma_lazy.py**: on the Vita, the FFmpeg state is made at a context's first FFmpeg decode
    (PrepareDecoder already remade the context there: Setup's was never used). Same samples; other platforms keep
    the original code.
- **Second run (18:28).** XMA fixed (no allocation errors); fctid/fctiw now pass. Left:
  - Self-check 3 of 248: SingleToDoublePure of a NaN gave the default NaN (payload lost): FPSCR.DN was on.
    **patches/apply_vita_fpscr_dn.py**: DN cleared with the exception enables for every guest thread (fpscr.h), and
    for the main thread at start in vita_runtime.c (which logs the FPSCR it found, "FPSCR at start").
  - Fatal "Failed to create kernel dispatch thread": SCE_KERNEL_ERROR_NO_FREE_PHYSICAL_PAGE at the third thread.
    Each guest thread had a 16 MB host stack, other host threads 4 MB, all committed memory. Measured with
    -fstack-usage (bejeweled3_recomp.42.cpp, 268 functions): host frames median 30 B, p99 400 B, max 1,248 B;
    against the same function's guest frame (211 pairs) median 0.31x, p90 0.67x, p99 1.21x, worst 5.6x.
    **patches/apply_vita_stacks.py**: on the Vita a guest thread's host stack is max(1 MB, 2 x guest stack + 256 KB),
    other host threads 1 MB. To check on hardware later: a stack high-water probe (painting) per thread.
- **Vita3K cannot run the guest window (found 2026-12-15).** Its kubridge `kuKernelMemReserve`
  (vita3k/modules/kubridge/kubridge.cpp: "Memory is already committed at Reserve time") lists the reservation
  with `list_block`, which charges its whole size to the game's physical part: after the 736 MB reserve every
  allocation charged there fails (thread stacks: NO_FREE_PHYSICAL_PAGE). A real Vita charges pages at commit.
  Testing moved to the console (fixing Vita3K locally, charge at commit, is possible: source in ~/vita3k_src).
- **First run on the console (2026-12-15 19:11; VitaShell USB transfer, verified by direct read-back).** Boots
  much further than Vita3K: self-check 248/248, kubridge reserves the guest window (0x8A400000), the game files
  mount, the guest main thread runs. Then C2-12828-1 and a hung console. Log + psp2dmp in ~/bj3_runs/vita_hw_1.
  The eboot was loaded 0x61000 above its link address (found from the log's repeated fault: the only udf with a
  call 0x33 bytes before it at that offset is kill()'s, after sceKernelGetProcessId).
  - The fault: alignment (DFSR 0x1) in sub_825F81E0, `vld1.64 {d16-d17}, [r3 :64]`: lvsl's aligned load from
    VectorShiftTableL, a uint8_t array aligned to 1. **patches/apply_vita_align.py**: VectorShiftTableL/R
    alignas(16) (same bytes). The other aligned loads of the generated code are of the context, VRegister locals
    (alignas 16) or guest memory (lvx masks the address to 16).
  - The hang: RexVitaFatalFault called std::abort(); VitaSDK's abort -> raise -> kill ends in a udf, which the
    handler sent back to RexVitaFatalFault, ~7,900 times down the stack. Now it logs once and calls
    sceKernelExitProcess; a fault while it runs exits at once (port/vita/core/exception_handler_vita.cpp). The
    message also gives RexVitaFatalFault's load address, so the load offset is read off the log.
- **Second console run (19:37, ~80 s; ~/bj3_runs/vita_hw_2).** No crash: the game boots, creates its D3D device and
  render thread, loads main.rsb, plays audio (~80% of SDL frames with data), reaches the intro movie; the generated-
  code self-checks report 0 differences. Black screen (milestone 1). Found:
  - Host heap exhausted: "range cache: out of memory" at 2 MB, then FFmpeg's WMV3 decoder for the 1280x720 intro
    cannot get frame buffers (get_buffer -12): the movie shows nothing. To measure: the new [mem] line (below).
  - Rendering at 1280x720: bejeweled3_render_height_handheld = 540 in the Vita defaults (960x540 = 0.75, the
    nearest multiple of 180 to the 544 screen; rules 1.5a). The defaults file is now copied by apply_vita_cmake.py.
  - Quitting to the LiveArea froze the console (no log line after the quit, no dump). kubridge clears its
    exception handlers at process exit (DestroyProcess), but a reservation's committed pages are a linked list
    that each commit walks and splits with interrupts off; the 4 KB commits made it long, and the system frees it
    the same way at exit. Hypothesis, not proven. memory_vita.cpp now backs reservations in 64 KB chunks (a
    chunk committed whole at its first page, decommitted with its last; the guest's 4 KB view unchanged, a
    recommitted page zeroed), and logs every 512 kubridge calls: call counts, guest commit logical vs physical,
    newlib heap in use.
- **Third console run (19:46):** still froze at the quit; no [mem] line, so fewer than 512 kubridge calls: the long
  page list was not it. Renderer reports 853x480 (0.667x) for the 540 setting: to look at.
- **kubridge exit tests (port/tests/kubridge_exit_test, a separate small app; logs in ~/bj3_runs/kubridge_exit_*):**
  1. kuKernelMemReserve 736 MB only: closes cleanly. 2. reserve + kuKernelMemCommit of 64 x 64 KB: **the shell hangs
  at the close** (kernel alive). 3. kuKernelRegisterExceptionHandler only: clean. 4. reserve + commit + decommit +
  free in the app: **hangs in the app**, before the free returns. 6. reserve (no fixed address) to find free
  address space, free it, then 64 ordinary 64 KB blocks at fixed addresses there (kuKernelAllocMemBlock HAS_VBASE +
  HAS_PID): clean. 7. placeholders (fixed-address kuKernelMemReserve around each block): **kernel panic** (the
  console restarted). 8. first version, blocks at guessed top-of-address-space addresses: kernel panic. 8. final:
  free span found with no-fixed-address reserves only (1120 MB at 0x89200000), then 1,980 blocks of 64 KB at its
  top in 610 ms until the test app's physical memory ran out (NO_FREE_PHYSICAL_PAGE, a clean error).
  Lessons: commit in a kubridge reservation is unusable with the stock plugin (the user: the port must run on any
  Vita, kubridge is not to be modified); fixed-address kernel calls outside a range known free panic; log lines must
  be synced to the card (sceIoSyncByFd + sceIoSync) or a panic loses them.
- **memory_vita.cpp rewritten (no kuKernelMemCommit):** the free span is probed once with no-fixed-address reserves
  (freed at once); the guest window sits at its top (lowest-first allocations stay below); a commit allocates an
  ordinary zeroed USER_RW block per 64 KB chunk at its fixed address; a chunk's block is freed with its last page;
  protection is recorded for the guest (QueryProtect) but not enforced by the MMU. [mem] log line every 512 block
  calls (blocks, logical vs physical, newlib heap).
- **Fourth console run (20:24; ~/bj3_runs/vita_hw_4):** the new memory works (span 1116 MB at 0x8A400000, window
  at 0xA2000000, 2,047 blocks, 125 MB logical / 127 MB physical) and the game **quit by itself without freezing**
  (the fault handler's clean exit). The quit: a translation fault in sub_82450C38 reading host 0xC4E90050 = slot 34
  = guest 0x40E90050 (v40 heap), never committed. The PC makes every non-guard slot of the compact window read-write
  at start, so such reads give zeros; under kubridge's reservation (runs 2-3) the kernel most likely paged them in
  by itself. **patches/apply_vita_touch.py + memory_vita.cpp RexVitaCommitOnTouch**: an unclaimed data abort in the
  window (minus the MMIO slot 1 and guard slots 11-13) allocates that 64 KB chunk, zeroed, and retries; counted in
  the [mem] line ("touch commits", first address). Also: the eboot's load offset varies per run (0x61000, 0x5c000).
  - Newlib heap: 79 MB in use right after the window was set up, 93 of 95 MB before the D3D device. Every host
    allocation of 1 MB or more is now recorded with its caller (vita_runtime.c, --wrap=malloc/calloc/realloc/
    memalign) and printed with the [mem] lines.

## Workloads (what timings are measured on)
- W1 calm: tools/random_play_script.py on Classic. Random swaps; mostly "Illegal Move", few matches, almost no
  special gems. Good for gates and memory, too light for performance claims.
- W2 effects storm (needed, rules §1.5b): many special gems detonating, cascades, level-up transitions. Needs a
  player that reads the board (board location in guest memory not found yet; the game's own classes have no RTTI)
  or a late-game save. Frame-time budgets are set on W2.
- Decision (the user, 2026-12-15): no W2 bot now (too slow to build and test). Optimize on W1; the user tests
  busy boards on the Vita once the port runs there, and W2 findings come from those tests.

## Candidates

### O3. Intro movie through the Vita's H.264 decoder (planned)
- The game's only video is intro.wmv: WMV3 1280x720, 30 fps, 8.0 s, WMA 2 audio (3.4 MB). The animated menu and
  board backgrounds are not video: they are sprite and particle layers drawn every frame (cost: fill rate).
- The Switch port decodes WMV3 with FFmpeg on the CPU or plays an H.265 copy on NVDEC
  (app/src/bejeweled3_wmv_ffmpeg.cpp). Vita: an H.264 copy at 960x544 made on the user's machine at install,
  decoded by sceAvcdec (hardware); WMV3 on the Cortex-A9 stays as the fallback when there is no copy.


### M3. Function table stride on the 32-bit host (planned)
- The dispatch table (guest code address -> host function, after the image in the xex region) is indexed
  `(addr - code_base) * 2` bytes: 8 bytes per 4-byte guest instruction, sized for 64-bit host pointers. It is
  (0x80D0A4 + 0x10000) * 2 = 16.6 MB, written for every function at start, so nearly all of it is resident.
- On the Vita a pointer is 4 bytes: stride 1 halves it to 8.3 MB. It must change in the macro (REX_LOOKUP_FUNC, the
  `_indirect_call.inja` template) and in Memory::CreateFunctionTable/SetFunction together. Guest addresses do not
  move: the table is the last allocation of its heap, so a smaller one shifts nothing after it (to be checked with
  the gate).
- Phase 2 found that the generated code read this table without the window table (the first trap of the compact
  layout, sub_822ECFB8); fixed in apply_guest_window2.py.

### O4. Game shaders compiled once, never at play time (planned; the user asked, 2026-12-15)
- Bejeweled 3 uses 88-89 game shaders (about 70 vertex, 18 pixel; docs/bejeweled3-notes.md), plus Renut's own host
  shaders. The Switch port ships them as GLSL and compiles variants on the console, cached on the SD card.
- The Vita has no GLSL compiler, only Sony's runtime Cg compiler, libshacccg.suprx. vitaGL users already put it in
  ur0:data, and vitaShaRK (LGPL-3.0) wraps it. A shader compiled once to a GXP binary never needs compiling again:
  GXP is the GPU's final format, loaded with sceGxmShaderPatcherRegisterProgram.
- Plan: translate the shaders on the PC (XenosRecomp SPIR-V -> SPIRV-Cross -> Cg-friendly source, as the Switch
  tools do for GLSL). On the first boot, compile all of them at once on the Vita behind a "preparing shaders" screen
  with a progress bar, and write the GXP binaries to ux0:data/<app>/shaders.bin. Every later start only loads that
  file; a shader that turns up in play but is missing from the file is compiled once and appended (as the Switch
  DKSH cache does).
- Renut's own host shaders (present, overlay, resolves) are the port's code, not game data. They can be compiled
  ahead of time and shipped in the VPK as GXP.
- The game shaders' GXP is derived from the game's files, so it never goes in the VPK or the repo; it is built on the
  user's side (first boot on the Vita, or later a PC tool run on the user's own files).
- Pipeline state: GXM bakes blend and vertex format into the shader patcher's programs, so each used combination is
  created once at load (patcher cache), not per draw.
- Open question, to measure: whether the large translated vertex shaders (median 35 KB of GLSL on the Switch) fit
  Cg's and the USSE's limits, especially the integer and bit operations of vertex fetch. A fallback is simpler
  hand-written shaders for the few that fail; they must draw the same pixels (rules §1.5).

### O1. `fmadds` family as double multiply-add (planned)
- When the three operands are exactly representable as float (they are, after `lfs` and single-precision
  arithmetic), the double product is exact (24 + 24 bits < 53), so `fma(a, b, c) == a * b + c` in double,
  bit for bit. The single forms then need no software FMA.
- Must keep: `-ffp-contract=off` (the compiler must not re-fuse or reorder), and a guard or proof that the
  operands are float-representable.
- Switch: to be added in the codegen template. Gates: 4.1 lockstep, 4.2 verify on the float paths.
- Superseded in practice by the fast path of `vita/rex_fma.c` (F1), which applies the same identity per call.

### O2. Vita texture pack at 0.75 (planned; rules §1.5a)
- Measured (Linux reference, Renut memory report, 2026-12-15, board in play): GPU textures 82 = 159 MB (7 of them
  resolve targets, 17 MB), render targets 14 MB, host upload rings 64 MB.
- Mechanism already in the code: the HD-atlas pack (`app/src/me/bejeweled3_hd_pack.*`). Renut fingerprints every
  uploaded texture (XXH3-64 of the guest bytes); a pack entry with that key replaces the image, same layout at
  another scale (the game's texture coordinates are fractions, so nothing else changes). The Switch used it for
  1.5x art; the Vita uses it for 0.75x.
- Plan: a builder run on the user's machine (their own game files; the pack is never shipped) dumps each texture
  once, downscales to 0.75 per axis (fonts/UI text excluded: full size), regenerates mipmaps, re-encodes BC1/BC3
  only for scaled images. Expected: textures ~159 → ~90 MB, placed in CDRAM (outside the 365 MB main budget).
- Not covered: the game's own copy of each texture in guest physical memory (unified memory on the 360). Sized by
  the extent run (tools/measure_extent.sh) before deciding anything about it.
- Gates: 4.3 image comparison against the 720p reference downsampled to 960x544; 4.1 lockstep (must be untouched).
- **Fifth/sixth console runs (20:35, 20:44):** heap fix works (newlib heap 37 MB in use, was 93). patches/
  apply_vita_heap.py: Renut upload rings 4 MB chunks (were 2 x 32 MB at start), draw stream cache 4 MB (was 64 MB),
  Vita only. memory_vita.cpp: kNoAccess commits back nothing (AddVirtualMappedRange's MMIO ranges must keep
  faulting into the MMIO handler; Protect backs pages that become accessible). Still open: sub_82450C38 (the
  main.rsb resource-index parser) touches 50+ MB of never-committed v40 heap until NO_FREE_PHYSICAL_PAGE (clean
  exit). Also odd: 95 MB physical for 51 MB logical at boot (before any touch).
- **PC reproduction (in progress, 2026-12-15 ~20:50):** Linux reference built on CachyOS (out/linux/bejeweled3,
  10 min at -j10). patches/apply_linux_lazy_window.py adds --guest_window_compact_lazy (Linux): window PROT_NONE
  like the Vita; the first 40 touches of uncommitted guest memory are logged with guest address, page-table state
  and a backtrace. NEXT: rebuild out/linux (was running), run tools/run_linux_ref.sh with
  RUN_ARGS="--guest_window_compact=true --guest_window_compact_lazy=true", read the [lazy] lines.
  **Caution:** a Linux build re-runs codegen and rewrites app/generated/default/bejeweled3_pch.h, dropping
  apply_vita_arm32.py's 32-bit loop-barrier edit: re-run the patch scripts before any Vita build.
- **PC reproduction result (2026-12-15 ~21:40): the guest memory is fine; the file read is not.** out/linux has
  BEJEWELED3_GUEST_WINDOW=OFF, so --guest_window_compact did nothing there (log: physical base 0x200000000). New
  build dir out/linux_win (same options + -DBEJEWELED3_GUEST_WINDOW=ON, 568 s at -j10); run with
  `BJ3_BUILD=out/linux_win bash tools/run_linux_ref.sh <name> ...` (run_linux_ref.sh takes BJ3_BUILD now). Compact +
  lazy for 60 s: **0 [lazy] touches**, i.e. on the PC the same code never uses uncommitted guest memory.
  patches/apply_io_diag.py: --io_diag_crc logs every NtReadFile (count, status, CRC). PC main.rsb reads: 1) 2048 at 0
  into 7010EC90 (stack), CRC E70B757B; 2) **1,591,296 at 2048 into 40840830** (the index, v40 heap), CRC BFFF791A;
  then 256 KB pieces from ~54 MB on. The Vita log shows only read 1 (SLOW 25 ms) and no 1.5 MB read, which would
  take far more than 8 ms: it failed at once. Cause (as on the Switch, peggle1-nx): the buffer spans ~25 separate
  64 KB kernel blocks (memory_vita.cpp), which sceIoPread refuses; the parser then walks garbage. Fix:
  patches/apply_vita_io_bounce.py, filesystem_posix.cpp's Switch bounce path also on the Vita, 256 KB pieces. Vita
  defaults toml has io_diag_crc = true for the next hardware run (remove when main.rsb loads). Both scripts are in
  restore.sh.

## Black spinning gem on PC (2026-12-15 ~23:10): a shader-cache gap, not the textures
The selected gem drew black while it spins (about 3 s after a select), with the original main.rsb too; the native
reference renderer drew it right. Renut logged five pixel shaders "not in the shader cache" (captured to
out/linux_win/shader_capture/); rebuilding out/linux_win added them and the gem spins green. Test:
scratchpad gemvid.sh (deterministic board, @200:A, video from game frame 1430). The Vita build has its own capture
directory and a stub shader_cache_vita.cpp (GXM milestone 1): milestone 2 must include these shaders
(ps_0016b8b92184156a, 29a5a8f1e6920e31, 81d63d679ddb1ae5, d00dc43e1bf985f4, f1def37b2b26d2c5, 50b6aaf52ff04bd1,
54330f238ec64b5f, dfe747b765178872).

## O2b: main.rsb repacked for the Vita (tools/rsb_vita_repack.py)
All 699 textures ship 32-bit ARGB (596.9 MB unpacked). DXT5 (Xenos: 8in16, 32-block pitch, textures laid out in
index order 4 KB-aligned, every index including ones with no file entry) takes the file from 194.5 to 100.7 MB and PC
guest physical memory from 207 to 89 MB. Rule: DXT5 where its error at 0.75 view scale stays under the limit, else
32-bit. 4444 was tried and dropped: the user found 16-bit gradients bad. Output is derived game data:
~/bj3vita/assets/game_root_vita only, never the repo or VPK.

## Console run 9 + PC touch trace (2026-12-15 ~23:30-00:30)
- Run 9 (lazy commit in memory_vita.cpp + DXT5 main.rsb): first-touch commits work (3,071 of them); the intro movie
  plays (sound, slow: WMV 1280x720 at ~11 fps on the A9); out of physical memory again at 191 MB guest (306 MB
  committed), 0x80024302 NO_FREE_PHYSICAL_PAGE.
- PC first-touch trace (apply_linux_touch_trace.py, 4 KB pages, Vita data, to the board): 273 MB touched =
  v40 heap 147.5, physical 89.4, xex 32.2 (function table 16 + image 16), stacks 3.4, v00 0.4. 64 KB vs 4 KB
  granularity makes no difference (pages are really written).
- Fixed on the way (exact, Vita default): NtAllocateVirtualMemory's memset of fresh commits (131 MB of first
  touches; apply_commit_zero_skip.py) and zero memsets over untouched chunks (apply_zero_skip_memset.py). The game's
  heap then still writes 143 MB itself: block headers and data of real allocations (heap sub_822EF0C8 / sub_822ED5F0;
  the largest first-toucher, sub_82426A58 = new T[n] with sizeof 100, made 11,635 small arrays = 12 MB requested:
  the heap grows through load and keeps what is freed). Earlier probe: 149 MB of the heap cold after 90 s.
- Next: free-interior discard in the game's heap and/or the compressed cold-page swap (M1), see the chat plan.

## Why the game heap is 135 MB (2026-12-16, heap walk of a PC dump at the board, scratchpad heapwalk.py)
- The v40 heap is an NT-style RtlHeap (signature EEFFEEFF at 0x40000000, segments 1-64 MB at heap+0x60, 16-byte
  blocks with a 16-byte header). At the board: 135.2 MB in use, 0.06 MB free: no leak and no freed memory kept.
- 66% of the bytes in use are zero; 86.5 MB are blocks identical to another block; zlib -1 of all of it: 20 MB.
- ~93 MB are expanded PopAnim frames: per animation a frames array (36-byte entries, ~1800 frames for 60 s at
  30 fps) whose every entry owns its own copy of the object states (100-byte records, new T[n] in sub_82426A58),
  copied whole for every frame even when nothing moved: 126.5 MB of records, 26.8 MB distinct.
- Which: Quest column relics (IMAGE_ANIMS_COLUMN1/COLUMN2, ~40 MB), Diamond Mine UI (~21 MB), quest fanfare rockets
  (~10 MB), the help-screen animations (poker, ice storm, lightning, butterflies, diamond mine: ~10 MB), and more.
  None are used on the Classic board; all loaded at start.
- Options: (1) share identical consecutive frame arrays in the PAM loader (126.5 -> ~27 MB, deterministic, needs the
  free path made safe); (2) compressed cold-memory swap (all of it compresses ~6.5x); (3) load the Quest/help
  animations only when their mode is entered.

## PopAnim frame sharing + pointer-size function table (2026-12-16 ~05:00)
- apply_pam_share.py (src_overlay/bejeweled3_pam_share.cpp; cvar bejeweled3_pam_share, default on). LoadSpriteDef is
  sub_82433808 (this r3, buffer r4, sprite def r5); sprite def +4/+8 = frames begin/end, 36-byte frames, the frame's
  vector<PAObjectPos> (100-byte records) at +0 (begin, end, capacity end, allocator). Its frame loop resizes frame
  k's vector with sub_82429B08 (only caller) after frame k-1 is complete: there frame k-1 is compared (key + memcmp)
  with the arrays kept so far; a duplicate points at the kept array and its own is freed at once (the next frame
  reuses it). free (sub_825DD1B0, under delete and the vector destructor) drops a reference of a kept array and
  frees it with the last one. All three by -Wl,--wrap (free is a localized native; the other two are called as
  __imp__ from other objects).
- PC board run: 727 sprite defs, 66.3K frames shared, 83.1 MB freed, 15.4 MB kept (26.3K arrays).
  bejeweled3_pam_share_verify_s=10: every kept array rehashed every 10 s for 75 s, 0 changed (they are only read).
  Same board as without (video: same state; two runs without differ by capture timing anyway, 899 of 900 frames).
- Touch trace (trace5, same route as trace4): total 273 -> 185.8 MB; v40 heap 147.5 -> 60.0 MB. Left: phys 89.9
  (34 MB file reads into guest memory, 32 MB n_825FA9B0 copies: the guest's own texture data), xex 32.2.
- apply_functable_ptrsize.py: the indirect-call table has an 8-byte slot per guest instruction; on the 32-bit Vita
  a slot is sizeof(void*) = 4: 16 -> 8 MB there, 64-bit hosts unchanged (template, generated pch, xmemory.cpp,
  function_dispatcher.cpp). Expected Vita total ~178 MB against the ~191 MB that ran out in run 9.
- Console run 10 (05:15, VPK with frame sharing + pointer-size table + zero skips): no out-of-memory, no exit. Same
  pam_share numbers as the PC (727 defs, 83.1 MB freed). The game runs at 53-58 game frames/s (~13K game draws per
  10 s, self-checks 0 differences), intro movie audio faster. Screen black: GXM milestone 1 draws nothing (0 draws).
  Memory is no longer the blocker; next is renderer milestone 2 (O4). Log: ~/bj3_runs/run10/.

## Renderer milestone 2: scoping (2026-12-16 ~06:00)
- HLSL of the game shaders dumped with Renut's XenosRecomp (XENOS_RECOMP_HLSL_DUMP; out/vita_shaders/hlsl, build
  tree only): 79 from out/renut_shader_dump (66 vertex, 13 pixel; the 9 later captures are in shader_capture).
- **64 of the 66 vertex shaders are memexport passes** (2-17 memExport each): image processing (inTiles, outImage,
  cDim, cBicubic, cYUV; 18 with 3D texture fetches): the game builds its images (and likely the movie's YUV->RGB)
  with vertex shaders that write memory. GXM shaders cannot write memory, so on the Vita these must run on the
  CPU: compile their bodies natively (an HLSL vector library such as hlsl++ for float4 swizzles), with texture
  fetches from the guest textures. The SDK's ShaderInterpreter (xenia) has no texture fetch: not usable.
- What draws is 2 vertex shaders + 13 pixel shaders: those go to GXM (Cg from the HLSL with a GXM shader_common,
  vertex data decoded on the CPU from the vfetch ranges: big-endian, GXM cannot swap).
- Testing on Vita3K again: ~/vita3k_src patched locally (kubridge: kuKernelAllocMemBlock, NID 0x2EF7C290 from
  libkubridge_stub.a; a fault on an address with no memory inside the probed span commits a zeroed 64 KB block
  there, since Vita3K's aborts come after the access; MemState::unmapped_fault_hook in mem.cpp). The port itself is
  unchanged (stock kubridge on the console).
- Vita3K run (local build ~/vita3k_src/build/linux-ninja-clang/bin/Release/Vita3K -r BJWL00003, 05:32): same as
  console run 10: 60 game frames/s, self-checks 0 differences, audio without gaps, 0 draws (black). The touch
  commit also had to go into dynarmic's memory callbacks (cpu/src/dynarmic_cpu.cpp invalid_access). Careful: the
  Vita3K game_root must hold real files (rsync -aL; game_root_vita is a farm of relative links).
- **Draw census (PC, BJ3_DRAW_CENSUS=1, a TEMP env-gated log in render/draw.cpp DrawStateLocked, not in a patch):**
  to the board the game draws with 2 vertex shaders and 7 pixel shaders, **no memexport draw at all**:
  VS fa0eb75625c7d4fd (position x WorldViewProj, colour, texcoord) with PS 43f86694 (texture x colour; ~2,200 draws
  and ~260K vertices a second), 201a6ae5 (colour), d00dc43e (4-tap blur), f1def37b (desaturate), 29a5a8f1 (sun
  light), 81d63d67 (2-tap blend); VS 9d7d9f03 (position as is) with PS 24718044 (movie YUV -> RGB). All short and
  Cg-shaped. The 64 memexport vertex shaders are not used on this route (scoping above was too pessimistic):
  milestone 2 = these 9 shaders in Cg + GXM draws; memexport only if another mode turns out to need it.
- Cg compiler: libshacccg.suprx (ur0:data on the console). Not in Vita3K's ur0 yet: copy the user's own for local
  testing only (Sony module: never in the repo or the VPK).

### Milestone 2 design (2026-12-16)
- **Shaders, PC side** (tools/vita_cg.py, new): XenosRecomp HLSL (RENUT_RECOMP, the D3D/SPIR-V common header as now)
  -> Cg for the sce_vp_psp2 / sce_fp_psp2 profiles. The body is kept (Cg has float4 swizzles, dot, saturate, frac,
  floor); literal vectors asfloat(uint4(...)) become float literals at translation time; helpers get Cg versions:
  - textures: one `uniform sampler2D tN : TEXUNITn` per sampler the shader names (s0, Tex0, YSampler...); a JSON
    sidecar records, per unit, the SharedConstants offset of its texture and sampler descriptor index, so the back
    end binds the right texture of the heap to the unit at each draw;
  - constants: the vertex and pixel float constants (256 float4 each, Renut's sets 5 and 6) as GXM uniform
    buffers (BUFFER[0]); what the shaders read of SharedConstants (alpha test func and reference, screen-space
    flag, screen scale and offset, viewport size) as a small float uniform block the back end fills from the
    draw's SharedConstants bytes (no bit casts in Cg needed);
  - alphaTest as now (discard); banjoBlendSkip / banjoTrim are identity off SPIR-V (as on D3D12).
- **Shaders, console side**: on first start the Cg of the user's shaders (built from their files) is compiled by
  libshacccg into GXP, cached in ux0:data/bejeweled3/shaders.bin; later starts only load it.
- **Back end** (plume_gxm): sceGxm context + shader patcher; programs keyed by (VS, PS, vertex format, blend);
  vertex streams from the draw's vertex buffers (Renut converts them to host order already for Vulkan: check);
  uniform buffers from the bound dynamic UBO ranges; textures: Renut's texture uploads land as GXM textures
  (DXT5 = UBC3 natively; anything Renut converts with compute shaders must be done on the CPU, GXM has no compute);
  render targets: GXM colour surfaces (the game draws to a few: 4 render targets, 7 resolve targets on PC).

### libshacccg in Vita3K: solved (2026-12-16)
The "fatal internal error" on every compile was our bug, not Vita3K's. vitaShaRK's `shark_compile_shader*`
reads `*size` as the **source length** (`shark_input.size = *size`) and only then overwrites it with the GXP
size. shark_test passed `size = 0`, so the compiler got an empty file. With `size = strlen(src)`, all four
test shaders compile in Vita3K (local build, stock kubridge path unaffected): trivial VS/FS, the
game-style VS (uniform buffer `BUFFER[0]`, 4x4 transform, screen-space fixup) and the FS
(tex2D x colour, alpha-test func/ref, discard). Notes for the Cg translator:
- vitaShaRK sets `useFx = 1` (CgFX), so `pass`, `technique`, `sampler_state`, `compile` etc. are
  keywords. Rename HLSL identifiers that collide.
- `shark_init_simple` does not call SceShaccCgExt (no taihen hooks), which suits Vita3K.

## Renderer milestone 2 working; audio, memory and test tooling (2026-12-16, 07:00-11:00, Vita3K)
Everything below was measured in the local Vita3K (`--frontend sdl`), same save and `bejeweled3_test_seed = 12345`.

**Renderer (plume_gxm.cpp, apply_vita_gxm_draw.py, vita_cg.py).** Title, menus, board, effects and hyperspace draw
correctly at 960x540 (render scale code 6 = 3/4 on the Vita), 60 fps in Vita3K, ~50 draws a frame in play.
- Texture indices carry Renut's render-scale code in bits 26+: masked (`& ((1 << 26) - 1)`). Unmasked, every scaled
  resolve texture was "outside the heap" and skipped: the grey screen during gem effects.
- XenosRecomp's `FLT_MIN` is the lowest float (`asfloat(0xff7fffff)`), not C's: `clamp(log2(x), FLT_MIN, FLT_MAX)`
  with C's value made the hyperspace gems white.
- New textures start zeroed (a texture sampled before its data arrives showed old memory: grey DXT blocks on the
  loading screen).

**Audio (apply_vita_audio.py): the glitchy, slow-motion sound, on the console too.** SDL3's Vita backend keeps the
6-channel spec it is asked for but opens a stereo `sceAudioOut` port, which reads each 6-channel buffer as 2-channel:
channel pairs shuffled, two thirds of every buffer dropped, the rest stretched. The driver folds to stereo itself on
the Vita, and the backend clamps to 2 channels. The game's own mix was checked clean (dump of 10 s through
`audio_dump_output_s`, now written to `ux0:data/bejeweled3/`: 0 dropouts, 0 clicks, no seams at the 256-sample
frame boundaries; the driver counted 0 frames of silence in 10 s).

**Host heap (80 MB): the game ran out after a few levels (std::bad_alloc).** The allocation recorder in
vita_runtime.c now keeps live allocations of 64 KB+ with their callers (malloc, calloc, realloc, memalign,
posix_memalign, free, operator new/new[] wrapped) and the [gxm] stats line prints heap use and the top callers.
| Owner | Before | After |
|---|---|---|
| Exact-range read cache (`masseffect_io_ranges_mb`, 64 MB on PC) | 20.8 MB, growing every level | off (Vita defaults) |
| ImGui menu font atlas (4 sizes, 2x oversampling, 3 copies) | 9.5 + 4 MB | 720-line sizes only, 1x |
| FFmpeg XMA decoders (8 streams x 8 channels + 2 MB sample buffer each) | ~5.7 MB per context | ~0.3 MB (1 stream, 2 ch); freed on release |
| Renut draw-capture pool (vertex storage kept, 2048 free) | 10.9 MB after effects | >16 KB storage returned, 256 free |
Heap at the first stats line: 56 MB before, 26 MB after; a 10-minute bot session peaked at 50 MB in use.

**Builds.** The three patch scripts run by every build rewrote unchanged files, so each build reconfigured CMake and
recompiled FFmpeg and the SDK (~5 min). They now write only when the content changes.

**Test tooling.** `bejeweled3_input_live_file` (apply_live_input.py, off by default): a polled file of presses, for a
bot (scratchpad bot.py + board.py) that reads the board from Vita3K screenshots and plays real moves. In one
10-minute session it reached level 3, hyperspace, star gems, hypercubes, a game over and a new game.

## Sharper picture and front touch (2026-12-16, 11:00-12:00, Vita3K)

**Present 1:1 (apply_vita_present.py).** The 960x540 frame was stretched to 960x544 by a bilinear present, which
blurred every pixel row by a 0.7% resample. When the source fits the screen within 16 px on each axis it is now
drawn 1:1, centred (2-line bars at the top and bottom). Trace: present viewport (0, 2, 960, 540), scale 1.0.

**Front touch (apply_vita_touch_input.py).** `bejeweled3_touch.cpp` (the touch controls: tap UI, tap or swipe gems)
polls the front panel once a frame with `sceTouchPeek`, as it polls the Switch's. Panel 1920x1088 -> the 960x540
frame at y = 2. The window's mouse forwarding is off on the Vita (SDL can turn the same touches into mouse events).
Tested in Vita3K with real clicks (ydotool, mouse -> front panel): a tap selects a gem, a tap on its neighbour swaps
it (score 3,645 -> 4,095), touch coordinates land on the right gem (game x = screen x - 160). Synthetic drags
could not be checked: Vita3K kept the press position while a ydotool button was held, so swipes need the console.
