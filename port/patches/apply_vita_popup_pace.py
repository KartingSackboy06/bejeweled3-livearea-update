#!/usr/bin/env python3
"""Pop-ups over the main menu at the Xbox's speed at any frame rate (2026-12-22, fourth list item 7: "all the popups and
settings seem to open slower on 30fps").

While a pop-up is open over the main menu, the menu's update (sub_829C78C8) calls SexyAppBase::ClearUpdateBacklog(false)
(sub_823FD0C0 -> the loop's vtable +20, sub_8254E7E8) on every update: the loop's time balance (+1272) goes to 0 and its
clock (+1280) restarts, so only one update runs per drawn picture. The Xbox drew 60 pictures a second there: 60 updates a
second. The Vita measured 30-52 at the 30 fps cap and ~66 at ~45 fps (c89 [popup] probe, ClearUpdateBacklog from
829C7934 once a picture).

Here, that one call site keeps the clock and instead takes one 60 Hz picture's worth of time for the update (1000/60 ms
instead of the update's own frame time, +1252 / multiplier +1328): one update per picture at 60 fps as on the Xbox, and
60 updates a second at any lower rate. Game logic unchanged (same updates, in the same order; only their pace).
Off: ux0:data/bejeweled3/nopopuppace.txt. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_popup_pace.py'
head = 'DEFINE_REX_FUNC(sub_829C78C8) {\n'
hits = [p for p in sorted((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')) if head in p.read_text()]
if len(hits) != 1:
    sys.exit(f'popup_pace: sub_829C78C8 found in {len(hits)} files')
p = hits[0]
s = p.read_text()
if MARK not in s:
    i = s.index(head)
    j = s.index('\n}\n', i)
    f = s[i:j]
    old = '\tctx.lr = 0x829C7934;\n\tREX_INL(sub_823FD0C0)(ctx, base);\n'
    if f.count(old) != 1:
        sys.exit('popup_pace: the call at 0x829C7930 was not found once')
    f = f.replace(old, f'\tctx.lr = 0x829C7934;\n\tif (!Bejeweled3PopupPace(ctx, base)) REX_INL(sub_823FD0C0)(ctx, base);  // {MARK}\n')
    decl = f'bool Bejeweled3PopupPace(PPCContext& ctx, uint8_t* base);  // {MARK}: bejeweled3_frame_hooks.cpp\n'
    s = s[:i] + decl + f + s[j:]
    p.write_text(s)

g = root / 'src/bejeweled3_frame_hooks.cpp'
t = g.read_text()
if MARK not in t:
    t += f'''
// {MARK}: the main menu's ClearUpdateBacklog(false) while a pop-up is open (sub_829C78C8, r3 = the app), see the script.
bool Bejeweled3PopupPace(PPCContext& ctx, uint8_t* base) {{
  static const bool on = [] {{ std::FILE* f = std::fopen("ux0:data/bejeweled3/nopopuppace.txt", "rb"); if (f) std::fclose(f); return f == nullptr; }}();
  if (!on || ctx.r4.u32 != 0) return false;
  const uint32_t app = ctx.r3.u32, loop = app ? BgLoad32(base, app + 8) : 0, la = loop ? BgLoad32(base, loop + 8) : 0;
  if (!la) return false;
  auto ld = [&](uint32_t a) {{ uint64_t v; std::memcpy(&v, ::rex::memory::GuestPtr(base, a), 8); v = __builtin_bswap64(v); double d; std::memcpy(&d, &v, 8); return d; }};
  const uint32_t fb = BgLoad32(base, la + 1252);
  float frame;
  std::memcpy(&frame, &fb, 4);
  const double mult = ld(la + 1328);
  if (!(frame > 0.0f) || !(mult > 0.0)) return false;
  const double extra = 1000.0 / 60.0 - double(frame) / mult;  // the update itself takes frame / mult afterwards (sub_8254F088)
  double acc = ld(la + 1272) - (extra > 0.0 ? extra : 0.0);
  uint64_t v;
  std::memcpy(&v, &acc, 8);
  v = __builtin_bswap64(v);
  std::memcpy(::rex::memory::GuestPtr(base, la + 1272), &v, 8);
  return true;
}}
'''
    g.write_text(t)
print('popup_pace:', p.name)
