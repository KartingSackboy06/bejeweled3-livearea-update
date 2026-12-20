#!/usr/bin/env python3
"""Cache of the text width (sub_8240FEE0, Font::StringWidth(font r3, wstring r4) -> r3).

The function adds, for each character, the font's virtual CharWidthKern (vtable+40; sub_82413F98 for ImageFont: kerning
map lookups per layer, ~7-8% of the main menu and mode select in hw23). Menus measure the same strings every frame.
The localized copy (app/generated/hot/n_8240FEE0.h) becomes NativeRaw; Native looks up a 64-bit hash of (font, the
font's +24 size and +64 scale, the string's UTF-16 characters) first, and on a hit only sets r3 (the other registers
the original leaves are volatile and dead after the call). At most 4096 entries (then the table starts over).
Purely visual (a wrong width could only misplace text); the user allows visual approximations (2026-12-17).
Off: bejeweled3_text_width_cache = false.
"""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.') / 'app'
MARK = 'apply_vita_text_width_cache.py'
h = root / 'generated/hot/n_8240FEE0.h'
s = h.read_text()
if MARK not in s:
    old = 'inline void Native(PPCContext& ctx, uint8_t* base) {'
    if s.count(old) != 1: sys.exit('text_width_cache: Native not found once')
    s = s.replace(old, 'inline void NativeRaw(PPCContext& ctx, uint8_t* base) {')
    tail = '}  // namespace bejeweled3::hot::n_8240FEE0'
    add = r'''// apply_vita_text_width_cache.py: the width of (font, size, scale, string) from a cache.
bool TextWidthCacheOn();
inline void Native(PPCContext& ctx, uint8_t* base) {
  static const bool on = TextWidthCacheOn();
  if (!on) { NativeRaw(ctx, base); return; }
  auto ld32 = [&](uint32_t a) { uint32_t v; std::memcpy(&v, ::rex::memory::GuestPtr(base, a), 4); return __builtin_bswap32(v); };
  const uint32_t font = ctx.r3.u32, str = ctx.r4.u32;
  const int32_t len = int32_t(ld32(str + 16));
  if (!font || len <= 0 || len > 512) { NativeRaw(ctx, base); return; }
  const uint32_t chars = ld32(str + 20) >= 8 ? ld32(str) : str;
  uint64_t hsh = 1469598103934665603ull;
  auto mix = [&](uint64_t v) { hsh = (hsh ^ v) * 1099511628211ull; };
  mix(font); mix(ld32(font + 24)); mix(ld32(font + 64)); mix(ld32(font + 68)); mix(uint64_t(len));
  const uint8_t* p = ::rex::memory::GuestPtr(base, chars);
  for (int32_t i = 0; i < 2 * len; ++i) mix(p[i]);
  struct Entry { uint64_t key; uint32_t width; };
  static std::unordered_map<uint64_t, uint32_t> cache;
  auto it = cache.find(hsh);
  if (it != cache.end()) { ctx.r3.u64 = int64_t(int32_t(it->second)); return; }
  NativeRaw(ctx, base);
  if (cache.size() >= 4096) cache.clear();
  cache.emplace(hsh, ctx.r3.u32);
}
'''
    s = s.replace(tail, add + tail)
    if '#include <unordered_map>' not in s:
        s = s.replace('#pragma once\n', '#pragma once\n#include <unordered_map>\n#include <cstring>\n', 1)
    h.write_text(f'// {MARK}: StringWidth results cached\n' + s); print('text_width_cache: native')

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s += r'''
// bejeweled3-vita (apply_vita_text_width_cache.py): menu text widths from a cache.
REXCVAR_DEFINE_BOOL(bejeweled3_text_width_cache, true, "Bejeweled3",
                    "Remember the width of each text string per font instead of measuring it every frame (menus)");
namespace bejeweled3::hot::n_8240FEE0 {
bool TextWidthCacheOn() { return REXCVAR_GET(bejeweled3_text_width_cache); }
}  // namespace bejeweled3::hot::n_8240FEE0
'''
    g.write_text(s); print('text_width_cache: cvar')
