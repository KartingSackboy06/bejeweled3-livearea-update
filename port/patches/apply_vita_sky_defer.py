#!/usr/bin/env python3
"""Backgrounds drawn as a still: the animation advances only before the picture is rendered again
(bejeweled3_background_fps, 12 a second, for every background; the user, 2026-12-19) (sky_defer_block.cpp; 2026-12-19, NATIVE_REWRITE_PLAN.md). After apply_vita_menus.py
and apply_vita_res_path.py. Off: noskydefer.txt. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_sky_defer.py'
block = (pathlib.Path(__file__).parent / 'sky_defer_block.cpp').read_text()
todo = {}


def one(s, a, b):
    if s.count(a) != 1:
        sys.exit(f'sky_defer: {a!r} found {s.count(a)} times')
    return s.replace(a, b)


head = 'DEFINE_REX_FUNC(sub_82A63150) {\n'
hits = [p for p in sorted((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')) if head in p.read_text()]
if len(hits) != 1:
    sys.exit(f'sky_defer: sub_82A63150 found in {len(hits)} files')
s = hits[0].read_text()
if MARK not in s:
    i = s.index(head)
    j = s.index('\n}\n', i)
    f = s[i:j]
    a = '\tREX_STORE_D_U8(ctx.r11.u32, 1576, r26.u8);\n'
    f = one(f, a, a + f'\tif (Bejeweled3SkyDefer(ctx, base, r30.u32, (r24.u32 & 0xFF) != 0)) goto loc_82A633D4;  // {MARK}\n')
    todo[hits[0]] = s[:i] + f'bool Bejeweled3SkyDefer(PPCContext& ctx, uint8_t* base, uint32_t bg, bool first);  // {MARK}\n' + f + s[j:]
p = root / 'src/bejeweled3_frame_hooks.cpp'
s = p.read_text()
if 'apply_vita_res_path.py' not in s:
    sys.exit('sky_defer: run apply_vita_res_path.py first')
if MARK not in s:
    a = 'void Bejeweled3BgRefresh(PPCContext& ctx, uint8_t* base) {\n'
    s = one(s, a, f'''void Bejeweled3SkySeen(uint8_t* base, uint32_t bg);  // {MARK}
void Bejeweled3SkyCatchUp(PPCContext& ctx, uint8_t* base, uint32_t bg);
''' + a)
    a = '  const uint64_t r3 = ctx.r3.u64, r4 = ctx.r4.u64, lr = ctx.lr;\n'
    s = one(s, a, a + f'  Bejeweled3SkyCatchUp(ctx, base, bg);  // {MARK}\n')
    a = '  *colorize = saved_colorize;\n  ctx.r1.u32 = sp;\n  return true;\n'
    s = one(s, a, '  Bejeweled3SkySeen(base, bg);  // ' + MARK + '\n' + a)
    todo[p] = s.rstrip('\n') + '\n' + block
for p, s in todo.items():
    p.write_text(s)
    print('sky_defer:', p.name)
