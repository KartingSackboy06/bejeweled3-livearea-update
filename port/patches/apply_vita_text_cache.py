#!/usr/bin/env python3
"""Replay of drawings that repeat (text_cache_block.h, 2026-12-18; second version 2026-12-19): ImageFont::DrawString
sub_82414668 and Graphics::DrawImageBox sub_8240C730. Off: notextcache.txt, noboxcache.txt; check: textcheck.txt.
Idempotent; re-run after every codegen (restore.sh)."""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_text_cache.py'
here = pathlib.Path(__file__).parent


def put(path, text, what):
    if not path.exists() or path.read_text() != text:
        path.write_text(text)
        print('text_cache:', what)


put(root / 'generated/hot/bj3_text_cache.h', (here / 'text_cache_block.h').read_text(), 'bj3_text_cache.h')
for name, line in (('n_82414668.h', '  if (::bejeweled3::textcache::Draw(ctx, base, [&] { Native(ctx, base); })) return;  // ' + MARK + '\n'),
                   ('n_8240BBA0.h', '  ::bejeweled3::textcache::Record(ctx, base);  // ' + MARK + '\n')):
    h = root / 'generated/hot' / name
    s = h.read_text()
    if MARK in s: continue
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1: sys.exit('text_cache: ' + name + ' Native() not found once')
    s = s.replace('#pragma once\n', '#pragma once\n#include "bj3_text_cache.h"  // ' + MARK + '\n', 1)
    put(h, s.replace(a, a + line), name)

# the boxes: the hook is compiled with the string drawing, the call goes into the recompiled function
h = root / 'generated/hot/n_82414668.h'
s = h.read_text()
if 'Bejeweled3DrawBox' not in s:
    put(h, s.rstrip('\n') + f'''

REX_EXTERN(sub_8240C730);
__attribute__((weak)) bool Bejeweled3DrawBox(PPCContext& ctx, uint8_t* base) {{  // {MARK}
  return ::bejeweled3::textcache::DrawBox(ctx, base, [&] {{ sub_8240C730(ctx, base); }});
}}
''', h.name + ': boxes')
a = 'DEFINE_REX_FUNC(sub_8240C730) {\n\tREX_FUNC_PROLOGUE();\n'
hits = [p for p in sorted((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')) if 'DEFINE_REX_FUNC(sub_8240C730) {' in p.read_text()]
if len(hits) != 1: sys.exit(f'text_cache: sub_8240C730 found in {len(hits)} files')
s = hits[0].read_text()
if 'Bejeweled3DrawBox' not in s:
    if s.count(a) != 1: sys.exit('text_cache: the start of sub_8240C730 was not found once')
    put(hits[0], s.replace(a, f'bool Bejeweled3DrawBox(PPCContext& ctx, uint8_t* base);  // {MARK}\n' + a +
                           f'\tif (Bejeweled3DrawBox(ctx, base)) return;  // {MARK}\n'), hits[0].name)

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s += ('\n// ' + MARK + ': text cache counters, every 16384 strings\n'
          'void Bj3TextCacheStats(uint64_t hits, uint64_t misses, uint32_t entries, uint32_t kb) {\n'
          '  REXLOG_INFO("[textcache] {} strings replayed, {} drawn normally, {} entries, {} KB", hits, misses, entries, kb);\n}\n')
if 'Bj3TextCacheCheck' not in s:
    s += ('\n// ' + MARK + ': textcheck.txt\n'
          'void Bj3TextCacheCheck(uint64_t strings, uint64_t boxes, uint64_t scaled, uint64_t moved, uint64_t images, uint64_t bad, double off) {\n'
          '  REXLOG_INFO("[textcheck] {} strings and {} boxes compared, {} of them scaled, {} just moved, {} images: {} differ; corners at most {:.5f} pixels off",\n'
          '              strings, boxes, scaled, moved, images, bad, off);\n}\n')
put(g, s, g.name)
