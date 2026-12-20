#!/usr/bin/env python3
"""Vita (2026-12-17, port/OPTIMIZATIONS.md "C6"): at most N logic updates between two drawn frames.

PopCap's SexyAppBase main loop (sub_8254F088, a localized native) adds the real time that passed to a pending-update
accumulator (app +1272) and, while the game is behind, runs logic updates without drawing until
++non_draw_count (app +1248) reaches ceil(limit (app +1324, int) x update multiplier (app +1328, double)); only
then does it draw. The game's limit lets about 10 updates run between draws. On the console (stock clocks) a level
that is a little too heavy fell into that catch-up: every drawn frame then cost ~10 updates, about a second, which
kept the game behind (1 fps in play at 333 MHz; 20 fps in the same level at 500 MHz, back to 1.7 at 333).

bejeweled3_max_updates_per_draw = N (default 2) sets the limit to N + 1, so at most N updates run per drawn frame
(2 is the Xbox 360's own rhythm: a frame every second vblank, two 1/60 s updates each). No update is skipped
(OPTIMIZATION_RULES 1.3: when the Vita is too slow the game runs slower; it never drops updates): the accumulator
keeps what is owed and the game draws more often while it works it off. 0 = the game's own limit.

The field is written from a hook on sub_8254EFD0 (the update step the loop calls with the same object; the loop and
its caller are native copies, which cannot take a second hook). The original values are logged once.
The loop and its caller call the update step directly (__imp__sub_8254EFD0, which skips the hook: hw13 ran with no
cap and no "[updates]" line), so those call sites (generated/default and the generated/hot natives) are pointed at
sub_8254EFD0, the hooked entry. Idempotent.
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
p = root / 'app/src/bejeweled3_frame_hooks.cpp'
s = p.read_text()
MARK = '// bejeweled3-vita (apply_vita_update_cap.py)'

# The direct calls skip the hook: send them through the hooked entry.
CALL = '__imp__sub_8254EFD0(ctx, base);'
calls = 0
for g in sorted(list((root / 'app/generated/default').glob('bejeweled3_recomp.*.cpp')) +
                list((root / 'app/generated/hot').glob('*.h'))):
    t = g.read_text()
    if CALL in t:
        calls += t.count(CALL)
        t = t.replace(CALL, 'sub_8254EFD0(ctx, base); /* apply_vita_update_cap.py: through the hook */')
    if 'sub_8254EFD0(ctx, base); /* apply_vita_update_cap.py' in t and 'REX_EXTERN(sub_8254EFD0);' not in t \
            and 'REX_EXTERN(__imp__sub_8254EFD0);' in t:
        # The hot copies declare only what they call (the hooked entry is a different symbol).
        t = t.replace('REX_EXTERN(__imp__sub_8254EFD0);', 'REX_EXTERN(__imp__sub_8254EFD0);\nREX_EXTERN(sub_8254EFD0);', 1)
    g.write_text(t) if t != g.read_text() else None
print('update-step calls sent through the hook:', calls)

if MARK in s:
    print('already patched', p.relative_to(root))
    sys.exit(0)
s += '''
''' + MARK + ''': at most N logic updates between two drawn frames (see the script).
REXCVAR_DEFINE_INT32(bejeweled3_max_updates_per_draw, 4, "Bejeweled3",  // 2026-12-18: 4 (game speed real time down to 15 fps; was 2 = 30 fps)
                     "Most logic updates the game runs between two drawn frames while it is behind (no update is "
                     "skipped: it runs slower and draws more often). 2 = the Xbox 360's rhythm; 0 = the game's own "
                     "limit (about 10, which made a slow level fall to 1 frame a second)")
    .range(0, 20);

extern "C" REX_FUNC(__imp__sub_8254EFD0);
REX_HOOK_RAW(sub_8254EFD0) {
  static const int32_t cap = REXCVAR_GET(bejeweled3_max_updates_per_draw);
  if (cap > 0) {
    uint32_t app_be;
    std::memcpy(&app_be, ::rex::memory::GuestPtr(base, ctx.r3.u32 + 8), 4);
    const uint32_t app = __builtin_bswap32(app_be);
    if (app) {
      uint8_t* const field = ::rex::memory::GuestPtr(base, app + 1324);
      uint32_t v_be;
      std::memcpy(&v_be, field, 4);
      const int32_t want = cap + 1;
      if (int32_t(__builtin_bswap32(v_be)) != want) {
        static bool logged = false;
        if (!logged) {
          logged = true;
          uint64_t mult_be;
          std::memcpy(&mult_be, ::rex::memory::GuestPtr(base, app + 1328), 8);
          const uint64_t mult_bits = __builtin_bswap64(mult_be);
          double mult;
          std::memcpy(&mult, &mult_bits, 8);
          REXLOG_INFO("[updates] game limit {} x multiplier {:.3f}: now {} (at most {} updates per drawn frame; "
                      "bejeweled3_max_updates_per_draw)",
                      int32_t(__builtin_bswap32(v_be)), mult, want, cap);
        }
        const uint32_t w = __builtin_bswap32(uint32_t(want));
        std::memcpy(field, &w, 4);
      }
    }
  }
  __imp__sub_8254EFD0(ctx, base);
}
'''
p.write_text(s)
print('patched', p.relative_to(root))
