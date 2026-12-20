#!/usr/bin/env python3
"""Particle sprites grouped by image within one emitter draw (c19e, PERF_PLAN.md step 1).

Measured (c19d draw census, Lightning, 333 MHz): ~150 of ~200 DrawPrimitiveUP calls a frame were batch flushes from
one PIEffect (an unnamed 8-emitter effect, ~133 sprites a frame) whose particles alternate between two 32x32 images:
the game's sprite batcher (image slot 18, sub_82566510) flushes whenever the bound texture changes, so every ~3 quads
became a draw, at ~0.25 ms of render-thread work each, with the main thread waiting on it.

Change: during one emitter draw (sub_82454FF0, wrapped at its two call sites in the layer draw sub_82455630), sprites
using the emitter's first image are drawn at once; sprites using other images are recorded (image, the 40-byte
transform, the source rect, f1/f2, the Graphics colour/mode bytes +80..+107) and replayed after the emitter, grouped
by image (stable order within an image). An emitter with two images then costs two batches instead of dozens.

Exactness: additive emitters are exact (addition is order-independent); normal-blended ones can change the stacking
order of overlapping particles of different images (visual-only, allowed for particles: OPTIMIZATION_RULES.md).
cvar bejeweled3_particle_group_images (default true) for A/B. At most 2048 recorded sprites per emitter draw (beyond
that they draw at once). Idempotent."""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_particle_group.py'

p = root / 'src/cpu/bejeweled3_hot_prelude.h'
s = p.read_text()
if MARK not in s:
    s += f'''
// {MARK}: a particle sprite (sub_8240C508 arguments in ctx) drawn now or recorded for after the emitter
void Bj3FxSprite(PPCContext& ctx, uint8_t* base);
void Bj3FxEmitterBegin();
void Bj3FxEmitterEnd(PPCContext& ctx, uint8_t* base);
'''
    p.write_text(s); print('particle_group: prelude')

h = root / 'generated/hot/n_82454FF0.h'
s = h.read_text()
if MARK not in s:
    a = 'Bj3FxSizeOk(base, ctx.r5.u32, ctx.r6.u32, r28.u32, r30.u32)) sub_8240C508(ctx, base);'
    if s.count(a) != 1: sys.exit('particle_group: sprite call not found once (apply_vita_particle_size_guard.py first)')
    s = s.replace(a, a.replace('sub_8240C508(ctx, base);', f'Bj3FxSprite(ctx, base); /* {MARK} */'))
    h.write_text(s); print('particle_group: n_82454FF0')

h = root / 'generated/hot/n_82455630.h'
s = h.read_text()
if MARK not in s:
    a = 'sub_82454FF0(ctx, base); BEJEWELED3_SYNC_IN();'
    if s.count(a) != 2: sys.exit('particle_group: emitter draw calls not found twice')
    s = s.replace(a, f'Bj3FxEmitterBegin(); sub_82454FF0(ctx, base); Bj3FxEmitterEnd(ctx, base); /* {MARK} */ BEJEWELED3_SYNC_IN();')
    h.write_text(s); print('particle_group: n_82455630')

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s += r'''
// bejeweled3-vita (apply_vita_particle_group.py): particle sprites grouped by image within an emitter draw.
REXCVAR_DEFINE_BOOL(bejeweled3_particle_group_images, true, "Bejeweled3",
                    "Draw an emitter's particles grouped by image (fewer batch flushes; may reorder overlapping particles)");
extern "C" REX_FUNC(sub_8240C508);  // the particle sprite: (g, image, transform, rect, f1, f2)
namespace {
struct FxRec {
  uint32_t img;
  uint8_t xf[40];
  uint8_t rect[16];
  uint8_t gs[28];  // Graphics +80..+107: colour, font, draw mode, colorize
  double f1, f2;
};
std::vector<FxRec> g_fx_recs;
uint32_t g_fx_primary = 0, g_fx_g = 0;
int g_fx_depth = 0;
uint64_t g_fx_deferred = 0, g_fx_direct = 0;
}  // namespace
void Bj3FxEmitterBegin() {
  if (g_fx_depth++ == 0) { g_fx_primary = 0; g_fx_g = 0; g_fx_recs.clear(); }
}
void Bj3FxSprite(PPCContext& ctx, uint8_t* base) {
  const uint32_t img = ctx.r4.u32;
  if (g_fx_depth != 1 || !REXCVAR_GET(bejeweled3_particle_group_images) || g_fx_recs.size() >= 2048 ||
      (g_fx_g && g_fx_g != ctx.r3.u32)) {
    ++g_fx_direct;
    sub_8240C508(ctx, base);
    return;
  }
  if (!g_fx_primary) { g_fx_primary = img; g_fx_g = ctx.r3.u32; }
  if (img == g_fx_primary) { ++g_fx_direct; sub_8240C508(ctx, base); return; }
  FxRec r;
  r.img = img;
  std::memcpy(r.xf, ::rex::memory::GuestPtr(base, ctx.r5.u32), sizeof(r.xf));
  std::memcpy(r.rect, ::rex::memory::GuestPtr(base, ctx.r6.u32), sizeof(r.rect));
  std::memcpy(r.gs, ::rex::memory::GuestPtr(base, ctx.r3.u32 + 80), sizeof(r.gs));
  r.f1 = ctx.f1.f64; r.f2 = ctx.f2.f64;
  g_fx_recs.push_back(r);
  ++g_fx_deferred;
}
void Bj3FxEmitterEnd(PPCContext& ctx, uint8_t* base) {
  static uint32_t ends = 0;
  if (g_fx_depth == 1 && ++ends % 20000 == 0)
    REXLOG_INFO("[particles] particle grouping: {} sprites drawn directly, {} deferred and drawn grouped by image",
                g_fx_direct, g_fx_deferred);
  if (--g_fx_depth != 0 || g_fx_recs.empty()) return;
  const PPCContext saved = ctx;  // the caller continues with its registers as the emitter draw left them
  std::stable_sort(g_fx_recs.begin(), g_fx_recs.end(), [](const FxRec& a, const FxRec& b) { return a.img < b.img; });
  const uint32_t g = g_fx_g;
  uint8_t gs_end[28];
  std::memcpy(gs_end, ::rex::memory::GuestPtr(base, g + 80), sizeof(gs_end));
  // A guest frame of our own below the caller's stack: transform at +48, rect at +96.
  const uint32_t frame = (ctx.r1.u32 - 160) & ~15u;
  BgStore32(base, frame, ctx.r1.u32);
  ctx.r1.u32 = frame;
  for (const FxRec& r : g_fx_recs) {
    std::memcpy(::rex::memory::GuestPtr(base, frame + 48), r.xf, sizeof(r.xf));
    std::memcpy(::rex::memory::GuestPtr(base, frame + 96), r.rect, sizeof(r.rect));
    std::memcpy(::rex::memory::GuestPtr(base, g + 80), r.gs, sizeof(r.gs));
    ctx.r3.u64 = g; ctx.r4.u64 = r.img; ctx.r5.u64 = frame + 48; ctx.r6.u64 = frame + 96;
    ctx.f1.f64 = r.f1; ctx.f2.f64 = r.f2;
    sub_8240C508(ctx, base);
  }
  std::memcpy(::rex::memory::GuestPtr(base, g + 80), gs_end, sizeof(gs_end));
  g_fx_recs.clear();
  ctx = saved;
}
'''
    g.write_text(s); print('particle_group: frame_hooks')
