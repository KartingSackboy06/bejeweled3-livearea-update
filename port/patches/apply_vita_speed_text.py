#!/usr/bin/env python3
"""The speed bonus text of Lightning ("SPEED +1350, 8 MATCH CHAIN", 2026-12-19, NATIVE_REWRITE_PLAN.md). The board's drawing (82A1C9B0) paints it in software
every frame while a chain runs: the flames (board +4172) into one memory picture (+4168), the text into another (+4164), the two mixed, the result
uploaded: a third of the game thread. Now only when the number changes (+4144, +4152), or 12 times a second while its flames (+4136) or colour (+4184) move;
in between the finished picture stays. Off: ux0:data/bejeweled3/nospeedhold.txt. Before apply_vita_hot_split.py. Idempotent."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app/generated/hot'
MARK = 'apply_vita_speed_text.py'
HEADER = r'''// apply_vita_speed_text.py: see there.
#pragma once
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
namespace bejeweled3::speedtext {
inline bool Keep(uint8_t* base, uint32_t board) {  // true: the picture of the last time is still good
  static const bool off = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/nospeedhold.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
  if (off) return false;
  struct Key { uint32_t board, picture, bonus, count, flame[2], colour[4]; };
  static Key was{};
  static std::chrono::steady_clock::time_point at{};
  Key now{board, REX_LOAD_U32(board + 4164), REX_LOAD_U32(board + 4144), REX_LOAD_U32(board + 4152), {REX_LOAD_U32(board + 4136), REX_LOAD_U32(board + 4140)},
          {REX_LOAD_U32(board + 4184), REX_LOAD_U32(board + 4188), REX_LOAD_U32(board + 4192), REX_LOAD_U32(board + 4196)}};
  const bool text = !std::memcmp(&now, &was, 16), same = !std::memcmp(&now, &was, sizeof now);
  const bool flames = int32_t(now.flame[0]) > 0;  // a double above 0
  if (same && !flames) return true;
  const auto t = std::chrono::steady_clock::now();
  if (text && t - at < std::chrono::milliseconds(80)) return true;
  was = now, at = t;
  return false;
}
}  // namespace bejeweled3::speedtext
'''
p = root / 'n_82A1C9B0.h'
s = p.read_text()
if MARK not in s:
    a = '\tr18.s64 = r30.s64 + 3968;\n'
    i = s.index(a)
    b = '\tcr6.compare(l_f1.f64, f29.f64);\n\tif (cr6.eq) goto loc_82A1D250;\n'
    j = s.index(b, i)
    if s.count(a) != 1 or j - i > 900:
        sys.exit('speed text: the hook point is not there')
    j += len(b)
    s = s[:j] + f'\tif (::bejeweled3::speedtext::Keep(base, r30.u32)) goto loc_82A1D250;  // {MARK}\n' + s[j:]
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_speedtext.h"  // {MARK}\n', 1)
    p.write_text(s)
    print('speed text:', p.name)
h = root / 'bj3_speedtext.h'
if not h.exists() or h.read_text() != HEADER:
    h.write_text(HEADER)
    print('speed text:', h.name)
