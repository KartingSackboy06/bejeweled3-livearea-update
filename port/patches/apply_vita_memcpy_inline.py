#!/usr/bin/env python3
"""C10: the game's memcpy (sub_825DF500) inline in the localized hot copies.

A localized copy calls memcpy with smart sync: it writes its register locals to the context, calls the hook
(cvar check, dispatch, the native n_825F0AE0::Native) and reads the locals back. The native writes no register, so
after a successful native copy the read-back reloads the values just stored. This patch calls the native directly
(bejeweled3::hot::MemcpyInline) and skips the read-back when it copied; when it declines (overlap the original
smears, ranges wrapping 4 GB) or the hook is not on the fast native path, the original call runs as before.
Only sites whose read-back set is a subset of the write set are changed (checked per site), so the context and
the locals are exactly what the original sequence leaves. g_memcpy_inline is set by the memcpy hook itself
(1 only while it dispatches to the native without the guard), so cvar off / verify mode keep the old path.
"""
import re, sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.') / 'app'
MARK = 'apply_vita_memcpy_inline.py'

# 1. prelude: the inline helper
p = root / 'src/cpu/bejeweled3_hot_prelude.h'
s = p.read_text()
if MARK not in s:
    s += '''
// apply_vita_memcpy_inline.py (C10): the memcpy hook's native, called inline by the localized copies.
#include "cpu/hot/n_825F0AE0.h"
namespace bejeweled3::hot {
inline uint8_t g_memcpy_inline = 0;  // set by the memcpy hook: 1 while it runs the native on the fast dispatch
[[gnu::always_inline]] inline bool MemcpyInline(PPCContext& ctx, uint8_t* base) {
  return g_memcpy_inline && n_825F0AE0::Native(ctx, base);
}
}  // namespace bejeweled3::hot
'''
    p.write_text(s); print('memcpy_inline: prelude')

# 2. the hook sets the flag
g = root / 'src/cpu/bejeweled3_hot_guest.cpp'
s = g.read_text()
old = 'BEJEWELED3_HOT_HOOK(825DF500, bejeweled3_cpu_native_memcpy, "Native CRT memcpy (sub_825DF500): host memcpy/memmove",\n                 bejeweled3::hot::n_825F0AE0, &bejeweled3::hot::n_825F0AE0::Writes,'
new = ('// apply_vita_memcpy_inline.py (C10): the hook marks whether the localized copies may call the native inline.\n'
       'namespace bejeweled3::hot::n_825F0AE0_hook {\n'
       'inline bool Native(PPCContext& ctx, uint8_t* base) {\n'
       '  g_memcpy_inline = g_fast_dispatch ? 1 : 0;\n'
       '  return n_825F0AE0::Native(ctx, base);\n'
       '}\n'
       'using n_825F0AE0::Writes;\n'
       '}  // namespace bejeweled3::hot::n_825F0AE0_hook\n'
       'BEJEWELED3_HOT_HOOK(825DF500, bejeweled3_cpu_native_memcpy, "Native CRT memcpy (sub_825DF500): host memcpy/memmove",\n'
       '                 bejeweled3::hot::n_825F0AE0_hook, &bejeweled3::hot::n_825F0AE0_hook::Writes,')
if MARK not in s:
    if old not in s: sys.exit('memcpy_inline: hook anchor not found')
    g.write_text(s.replace(old, new, 1)); print('memcpy_inline: hook')

# 3. the call sites
site = re.compile(
    r'\{ if \(::bejeweled3::hot::g_smart_sync\.active\) \[\[likely\]\] \{ (?P<out>(?:ctx\.\w+ = l_\w+; )*)'
    r'(?P<verify>if \(::bejeweled3::enhancements::g_verify_mode\) \[\[unlikely\]\] \{ .*? \} )'
    r'else \{ sub_825DF500\(ctx, base\); \} (?P<inn>(?:l_\w+ = ctx\.\w+; )*)\} else')
total = skipped = 0
for h in sorted((root / 'generated/hot').glob('*.h')):
    s = h.read_text()
    if 'sub_825DF500(ctx, base); }' not in s or MARK in s: continue
    n = [0]
    def rep(m):
        global total, skipped
        outs = set(re.findall(r'ctx\.(\w+) = l_\1;', m.group('out')))
        ins = set(re.findall(r'l_(\w+) = ctx\.\1;', m.group('inn')))
        if not ins <= outs:
            skipped += 1; return m.group(0)
        n[0] += 1; total += 1
        lab = f'rex_mc_{n[0]}'
        return ('{ if (::bejeweled3::hot::g_smart_sync.active) [[likely]] { ' + m.group('out') + m.group('verify') +
                f'else {{ if (::bejeweled3::hot::MemcpyInline(ctx, base)) [[likely]] goto {lab}; sub_825DF500(ctx, base); }} '
                + m.group('inn') + f'{lab}:; }} else')
    s2 = site.sub(rep, s)
    if n[0]:
        h.write_text(f'// {MARK}: {n[0]} memcpy call(s) inline (C10)\n' + s2)
print(f'memcpy_inline: {total} sites inline, {skipped} left (read-back not covered)')
