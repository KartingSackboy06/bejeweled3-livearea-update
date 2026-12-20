#!/usr/bin/env python3
"""bganim_block.h (2026-12-20): animations with particle effects hanging on parts are worked out on every 3rd update; here: the effects' clock takes the updates that
passed (FxEffectUpdateOwn), and a background that keeps its time itself (Bejeweled3SkyDefer) still gets every step. After apply_vita_bganim_lazy.py (re-run it: it copies
the header), apply_vita_effect_all.py, apply_vita_sky_defer.py, apply_vita_ice_steps.py. Idempotent."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_bganim_fx.py'
shutil.copyfile(pathlib.Path(__file__).parent / 'bganim_block.h', root / 'generated/hot/bj3_bganim.h')
f = root / 'src/bejeweled3_frame_hooks.cpp'
s = f.read_text()


def r(a, b):
    global s
    if s.count(a) != 1:
        sys.exit(f'bganim_fx: {s.count(a)} x {a[:60]!r}')
    s = s.replace(a, b)


if MARK not in s:
    r('static void FxEffectUpdateOwn(PPCContext& ctx, uint8_t* base) {\n', f'uint32_t g_bj3_fx_ticks = 1;       // {MARK}\nbool g_bj3_bganim_every = false;\nstatic void FxEffectUpdateOwn(PPCContext& ctx, uint8_t* base) {{\n')
    r('  if (++t.waited < t.wait) {\n    if (int32_t(word(2796)) <= 0) put(2812, word(2812) + 1);\n', f'  t.waited += g_bj3_fx_ticks;  // {MARK}\n  if (t.waited < t.wait) {{\n    if (int32_t(word(2796)) <= 0) put(2812, word(2812) + g_bj3_fx_ticks);\n')
    r('  const uint8_t saved = *flag;\n  *flag = 1;\n', f'  const uint8_t saved = *flag;\n  *flag = 1;\n  g_bj3_bganim_every = true;  // {MARK}\n')
    r('  *flag = saved;\n}\n}  // namespace\n', f'  *flag = saved;\n  g_bj3_bganim_every = false;  // {MARK}\n}}\n}}  // namespace\n')
    f.write_text(s)
    print('bganim_fx:', f.name)
a = '{ ++g_fx_share_clock; g_fx_share_led = true; }'
if a in s:  # the shared loops' clock and the blending over to them as well
    s = s.replace(a, '{ g_fx_share_clock += g_bj3_fx_ticks; g_fx_share_led = true; }')
    r('{ ++u->age; FxEffectUpdateOwn(ctx, base); }', '{ u->age = std::min<decltype(u->age)>(kFxFade, u->age + g_bj3_fx_ticks); FxEffectUpdateOwn(ctx, base); }')
    f.write_text(s)
    print('bganim_fx: shared loops')
