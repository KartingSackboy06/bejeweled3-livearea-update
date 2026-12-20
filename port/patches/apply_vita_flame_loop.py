#!/usr/bin/env python3
"""Full flames for every flame gem from pictures drawn once (flame_loop_block.cpp; 2026-12-19, NATIVE_REWRITE_PLAN.md).
After apply_vita_fx_share.py, apply_vita_fxlist_native.py and apply_vita_fx_spawn.py, before apply_vita_hot_split.py.
Off: noflameloop.txt. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_flame_loop.py'
here = pathlib.Path(__file__).parent
todo = {}


def one(s, a, b):
    if s.count(a) != 1:
        sys.exit(f'flame_loop: {a!r} found {s.count(a)} times')
    return s.replace(a, b)


p = root / 'src/bejeweled3_frame_hooks.cpp'
s = p.read_text()
if f'// {MARK}: hook' not in s:
    s = one(s, ' Bejeweled3FxShareFrame(ctx, base);  //', f' Bejeweled3FxShareFrame(ctx, base); Bejeweled3FlameFrame(ctx, base);  // {MARK}: hook;')
    s = one(s, 'void Bejeweled3FxShareFrame(PPCContext& ctx, uint8_t* base);\n',
            'void Bejeweled3FxShareFrame(PPCContext& ctx, uint8_t* base);\nvoid Bejeweled3FlameFrame(PPCContext& ctx, uint8_t* base);\n')
    todo[p] = s.rstrip('\n') + '\n' + (here / 'flame_loop_block.cpp').read_text()
p = root / 'generated/hot/n_82993608.h'
s = p.read_text()
if MARK not in s:
    s = one(s, '#pragma once\n', f'#pragma once\nbool Bejeweled3FlameTake(uint8_t* base, uint32_t gem, bool slow);  // {MARK}\n')
    todo[p] = one(s, '\nloc_82993920:\n', f'\n\tif (Bejeweled3FlameTake(base, r28.u32, r16.u32 != 0)) goto loc_8299415C;  // {MARK}\nloc_82993920:\n')
p = root / 'generated/hot/n_829E0E60.h'
s = p.read_text()
if MARK not in s:
    s = one(s, '#pragma once\n', '#pragma once\n'
            f'void Bejeweled3FlameStamps(PPCContext& ctx, uint8_t* base, uint32_t mgr, uint32_t list, uint32_t g, uint32_t layer,\n'
            '                           float (*offset)(PPCContext&, uint8_t*, uint32_t board, uint32_t slot));\n'
            f'inline float Bj3BoardOffset(PPCContext& ctx, uint8_t* base, uint32_t board, uint32_t slot) {{  // {MARK}\n'
            '  ctx.r3.u64 = board;\n  REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(board) + slot));\n  return float(ctx.r3.s32);\n}\n')
    todo[p] = one(s, '\tif (::bejeweled3::fxl::Draw(ctx, base)) return;',
                  '\tconst uint32_t fl_args[4] = {ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32};\n'
                  '\tif (::bejeweled3::fxl::Draw(ctx, base)) { Bejeweled3FlameStamps(ctx, base, fl_args[0], fl_args[1], fl_args[2], fl_args[3], Bj3BoardOffset); return; }')
p = root / 'generated/hot/bj3_fxlist_native.h'
s = p.read_text()
if MARK not in s:
    s = one(s, 'namespace bejeweled3::fxl {\n', f'inline bool g_bj3_fxlist_exact = false;  // {MARK}\nnamespace bejeweled3::fxl {{\n')
    todo[p] = one(s, 'if (bj3fxthin::Thinned(list)) own[3]', 'if (bj3fxthin::Thinned(list) && !g_bj3_fxlist_exact) own[3]')
for p, s in todo.items():
    p.write_text(s)
    print('flame_loop:', p.name)
