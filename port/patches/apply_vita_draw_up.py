#!/usr/bin/env python3
"""DrawPrimitiveUP queues its draw directly (drawup_block.h; 2026-12-19, NATIVE_REWRITE_PLAN.md; off: nodrawup.txt), and
the renderer's compare of the device state uses NEON on 32-bit ARM too. Before apply_vita_hot_split.py.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_draw_up.py'
here = pathlib.Path(__file__).parent
todo = {}


def once(s, a, what):
    if s.count(a) != 1:
        sys.exit(f'draw_up: anchor found {s.count(a)} times in {what}: {a[:70]!r}')


p = root / 'generated/hot/n_8255EB80.h'
s = p.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    once(s, a, p.name)
    once(s, '#pragma once\n', p.name)
    s = s.replace(a, a + f'  if (::bejeweled3::drawup::Draw(ctx, base)) return;  // {MARK}\n')
    todo[p] = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_drawup.h"  // {MARK}\n', 1)

p = root / 'src/renut_engine/gpu/d3d/hooks/draw.cpp'
s = p.read_text()
if MARK not in s:
    todo[p] = s.rstrip('\n') + f'''

// {MARK}: a draw whose vertices are complete, queued at once (drawup_block.h).
bool Bj3DrawUpReady(uint32_t device, uint32_t bytes) {{
  return device && bytes && bytes <= kVerticesScratchSize && Active() && !IsRecordingCommandBuffer(device);
}}
void Bj3DrawUp(uint32_t device, uint32_t primitive, uint32_t count, uint32_t data, uint32_t stride) {{
  // What BeginVertices leaves in the device (its end restores m_pRing from it: no change).
  StoreU32(device + d3d::kDeviceOffsetVerticesRingEnd, LoadU32(device + u32(offsetof(d3d::Device, m_pRing))));
  DrawCall call;
  call.primitive = primitive;
  call.count = count;
  call.up_vertices = GuestPtr<const u8>(data);
  call.up_stride = stride;
  call.up_vertex_count = count;
  QueueDraw(device, call, count * stride, 0);
}}
'''

p = root / 'src/renut_engine/gpu/sa2_line_compare.h'
s = p.read_text()
if MARK not in s:
    a = '}  // namespace sa2::renut'
    once(s, a, p.name)
    s = s.replace(a, f'''#if defined(__ARM_NEON) && !defined(__aarch64__)
// {MARK}: four 64-byte lines at once; bit i: line i differs. One move from NEON to the core (slow on the A9) for all four.
inline uint32_t Lines4Differ(const uint8_t *const a[4], const uint8_t *const b[4]) {{
  uint32x2_t d[4];
  for (int i = 0; i < 4; ++i) {{
    const uint8x16_t x = vorrq_u8(veorq_u8(vld1q_u8(a[i]), vld1q_u8(b[i])), veorq_u8(vld1q_u8(a[i] + 16), vld1q_u8(b[i] + 16)));
    const uint8x16_t y = vorrq_u8(veorq_u8(vld1q_u8(a[i] + 32), vld1q_u8(b[i] + 32)), veorq_u8(vld1q_u8(a[i] + 48), vld1q_u8(b[i] + 48)));
    const uint32x4_t z = vreinterpretq_u32_u8(vorrq_u8(x, y));
    d[i] = vorr_u32(vget_low_u32(z), vget_high_u32(z));
  }}
  static const uint32_t kBits[4] = {{1, 2, 4, 8}};
  uint32x4_t m = vcombine_u32(vpmax_u32(d[0], d[1]), vpmax_u32(d[2], d[3]));
  m = vandq_u32(vtstq_u32(m, m), vld1q_u32(kBits));
  uint32x2_t r = vorr_u32(vget_low_u32(m), vget_high_u32(m));
  r = vpadd_u32(r, r);
  return vget_lane_u32(r, 0);
}}
#endif

''' + a)
    b = '#if defined(__aarch64__)\n#include <arm_neon.h>\n'
    once(s, b, p.name)
    s = s.replace(b, '#if defined(__aarch64__) || defined(__ARM_NEON)\n#include <arm_neon.h>\n')
    todo[p] = s

p = root / 'src/renut_engine/gpu/backend/queued.cpp'
s = p.read_text()
if MARK not in s:
    a = '''      const bool differs = size == kDeltaUnitBytes ? sa2::renut::Line64Differs(bytes + at, c.shadow + at, neon)
                                                   : std::memcmp(bytes + at, c.shadow + at, size) != 0;
'''
    once(s, a, p.name)
    s = s.replace(a, f'''#if defined(__ARM_NEON) && !defined(__aarch64__)
      // {MARK}: four whole chunks a compare; the list's last chunks one by one.
      bool differs;
      if (neon && k % 4 == 0 && k + 4 <= list.count && DeltaChunkSize(list.index[k + 3]) == kDeltaUnitBytes) {{
        const u8 *x[4], *y[4];
        for (u32 j = 0; j < 4; ++j) {{
          const u32 o = DeltaChunkOffset(list.index[k + j]);
          x[j] = bytes + o;
          y[j] = c.shadow + o;
        }}
        four = sa2::renut::Lines4Differ(x, y);
        four_end = k + 4;
        if (!four) {{
          k += 3;
          continue;
        }}
      }}
      if (k < four_end)
        differs = (four >> (k % 4)) & 1;
      else
        differs = size == kDeltaUnitBytes ? sa2::renut::Line64Differs(bytes + at, c.shadow + at, neon)
                                          : std::memcmp(bytes + at, c.shadow + at, size) != 0;
#else
''' + a + '#endif\n')
    b = '    for (u32 k = 0; k < list.count; ++k) {\n      const u32 i = list.index[k];\n'
    once(s, b, p.name)
    s = s.replace(b, f'    [[maybe_unused]] u32 four = 0, four_end = 0;  // {MARK}\n' + b)
    todo[p] = s

dst = root / 'generated/hot/bj3_drawup.h'
if not dst.exists() or dst.read_text() != (here / 'drawup_block.h').read_text():
    shutil.copyfile(here / 'drawup_block.h', dst)
    print('draw_up:', dst.name)
for p, s in todo.items():
    p.write_text(s)
    print('draw_up:', p.name)
