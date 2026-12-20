#!/usr/bin/env python3
"""Menus, dialogs and launch, part 2 (2026-12-19, NATIVE_REWRITE_PLAN.md):
 1. a switch for no blur behind dialogs, grey only (nodialogblur.txt; the user keeps the blur). The game's
    sub_82951BA8 shrinks the screen to half size, takes colour out, blurs it three times and draws it back. With the switch:
    colour out at full size, drawn back.
 2. the animated backgrounds' still is redrawn at most every third drawn frame, and never two of them in neighbouring
    frames (at 24 fps the 20 redraws a second hit nearly every frame). The still itself is drawn, and pans, every frame.
 3. read-ahead for main.rsb (readahead_block.h; off: noreadahead.txt).
The trophy pack changes are in port/vita/core/trophies_vita.cpp. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
here = pathlib.Path(__file__).parent
MARK = 'apply_vita_menus.py'
todo = {}


def text(p):
    return todo[p] if p in todo else p.read_text()


def once(p, old, new):
    s = text(p)
    if s.count(old) != 1:
        sys.exit(f'menus: {p.name}: anchor found {s.count(old)} times: {old[:70]!r}')
    todo[p] = s.replace(old, new)


files = sorted((root / 'app/generated/default').glob('bejeweled3_recomp.*.cpp'))


def owner(fn):
    a = f'\nDEFINE_REX_FUNC(sub_{fn}) {{\n'
    hits = [p for p in files if a in text(p)]
    if len(hits) != 1:
        sys.exit(f'menus: sub_{fn} found in {len(hits)} files')
    return hits[0]


def declare(p):
    s = text(p)
    line = f'bool Bejeweled3DialogSharp();  // {MARK}\n'
    if line not in s:
        first, rest = s.split('\n', 1)
        if not first.startswith('#include "bejeweled3_funcs'):
            sys.exit(f'menus: {p.name}: unexpected first line')
        todo[p] = first + '\n' + line + rest


# 1. the dialogs
p = owner('82951A60')  # makes the two pictures
if MARK not in text(p):
    once(p, '\tctx.lr = 0x82951AD8;\n', f'''\tif (Bejeweled3DialogSharp()) {{  // {MARK}: the first one at full size
		ctx.r4.s64 = ctx.r8.s32;
		ctx.r5.s64 = ctx.r7.s32;
	}}
	ctx.lr = 0x82951AD8;
''')
    declare(p)
p = owner('82951BA8')  # draws them
if f'// {MARK}: full size' not in text(p):
    once(p, '\tctx.lr = 0x82951DEC;\n', f'''\tif (Bejeweled3DialogSharp()) {{  // {MARK}: full size
		const uint32_t app = REX_LOAD_D_U32(r23.u32, -23180);
		ctx.r7.s64 = int32_t(REX_LOAD_D_U32(app, 1628));
		ctx.r8.s64 = int32_t(REX_LOAD_D_U32(app, 1632));
	}}
	ctx.lr = 0x82951DEC;
''')
    once(p, '\tctx.lr = 0x82951E4C;\n\tsub_8240C0A0(ctx, base);\n', f'''\tctx.lr = 0x82951E4C;
	if (!Bejeweled3DialogSharp()) sub_8240C0A0(ctx, base);  // {MARK}: the edge strip is for the blur only
''')
    once(p, '\tctx.lr = 0x82951E6C;\n\tsub_822C3D78(ctx, base);\n', f'''\tctx.lr = 0x82951E6C;
	sub_822C3D78(ctx, base);
	if (Bejeweled3DialogSharp()) {{  // {MARK}: no blur; the grey picture goes back as the blurred one did (829523F8..)
		ctx.r4.s64 = 1;
		ctx.r3.u64 = r21.u64;
		REX_INL(sub_82409BC0)(ctx, base);
		ctx.fpscr.disableFlushMode();
		const uint32_t app = REX_LOAD_D_U32(r22.u32, 9180);
		ctx.f13.f64 = double(REX_LOAD_D_F32(app, 2860));
		ctx.f0.f64 = double(REX_LOAD_D_F32(r29.u32, 8));
		ctx.f12.f64 = REX_FMULS(ctx.f13.f64, ctx.f0.f64);
		ctx.f11.s64 = rex::ppc::fctiwz(ctx.f12.f64);
		ctx.r4.s64 = 255;
		ctx.r5.s64 = 255;
		ctx.r6.s64 = 255;
		ctx.r7.u64 = ctx.f11.u32;
		ctx.r3.s64 = r31.s64 + 80;
		REX_INL(sub_8240F890)(ctx, base);
		ctx.r4.u64 = ctx.r3.u64;
		ctx.r3.u64 = r21.u64;
		ctx.lr = 0x82952440;
		__imp__sub_8240BB58(ctx, base);
		ctx.r4.u64 = REX_LOAD_D_U32(r30.u32, 160);
		REX_STORE_D_U32(r31.u32, 304, 0);
		REX_STORE_D_U32(r31.u32, 308, 0);
		REX_STORE_D_U32(r31.u32, 312, REX_LOAD_D_U32(ctx.r4.u32, 44));
		REX_STORE_D_U32(r31.u32, 316, REX_LOAD_D_U32(ctx.r4.u32, 48));
		ctx.r5.s64 = int64_t(REX_LOAD_D_U32(r23.u32, -23180)) + 1620;
		ctx.r6.s64 = r31.s64 + 304;
		ctx.r3.u64 = r21.u64;
		ctx.lr = 0x829524A0;
		sub_8240C0A0(ctx, base);
		ctx.r3.s64 = r31.s64 + 400;
		ctx.lr = 0x829524B0;
		sub_8240F5F0(ctx, base);
		goto loc_8295250C;
	}}
''')
    declare(p)
p = root / 'app/src/bejeweled3_frame_hooks.cpp'
if MARK not in text(p):
    # 2. the backgrounds
    once(p, 'static bool g_bg_refreshing = false;\n', f'''static bool g_bg_refreshing = false;
static uint32_t g_bj3_drawn_frames = 0;  // {MARK}: counted in Bejeweled3ParticleStatsFrame, once a drawn frame
''')
    once(p, '  struct Slot { uint32_t bg; uint32_t img; std::chrono::steady_clock::time_point last; };\n',
         '  struct Slot { uint32_t bg; uint32_t img; std::chrono::steady_clock::time_point last; uint32_t frame = 0; };\n')
    once(p, '  if (now - sl->last < std::chrono::microseconds(1000000 / fps)) return;\n  sl->last = now;\n',
         f'''  if (now - sl->last < std::chrono::microseconds(1000000 / fps)) return;
  // {MARK}: not before the third drawn frame, and no two backgrounds in neighbouring frames.
  static uint32_t any_frame = 0;
  if (sl->img && (g_bj3_drawn_frames - sl->frame < 3 || g_bj3_drawn_frames - any_frame < 2)) return;
  sl->frame = any_frame = g_bj3_drawn_frames;
  sl->last = now;
''')
    once(p, 'void Bejeweled3ParticleStatsFrame() {\n', f'void Bejeweled3ParticleStatsFrame() {{\n  ++g_bj3_drawn_frames;  // {MARK}\n')
    todo[p] = text(p).rstrip('\n') + f'''

// {MARK}: the blur behind dialogs stays (the user, 2026-12-19); nodialogblur.txt = grey only, sharp (25.0 -> 28.7 fps with Badges open).
bool Bejeweled3DialogSharp() {{
  static const bool on = [] {{ std::FILE* f = std::fopen("ux0:data/bejeweled3/nodialogblur.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }}();
  return on;
}}
'''
# 3. read-ahead
todo[root / 'sdk/src/core/bj3_readahead.h'] = (here / 'readahead_block.h').read_text()
p = root / 'sdk/src/core/filesystem_posix.cpp'
if MARK not in text(p):
    once(p, '#include <rex/string.h>\n', f'#include <rex/string.h>\n#include <new>\n#include "bj3_readahead.h"  // {MARK}\n')
    once(p, '  ~PosixFileHandle() override {\n    close(handle_);\n',
         f'''  ~PosixFileHandle() override {{
    if (ahead_size_) ahead_.Forget();  // {MARK}
    close(handle_);
''')
    once(p, '    uint8_t* const bounce = Bounce();\n    auto* out = static_cast<uint8_t*>(buffer);\n', f'''    // {MARK}
    if (ahead_.Read(AheadSize(), file_offset, buffer, buffer_length, [&](uint64_t at, uint8_t* to, size_t bytes) -> long long {{
          const auto t0 = std::chrono::steady_clock::now();
          const ssize_t got = pread(handle_, to, bytes, off_t(at));
          g_bj3_card_us += uint32_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count());
          return got;
        }})) {{
      *out_bytes_read = buffer_length;
      return true;
    }}
    uint8_t* const bounce = Bounce();
    auto* out = static_cast<uint8_t*>(buffer);
''')
    once(p, '    uint8_t* const bounce = Bounce();\n    const auto* in = static_cast<const uint8_t*>(buffer);\n',
         f'''    if (ahead_size_) ahead_.Forget();  // {MARK}
    uint8_t* const bounce = Bounce();
    const auto* in = static_cast<const uint8_t*>(buffer);
''')
    once(p, ' private:\n  int handle_ = -1;\n};\n', f''' private:
  // {MARK}: the file's size, asked for once; only files that stay as they are reach the read-ahead's minimum size.
  uint64_t AheadSize() {{
    uint64_t size = ahead_size_.load(std::memory_order_relaxed);
    if (!size) {{
      struct stat st{{}};
      size = fstat(handle_, &st) == 0 && st.st_size > 0 ? uint64_t(st.st_size) : 1;
      ahead_size_.store(size, std::memory_order_relaxed);
    }}
    return size;
  }}
  std::atomic<uint64_t> ahead_size_{{0}};
  bj3_readahead::Handle ahead_;
  int handle_ = -1;
}};
''')
for p, s in todo.items():
    if not p.exists() or p.read_text() != s:
        p.write_text(s)
        print('menus:', p.name)
