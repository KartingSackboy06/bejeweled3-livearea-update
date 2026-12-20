// bejeweled3-vita (apply_vita_fx_bake.py): baked particle effects (port/FX_BAKE.md).
// Drawing a configured effect queues a bake for each visible layer (key: definition + layer) and keeps drawing
// the layers that are not ready live. Bakes run between frames (Bejeweled3FxBakeFrame, from the per-drawn-frame hook), never inside the game's
// own drawing (a render target switch there broke the board's hyperspace capture). Stages per key:
//   1. measure: a private copy is simulated through the warm-up and all frames with sprites not drawn, recording how
//      far they reach from the effect origin (size of the cell) and how many are normal-blended (any -> not baked:
//      an opaque-black additive bake is only exact for additive particles);
//   2. bake: a render target from the game's pool (our own holder, kept), cleared to opaque black, a fresh copy
//      stepped 4 ticks per frame (25 Hz) and drawn with PIEffect::Draw into each cell (clip rect g+32..+44).
// Ready layers are drawn as additive quads (all additive, so layers baked apart add up like the live effect): the two baked frames around the effect's tick count blended (no 25 Hz
// steps), loops crossfaded into their continuation at the start (no seam).
REXCVAR_DEFINE_BOOL(bejeweled3_fx_bake, true, "Bejeweled3",
                    "Draw the power gem effects from flipbooks baked on the device instead of every particle");
REXCVAR_DEFINE_INT32(bejeweled3_bg_particle_density, 50, "Bejeweled3",
                     "Percent of the particles kept while the level background is redrawn (on top of the particle density)");
REXCVAR_DEFINE_STRING(bejeweled3_fx_bake_test, "", "Bejeweled3",
                      "Testing: also bake this PIEFFECT_* name as a loop (refused when it has normal-blended particles)");
REXCVAR_DEFINE_INT32(bejeweled3_fx_bake_budget_mb, 8, "Bejeweled3",
                     "Render target memory all baked effects may use together (the renderer's texture budget is 48 MB)");
REXCVAR_DEFINE_INT32(bejeweled3_fx_bake_frames_per_draw, 6, "Bejeweled3",
                     "Flipbook frames measured or baked per drawn frame while a new effect is being baked");
extern "C" REX_FUNC(sub_824562B8);  // PIEffect::Draw(effect, g) (localized native dispatcher)
extern uint32_t g_bj3_fx_keep_scale;
extern bool g_bj3_fx_measuring;
extern float g_bj3_fx_reach;
extern uint32_t g_bj3_fx_small_def;
extern "C" REX_FUNC(sub_82467838);  // PIEffect::Update(effect)
extern "C" REX_FUNC(sub_82462580);  // PIEffect::Duplicate(template)
extern "C" REX_FUNC(sub_82468258);  // PIEffect::~PIEffect
extern "C" REX_FUNC(sub_825DD3B8);  // operator delete
extern "C" REX_FUNC(sub_82316958);  // operator new
extern "C" REX_FUNC(sub_8243A970);  // render target pool: holder, w, h, flags, 0 -> Image*
extern "C" REX_FUNC(sub_8240A9D8);  // Graphics::FillRect(g, x, y, w, h)
extern "C" REX_FUNC(sub_82409BB0);  // Graphics::SetDrawMode(g, additive)
extern "C" REX_FUNC(sub_8240C0A0);  // Graphics::DrawImage(g, img, Rect* dest, Rect* src)
namespace {
struct FxBakeCfg {
  const char* name;
  bool loop;
  int32_t frames, xfade, warm_ticks;
  float scale;  // bake resolution relative to the effect's size on the Vita screen (user: gem effects 0.5)
  int32_t max_cell;  // largest cell edge in pixels
  uint32_t live_mask = 0;  // layers always drawn live
};
FxBakeCfg kFxBakeCfg[] = {
    // Loops: 36 frames + 4 crossfade frames = 40 cells (20 x 2 at a 64 px cell, inside 1280 x 720).
    // Effects on a gem: half the on-screen resolution (user, c18: "not noticeable"); larger effects: on-screen size.
    // Both live since 2026-12-19: their sheets were 1280 wide and lost their pictures (flame_loop_block.cpp: targets of one
    // rounded row width share a surface, 1280 is the main picture's); flame gems had no fire in the hyperspace transition.
    {"PIEFFECT_BLASTGEM", true, 36, 4, 200, 0.5f, 64, ~0u},
    // Hypercube and star gem: always live and never thinned (2026-12-19, user: the glow flashed; Vita screenshots: the loop of
    // 36 pictures went dark on all cubes at once). The whole-effect turn (the effect_turn patch) pays for it.
    {"PIEFFECT_HYPERCUBE", true, 36, 4, 200, 0.5f, 64, ~0u},
    // PIEFFECT_STARGEM: layer 0 (shared), one of layers 1..7 (gem colour lightning), layer 8 (star flare, star gem
    // only; the time gem has no layer 8). Baked per layer, so 9 bakes cover every colour of both gems.
    {"PIEFFECT_STARGEM", true, 36, 4, 200, 0.5f, 64, ~0u},
    {"PIEFFECT_FIREGEM_HYPERSPACE", false, 50, 0, 0, 1.0f, 128, ~0u},
    {"", true, 36, 4, 200, 1.0f, 128},  // test slot: bejeweled3_fx_bake_test names any PIEFFECT_* to bake as a loop
};
constexpr int kFxBakeCfgN = int(sizeof(kFxBakeCfg) / sizeof(kFxBakeCfg[0]));
// Effects drawn with fewer particles on top of bejeweled3_particle_density (mostly normal-blended, not baked).
constexpr std::pair<const char*, uint32_t> kFxThin[] = {{"PIEFFECT_GEM_LANDING_FX", 64},
    // the Balance quests: the trail from each red or blue gem to its weight, and the weights' fire and ice, with all their particles (2026-12-20)
    {"PIEFFECT_FIRE_TRAIL", 256}, {"PIEFFECT_ICE_TRAIL", 256}, {"PIEFFECT_WEIGHT_FIRE", 256}, {"PIEFFECT_WEIGHT_ICE", 256}};
uint32_t g_fx_thin_def[sizeof(kFxThin) / sizeof(kFxThin[0])];
enum : uint8_t { kBakeNone, kBakeQueued, kBakeMeasure, kBakeBaking, kBakeReady, kBakeFailed };
struct FxBake {
  uint32_t def = 0, mask = 0;
  int32_t cfg = -1;
  uint8_t state = kBakeNone, flag2902 = 0;
  float live_scale = 1.0f;  // scale of the live effect that queued the key (effect units -> game pixels)
  uint32_t holder = 0, img = 0, dup = 0;
  uint32_t proto = 0;  // copy of the live effect that queued the key: its spawn settings (frame rate etc.), not the template's
  int32_t done = 0, cols = 0, rows = 0, cell = 0;
  float size = 0.0f;                    // effect-space edge of a cell
  uint32_t m_drawn = 0, m_add = 0;     // particles seen while measuring, and how many were additive
};
FxBake g_fx_bakes[48];
uint32_t g_fx_bake_tmpl[kFxBakeCfgN];  // template per config (0 = not loaded)
uint32_t g_fx_bake_def[kFxBakeCfgN];
uint32_t g_fx_bake_frames = 0;
uint32_t g_fx_bake_bytes = 0;  // render target memory held by bakes (kept for the session)

void FxStoreF(uint8_t* base, uint32_t a, float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  BgStore32(base, a, u);
}
// Call a guest function with up to 5 integer arguments; returns r3.
uint32_t FxCall(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), uint32_t a, uint32_t b = 0,
                uint32_t c = 0, uint32_t d = 0, uint32_t e = 0) {
  ctx.r3.u64 = a; ctx.r4.u64 = b; ctx.r5.u64 = c; ctx.r6.u64 = d; ctx.r7.u64 = e;
  fn(ctx, base);
  return ctx.r3.u32;
}
uint32_t FxLayerCount(uint8_t* base, uint32_t def) {
  return std::min<uint32_t>(32, (BgLoad32(base, def + 40) - BgLoad32(base, def + 36)) / 244);
}
uint32_t FxLayerMask(uint8_t* base, uint32_t effect, uint32_t def) {
  const uint32_t n = FxLayerCount(base, def), layers = BgLoad32(base, effect + 2764);
  uint32_t m = 0;
  for (uint32_t i = 0; i < n; ++i)
    if (*::rex::memory::GuestPtr(base, layers + i * 88 + 20)) m |= 1u << i;
  return m;
}
uint32_t FxTemplateDef(uint8_t* base, const char* name) {
  for (auto [glob, str] : kFxNames) {
    if (std::strcmp(reinterpret_cast<const char*>(::rex::memory::GuestPtr(base, str)), name) != 0) continue;
    const uint32_t t = BgLoad32(base, glob);
    return t ? BgLoad32(base, t + 2760) : 0;
  }
  return 0;
}
void FxRefreshTemplates(uint8_t* base) {
  static std::string test_name;
  test_name = REXCVAR_GET(bejeweled3_fx_bake_test);
  kFxBakeCfg[kFxBakeCfgN - 1].name = test_name.c_str();
  for (size_t i = 0; i < sizeof(kFxThin) / sizeof(kFxThin[0]); ++i) g_fx_thin_def[i] = FxTemplateDef(base, kFxThin[i].first);
  g_bj3_fx_small_def = FxTemplateDef(base, "PIEFFECT_GEM_LANDING_FX");
  for (int i = 0; i < kFxBakeCfgN; ++i) {
    g_fx_bake_tmpl[i] = g_fx_bake_def[i] = 0;
    if (!kFxBakeCfg[i].name[0]) continue;
    for (auto [glob, str] : kFxNames) {
      if (std::strcmp(reinterpret_cast<const char*>(::rex::memory::GuestPtr(base, str)), kFxBakeCfg[i].name) != 0) continue;
      const uint32_t t = BgLoad32(base, glob);
      if (t) { g_fx_bake_tmpl[i] = t; g_fx_bake_def[i] = BgLoad32(base, t + 2760); }
      break;
    }
  }
}
// Guest stack frame of our own: Graphics at +128, rects at +416 / +432, colour at +448.
constexpr uint32_t kFxFrame = 512;
void FxGraphicsBegin(PPCContext& ctx, uint8_t* base, uint32_t g, uint32_t img) {
  FxCall(ctx, base, sub_8240F390, g, img);
  FxCall(ctx, base, sub_82409BD8, g, 1);
  FxCall(ctx, base, sub_82409BD0, g, 0);
}
void FxSetColor(PPCContext& ctx, uint8_t* base, uint32_t g, uint32_t col, uint32_t r, uint32_t gg, uint32_t b, uint32_t a) {
  BgStore32(base, col, r); BgStore32(base, col + 4, gg); BgStore32(base, col + 8, b); BgStore32(base, col + 12, a);
  FxCall(ctx, base, sub_8240BB58, g, col);
}
void FxSetXform(uint8_t* base, uint32_t e, float s, float tx, float ty) {
  FxStoreF(base, e + 2924, s); FxStoreF(base, e + 2928, 0.0f); FxStoreF(base, e + 2932, tx);
  FxStoreF(base, e + 2936, 0.0f); FxStoreF(base, e + 2940, s); FxStoreF(base, e + 2944, ty);
}
uint32_t FxNewCopy(PPCContext& ctx, uint8_t* base, const FxBake& b) {
  const uint32_t dup = FxCall(ctx, base, sub_82462580, b.proto ? b.proto : g_fx_bake_tmpl[b.cfg]);
  if (!dup) return 0;
  const uint32_t n = FxLayerCount(base, b.def), dl = BgLoad32(base, dup + 2764);
  for (uint32_t i = 0; i < n; ++i) *::rex::memory::GuestPtr(base, dl + i * 88 + 20) = (b.mask >> i) & 1;
  *::rex::memory::GuestPtr(base, dup + 2902) = b.flag2902;
  for (int i = 0; i < 4; ++i) BgStore32(base, dup + 2884 + 4 * i, 255);
  return dup;
}
void FxFreeCopy(PPCContext& ctx, uint8_t* base, uint32_t dup) {
  FxCall(ctx, base, sub_82468258, dup);
  FxCall(ctx, base, sub_825DD3B8, dup);
}
// Work on one key while the frame budget lasts; returns the budget left.
int32_t FxBakeWork(PPCContext& ctx, uint8_t* base, FxBake& b, int32_t budget) {
  const FxBakeCfg& c = kFxBakeCfg[b.cfg];
  const int32_t total = c.frames + (c.loop ? c.xfade : 0);
  const uint32_t frame = ctx.r1.u32 - kFxFrame, g = frame + 128, col = frame + 448;
  BgStore32(base, frame, ctx.r1.u32);
  ctx.r1.u32 = frame;
  g_bj3_fx_baking = true;
  if (b.state == kBakeQueued) {  // start measuring
    b.dup = FxNewCopy(ctx, base, b);
    if (!b.dup) { b.state = kBakeFailed; REXLOG_INFO("[fxbake] {} mask {:X}: no copy", c.name, b.mask); }
    else {
      FxSetXform(base, b.dup, 1.0f, 0.0f, 0.0f);
      for (int32_t t = 0; t < c.warm_ticks; ++t) FxCall(ctx, base, sub_82467838, b.dup);
      b.m_drawn = b.m_add = 0;
      g_bj3_fx_reach = 0.0f;
      b.done = 0;
      b.state = kBakeMeasure;
    }
  }
  while (b.state == kBakeMeasure && budget > 0) {
    --budget;
    for (int t = 0; t < 4; ++t) FxCall(ctx, base, sub_82467838, b.dup);
    FxGraphicsBegin(ctx, base, g, 0);
    Bj3FxCensusSlot* cs = Bj3FxCensusSlotFor(b.def);  // the census counts every particle, drawn or not
    const uint32_t d0 = cs->drawn, a0 = cs->additive;
    g_bj3_fx_measuring = true;
    ctx.r3.u64 = b.dup; ctx.r4.u64 = g;
    sub_824562B8(ctx, base);
    g_bj3_fx_measuring = false;
    b.m_drawn += cs->drawn - d0; b.m_add += cs->additive - a0;
    FxCall(ctx, base, sub_8240F5F0, g);
    if (++b.done < total) continue;
    FxFreeCopy(ctx, base, b.dup);
    b.dup = 0;
    const uint32_t drawn = b.m_drawn, normal = b.m_drawn - b.m_add;
    if (drawn < 8u * uint32_t(total)) {
      // Few particles (the star gem's star flare: ~3 large sprites per frame): baking saves nothing and shrinking
      // large sharp sprites into a small cell blurs them away (c18 test: the star cross vanished). Drawn live.
      b.state = kBakeFailed;
      REXLOG_INFO("[fxbake] {} mask {:X}: kept live ({} particles in {} frames)", c.name, b.mask, drawn, total);
      break;
    }
    if (normal > drawn / 50) {
      b.state = kBakeFailed;
      REXLOG_INFO("[fxbake] {} mask {:X}: not baked ({} of {} particles normal-blended)", c.name, b.mask, normal, drawn);
      break;
    }
    // Cell: the measured reach as it shows on the Vita screen (the live effect's scale, x0.75 from the game's
    // 1280 x 720 to 960 x 544) times the configured scale, at most max_cell pixels, with a 1 pixel black border so
    // filtering never pulls in the next frame. The atlas stays inside 1280 x 720: larger render targets (c18: up to
    // 2048 wide / 3024 tall) left frames outside that area uncleared, which showed as flashing boxes once per loop.
    // All bakes together stay under bejeweled3_fx_bake_budget_mb: render targets count against the renderer's 48 MB
    // texture budget, and going over it evicts the game's own textures (c18 test: a 29 MB bake garbled the UI).
    b.size = std::clamp(2.0f * g_bj3_fx_reach * 1.1f, 32.0f, 1536.0f);
    b.cell = std::clamp<int32_t>((int32_t(b.size * b.live_scale * 0.75f * c.scale) + 2 + 3) & ~3, 8, c.max_cell);
    b.cols = std::min<int32_t>(total, 1280 / b.cell);
    b.rows = (total + b.cols - 1) / b.cols;
    if (b.rows * b.cell > 720) {
      b.state = kBakeFailed;
      REXLOG_INFO("[fxbake] {} mask {:X}: not baked ({} frames do not fit 1280x720)", c.name, b.mask, total);
      break;
    }
    const uint32_t bytes = uint32_t(b.cols * b.cell) * uint32_t(b.rows * b.cell) * 4u;
    if (g_fx_bake_bytes + bytes > uint32_t(std::max(0, REXCVAR_GET(bejeweled3_fx_bake_budget_mb))) << 20) {
      b.state = kBakeFailed;
      REXLOG_INFO("[fxbake] {} mask {:X}: not baked (needs {} KB, {} KB of the bake budget used)", c.name, b.mask,
                  bytes >> 10, g_fx_bake_bytes >> 10);
      break;
    }
    g_fx_bake_bytes += bytes;
    b.holder = FxCall(ctx, base, sub_82316958, 16);
    for (int i = 0; i < 4; ++i) BgStore32(base, b.holder + 4 * i, 0);
    b.img = FxCall(ctx, base, sub_8243A970, b.holder, uint32_t(b.cols * b.cell), uint32_t(b.rows * b.cell), 0, 0);
    b.dup = b.img ? FxNewCopy(ctx, base, b) : 0;
    if (!b.img || !b.dup) {
      b.state = kBakeFailed;
      REXLOG_INFO("[fxbake] {} mask {:X}: no render target or copy (img {:08X} copy {:08X})", c.name, b.mask, b.img, b.dup);
      break;
    }
    FxGraphicsBegin(ctx, base, g, b.img);
    FxCall(ctx, base, sub_82409BB0, g, 0);
    FxSetColor(ctx, base, g, col, 0, 0, 0, 255);
    FxCall(ctx, base, sub_8240A9D8, g, 0, 0, uint32_t(b.cols * b.cell), uint32_t(b.rows * b.cell));
    FxCall(ctx, base, sub_8240F5F0, g);
    for (int32_t t = 0; t < c.warm_ticks; ++t) FxCall(ctx, base, sub_82467838, b.dup);
    REXLOG_INFO("[fxbake] {} mask {:X}: {} particles, all additive; reach {:.0f}; live scale {:.2f}; baking {} frames into {}x{} "
                "(cell {}); bakes hold {} KB", c.name, b.mask, drawn, g_bj3_fx_reach, b.live_scale, total, b.cols * b.cell, b.rows * b.cell,
                b.cell, g_fx_bake_bytes >> 10);
    b.done = 0;
    b.state = kBakeBaking;
  }
  while (b.state == kBakeBaking && budget > 0) {
    --budget;
    for (int t = 0; t < 4; ++t) FxCall(ctx, base, sub_82467838, b.dup);
    const int32_t cx = (b.done % b.cols) * b.cell, cy = (b.done / b.cols) * b.cell;
    const int32_t in = b.cell - 2;  // inside the 1 pixel border
    FxSetXform(base, b.dup, float(in) / b.size, float(cx) + 0.5f * float(b.cell), float(cy) + 0.5f * float(b.cell));
    FxGraphicsBegin(ctx, base, g, b.img);
    BgStore32(base, g + 32, uint32_t(cx + 1)); BgStore32(base, g + 36, uint32_t(cy + 1));
    BgStore32(base, g + 40, uint32_t(in)); BgStore32(base, g + 44, uint32_t(in));
    ctx.r3.u64 = b.dup; ctx.r4.u64 = g;
    sub_824562B8(ctx, base);
    FxCall(ctx, base, sub_8240F5F0, g);
    if (++b.done < total) continue;
    FxFreeCopy(ctx, base, b.dup);
    b.dup = 0;
    b.state = kBakeReady;
    REXLOG_INFO("[fxbake] {} mask {:X}: ready", c.name, b.mask);
  }
  if ((b.state == kBakeReady || b.state == kBakeFailed) && b.proto) {
    FxFreeCopy(ctx, base, b.proto);
    b.proto = 0;
  }
  g_bj3_fx_baking = false;
  ctx.r1.u32 = BgLoad32(base, frame);
  return budget;
}
// Draw one cell of a ready bake at the live effect, additive, with weight w (0..1) on the effect colour alpha.
void FxDrawCell(PPCContext& ctx, uint8_t* base, const FxBake& b, uint32_t live, uint32_t g, uint32_t frame, int32_t k, float w) {
  const float m00 = FxLoadF(base, live + 2924), m10 = FxLoadF(base, live + 2936);
  const float m01 = FxLoadF(base, live + 2928), m11 = FxLoadF(base, live + 2940);
  const float sx = std::sqrt(m00 * m00 + m10 * m10), sy = std::sqrt(m01 * m01 + m11 * m11);
  const float tx = FxLoadF(base, live + 2932), ty = FxLoadF(base, live + 2944);
  const float dw = b.size * sx, dh = b.size * sy;
  const uint32_t col = frame + 448, dst = frame + 416, src = frame + 432;
  const uint32_t a = uint32_t(std::clamp(float(int32_t(BgLoad32(base, live + 2896))) * w + 0.5f, 0.0f, 255.0f));
  if (a == 0) return;
  FxSetColor(ctx, base, g, col, BgLoad32(base, live + 2884), BgLoad32(base, live + 2888), BgLoad32(base, live + 2892), a);
  BgStore32(base, dst, uint32_t(int32_t(std::floor(tx - 0.5f * dw + 0.5f))));
  BgStore32(base, dst + 4, uint32_t(int32_t(std::floor(ty - 0.5f * dh + 0.5f))));
  BgStore32(base, dst + 8, uint32_t(int32_t(dw + 0.5f)));
  BgStore32(base, dst + 12, uint32_t(int32_t(dh + 0.5f)));
  BgStore32(base, src, uint32_t((k % b.cols) * b.cell + 1));
  BgStore32(base, src + 4, uint32_t((k / b.cols) * b.cell + 1));
  BgStore32(base, src + 8, uint32_t(b.cell - 2));
  BgStore32(base, src + 12, uint32_t(b.cell - 2));
  FxCall(ctx, base, sub_8240C0A0, g, b.img, dst, src);
}
// Draw the ready layer bakes of one live effect: per bake the two baked frames around the effect's tick count are
// blended (no 25 Hz steps), and loops crossfade their first xfade frames with the continuation baked after the end.
void FxDrawBaked(PPCContext& ctx, uint8_t* base, FxBake* const* parts, int32_t n, uint32_t live, uint32_t g) {
  const int32_t ticks = int32_t(BgLoad32(base, live + 2812));
  const uint32_t frame = ctx.r1.u32 - kFxFrame;
  BgStore32(base, frame, ctx.r1.u32);
  ctx.r1.u32 = frame;
  uint32_t saved[4];
  for (int i = 0; i < 4; ++i) saved[i] = BgLoad32(base, g + 80 + 4 * i);
  const uint32_t saved_mode = BgLoad32(base, g + 100);
  uint8_t* const colorize = ::rex::memory::GuestPtr(base, g + 104);
  const uint8_t saved_colorize = *colorize;
  *colorize = 1;
  FxCall(ctx, base, sub_82409BB0, g, 1);
  for (int32_t p = 0; p < n; ++p) {
    const FxBake& b = *parts[p];
    const FxBakeCfg& c = kFxBakeCfg[b.cfg];
    const int32_t total = c.frames + (c.loop ? c.xfade : 0);
    const int32_t t4 = c.loop ? ticks % (4 * c.frames) : std::max(0, ticks - c.warm_ticks);
    if (!c.loop && t4 / 4 >= c.frames) continue;  // a one-shot past its baked life draws nothing
    const int32_t ka = t4 / 4, kb = std::min(ka + 1, total - 1);
    const float f = float(t4 % 4) / 4.0f;
    float wa = 1.0f - f, wb = f, wc = 0.0f, wd = 0.0f;
    int32_t kc = -1, kd = -1;
    if (c.loop && ka < c.xfade) {
      const float x = (float(ka) + f) / float(c.xfade);  // 0 at the loop start -> 1 after xfade frames
      kc = c.frames + ka; kd = std::min(c.frames + ka + 1, total - 1);
      wc = wa * (1.0f - x); wd = wb * (1.0f - x);
      wa *= x; wb *= x;
    }
    if (kb == ka) { wa += wb; wb = 0.0f; }
    if (wa > 0.0f) FxDrawCell(ctx, base, b, live, g, frame, ka, wa);
    if (wb > 0.0f) FxDrawCell(ctx, base, b, live, g, frame, kb, wb);
    if (wc > 0.0f) FxDrawCell(ctx, base, b, live, g, frame, kc, wc);
    if (wd > 0.0f) FxDrawCell(ctx, base, b, live, g, frame, kd, wd);
  }
  FxCall(ctx, base, sub_82409BB0, g, saved_mode);
  FxSetColor(ctx, base, g, frame + 448, saved[0], saved[1], saved[2], saved[3]);
  *colorize = saved_colorize;
  ctx.r1.u32 = BgLoad32(base, frame);
}
}  // namespace
// Per drawn frame, before the game's update and drawing: refresh the template table, then bake queued keys.
void Bejeweled3FxBakeFrame(PPCContext& ctx, uint8_t* base) {
  if (g_fx_bake_frames++ % 60 == 0) FxRefreshTemplates(base);
  int32_t budget = std::max(0, REXCVAR_GET(bejeweled3_fx_bake_frames_per_draw));
  if (!budget) return;
  const PPCRegister r1 = ctx.r1, r3 = ctx.r3, r4 = ctx.r4, r5 = ctx.r5, r6 = ctx.r6, r7 = ctx.r7, r8 = ctx.r8;
  const uint64_t lr = ctx.lr;
  for (auto& b : g_fx_bakes) {
    if (budget <= 0) break;
    if (b.state == kBakeQueued || b.state == kBakeMeasure || b.state == kBakeBaking) budget = FxBakeWork(ctx, base, b, budget);
  }
  ctx.r1 = r1; ctx.r3 = r3; ctx.r4 = r4; ctx.r5 = r5; ctx.r6 = r6; ctx.r7 = r7; ctx.r8 = r8;
  ctx.lr = lr;
}
// Every PIEffect::Draw call site comes here (see apply_vita_fx_bake.py).
void Bejeweled3FxDraw(PPCContext& ctx, uint8_t* base) {
  const uint32_t live = ctx.r3.u32, g = ctx.r4.u32;
  if (!REXCVAR_GET(bejeweled3_fx_bake) || g_bj3_fx_baking || !live || !g) { sub_824562B8(ctx, base); return; }
  const uint32_t def = BgLoad32(base, live + 2760);
  int32_t cfg = -1;
  for (int i = 0; i < kFxBakeCfgN; ++i)
    if (g_fx_bake_def[i] && g_fx_bake_def[i] == def) { cfg = i; break; }
  if (cfg < 0) {
    uint32_t scale = 128;
    if (g_bg_refreshing) scale = uint32_t(std::clamp<int32_t>(REXCVAR_GET(bejeweled3_bg_particle_density), 0, 100)) * 128u / 100u;
    for (size_t i = 0; i < sizeof(kFxThin) / sizeof(kFxThin[0]); ++i)
      if (g_fx_thin_def[i] == def) scale = scale * kFxThin[i].second >> 7;
    g_bj3_fx_keep_scale = scale;
    sub_824562B8(ctx, base);
    g_bj3_fx_keep_scale = 128;
    return;
  }
  if (kFxBakeCfg[cfg].live_mask == ~0u) {
    g_bj3_fx_keep_scale = 12800;  // every particle, whatever the density
    sub_824562B8(ctx, base);
    g_bj3_fx_keep_scale = 128;
    return;
  }
  // Bakes are per layer (key: definition + one layer), so effects that differ only in which layers are visible
  // (the star gem's colours, star gem vs time gem) share them. Layers whose bake is not ready (queued, being baked,
  // refused, lost) are drawn live by hiding the baked ones for that one PIEffect::Draw (it skips layers whose
  // visible byte +20 is clear).
  const uint64_t lr = ctx.lr;  // PIEffect::Duplicate below and the baked draws change it
  const uint32_t mask = FxLayerMask(base, live, def);
  FxBake* parts[8];
  int32_t n = 0;
  uint32_t baked = 0;
  for (uint32_t bits = mask & ~kFxBakeCfg[cfg].live_mask; bits && n < 8; bits &= bits - 1) {
    const uint32_t bit = bits & (0u - bits);
    FxBake* b = nullptr;
    for (auto& e : g_fx_bakes)
      if (e.state != kBakeNone && e.def == def && e.mask == bit) { b = &e; break; }
    if (!b) {
      for (auto& e : g_fx_bakes) if (e.state == kBakeNone) { b = &e; break; }
      if (!b) continue;
      *b = FxBake{};
      b->def = def; b->mask = bit; b->cfg = cfg; b->state = kBakeQueued;
      b->flag2902 = *::rex::memory::GuestPtr(base, live + 2902);
      const float m00 = FxLoadF(base, live + 2924), m10 = FxLoadF(base, live + 2936);
      const float ls = std::sqrt(m00 * m00 + m10 * m10);
      b->live_scale = std::isfinite(ls) && ls > 0.01f ? std::min(ls, 4.0f) : 1.0f;
      // The spawner may change the instance's settings after copying the template (checked in c18: equal for the
      // gem effects), so the bake copies this live instance (PIEffect::Duplicate: settings, fresh particles).
      b->proto = FxCall(ctx, base, sub_82462580, live);
    }
    if (b->state == kBakeReady && *::rex::memory::GuestPtr(base, b->img + 8)) { parts[n++] = b; baked |= bit; }
  }
  if (n) FxDrawBaked(ctx, base, parts, n, live, g);
  if (mask & ~baked) {
    const uint32_t layers = BgLoad32(base, live + 2764);
    for (uint32_t bits = baked; bits; bits &= bits - 1)
      *::rex::memory::GuestPtr(base, layers + uint32_t(__builtin_ctz(bits)) * 88 + 20) = 0;
    ctx.r3.u64 = live; ctx.r4.u64 = g;
    sub_824562B8(ctx, base);
    for (uint32_t bits = baked; bits; bits &= bits - 1)
      *::rex::memory::GuestPtr(base, layers + uint32_t(__builtin_ctz(bits)) * 88 + 20) = 1;
  }
  ctx.lr = lr;
}
