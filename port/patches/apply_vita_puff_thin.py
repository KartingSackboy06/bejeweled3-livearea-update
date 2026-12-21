#!/usr/bin/env python3
"""Time Bomb smoke (2026-12-21): every flying piece of a bomb gem (effect kind 12) leaves a smoke puff (kind 7) on every update
(sub_829DC9A0 -> sub_829DA458(7)), up to ~1,300 alive at once; making, moving, drawing and deleting them was ~25 % of core 0 while bombs
went off. The game still makes every puff (same random draws: game logic unchanged), but only bejeweled3_smoke_density % of them live
on: the others are marked dead (+448) at once and taken out by the game's next pass, never moved or drawn. Off: nosmokethin.txt.
usage: apply_vita_puff_thin.py <tree>. Idempotent."""
import pathlib
import sys
tree = pathlib.Path(sys.argv[1])
MARK = 'apply_vita_puff_thin.py'
p = tree / 'app/generated/hot/n_829DC9A0.h'
s = p.read_text()
if MARK not in s:
    k = s.find('\tl_r3.s64 = 7;\n')
    if k < 0 or s.count('\tl_r3.s64 = 7;\n') != 1: sys.exit('puff_thin: anchor 1')
    a = '\tr20.u64 = l_r3.u64;\n'
    j = s.find(a, k)
    if j < 0 or 'sub_829DA458' not in s[k:j]: sys.exit('puff_thin: anchor 2')
    j += len(a)
    s = s[:j] + f'\tBj3PuffThin(base, r20.u32);  // {MARK}\n' + s[j:]
    i = s.index('namespace bejeweled3::hot::')
    s = s[:i] + f'void Bj3PuffThin(uint8_t* base, uint32_t puff);  // {MARK}\n' + s[i:]
    p.write_text(s)
p = tree / 'app/src/bejeweled3_frame_hooks.cpp'
s = p.read_text()
if MARK not in s:
    s = s.rstrip('\n') + f'''

// {MARK}: Time Bomb's smoke puffs, only bejeweled3_smoke_density % of them live on (the others dead at once). Off: nosmokethin.txt.
REXCVAR_DEFINE_INT32(bejeweled3_smoke_density, 50, "Bejeweled3",
                     "Smoke puffs behind the pieces of a bomb gem that are kept, in percent (the others are taken out at once; 100 = all)");
void Bj3PuffThin(uint8_t* base, uint32_t puff) {{
  static const bool off = [] {{ std::FILE* f = std::fopen("ux0:data/bejeweled3/nosmokethin.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }}();
  static const uint32_t keep = uint32_t(std::clamp<int32_t>(REXCVAR_GET(bejeweled3_smoke_density), 1, 100));
  static uint32_t acc = 0;
  if (off || keep >= 100 || !puff) return;
  acc += keep;
  if (acc >= 100) {{ acc -= 100; return; }}  // kept
  *::rex::memory::GuestPtr(base, puff + 448) = 1;
}}
'''
    p.write_text(s)
print('puff_thin')
