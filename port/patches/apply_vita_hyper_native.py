#!/usr/bin/env python3
"""Hyperspace (level entry): native per-gem 3D draw sub_829BA9C8 and effect SetValue sub_8256C150 (hyper_native_block.h;
2026-12-18, NATIVE_REWRITE_PLAN.md). Runs after apply_vita_effect_native.py. Off: nohyp.txt, noname.txt.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_hyper_native.py'
here = pathlib.Path(__file__).parent
if not (root / 'generated/hot/bj3_effect_native.h').exists():
    sys.exit('hyper_native: run apply_vita_effect_native.py first')
dst = root / 'generated/hot/bj3_hyper_native.h'
if not dst.exists() or dst.read_text() != (here / 'hyper_native_block.h').read_text():
    shutil.copyfile(here / 'hyper_native_block.h', dst)

h = root / 'generated/hot/n_8256C150.h'
s = h.read_text()
if MARK not in s:
    i = s.index('inline void Native(PPCContext& ctx, uint8_t* base) {\n')
    a = '\tREX_FUNC_PROLOGUE();\n'
    j = s.index(a, i) + len(a)
    s = s[:j] + f'\tif (::bejeweled3::effect::HookSet(ctx, base)) return;  // {MARK}\n' + s[j:]
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_hyper_native.h"  // {MARK}\n', 1)
    h.write_text(s)
    print('hyper_native:', h.name)

for p in sorted((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')):
    s = p.read_text()
    a = 'DEFINE_REX_FUNC(sub_829BA9C8) {\n\tREX_FUNC_PROLOGUE();\n'
    if a not in s:
        continue
    if MARK not in s:
        s = s.replace(a, f'#include "../hot/bj3_hyper_native.h"  // {MARK}\n' + a +
                      f'\tif (!::bejeweled3::hyper::t_original && ::bejeweled3::hyper::HookGem(ctx, base)) return;  // {MARK}\n', 1)
        p.write_text(s)
        print('hyper_native:', p.name)
    break
else:
    sys.exit('hyper_native: sub_829BA9C8 not found')

STEP = 'bejeweled3::hyper::HookStep'
for p in sorted((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')):
    s = p.read_text()
    at = s.find('DEFINE_REX_FUNC(sub_829B9AA8) {')
    if at < 0:
        continue
    end = s.find('DEFINE_REX_FUNC(', at + 10)
    body = s[at:end if end > 0 else len(s)]
    if STEP not in body:
        new = body
        for a, b in (
            ('\nloc_829B9BA4:\n', f'\nloc_829B9BA4:\n\t::bejeweled3::hyper::NewUpdate();  // {MARK}\n'),
            ('\t// addi r3,r31,200\n', f'\tif (::{STEP}(ctx, base, r29.u32, r30.u32, r25.u32, r26.u32, r22.u32, r31.u32)) goto loc_829BA244;  // {MARK}\n\tctx.r6.u64 = r26.u64; ctx.r4.u64 = REX_LOAD_D_U32(r29.u32, 8420); ctx.r5.u64 = r25.u64;\n\t// addi r3,r31,200\n'),
            ('\tctx.lr = 0x829BA244;\n', f'\t{{ const PPCRegister a3 = ctx.r3, a4 = ctx.r4; ::bejeweled3::hyper::CompareStep(base, r30.u32); ctx.r3 = a3; ctx.r4 = a4; }}  // {MARK}\n\tctx.lr = 0x829BA244;\n'),
        ):
            if new.count(a) != 1:
                sys.exit(f'hyper_native: sub_829B9AA8: not found once: {a.strip()}')
            new = new.replace(a, b)
        p.write_text(s[:at] + f'#include "../hot/bj3_hyper_native.h"  // {MARK}\n' + new + s[at + len(body):])
        print('hyper_native:', p.name)
    break
else:
    sys.exit('hyper_native: sub_829B9AA8 not found')

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s += '''
// ''' + MARK + ''': check mode reports (namecheck.txt, hypcheck.txt)
void Bj3SetCheckReport(uint64_t calls, uint64_t bad) {
  REXLOG_INFO("[setcheck] {} values checked, {} mismatches{}", calls, bad, bad ? " MISMATCH" : "");
}
void Bj3HyperCheckReport(uint64_t gems, uint64_t bad, const char* what, uint32_t want, uint32_t got) {
  if (what)
    REXLOG_INFO("[hypcheck] MISMATCH #{} at gem {}: {} want {:08X} got {:08X}", bad, gems, what, want, got);
  else
    REXLOG_INFO("[hypcheck] {} {} checked, {} mismatches", gems, got ? "gem steps" : "gems", bad);
}
'''
    g.write_text(s)
    print('hyper_native: frame_hooks')
