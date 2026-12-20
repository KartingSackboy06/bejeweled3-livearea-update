
// bejeweled3-vita (apply_vita_fx_share.py, 2026-12-19): the glow of hypercubes, star gems and time gems, recorded once.
// A private copy of the effect runs a few seconds, then 15 pictures of it (8 updates apart, every particle) go into a sheet;
// the first 5 are blended with what would have followed the last one, so the loop of 1.2 s has no jump. Every gem shows the
// sheet, starting elsewhere in the loop and mirrored differently, two pictures blended. Nothing is simulated per gem.
// The star's cross is not a picture: it is one sprite of the game three times, the same again every 70 updates. Its sprites
// are written down for one round and drawn for every star gem on top of it, as sharp as the game's.
// A gem uses its own effect until the recording is there (blended over), and again once the gem is gone: it ends as before.
// Sheets: one for the hypercube, one for each gem shape with a star or time gem, made when the first such gem appears.
// Off: ux0:data/bejeweled3/nofxshare.txt (every gem its own live effect).
// Slower and dimmer than the game's (user, 2026-12-19: "too fast", "too bright"): glowspeed.txt = percent of the game's speed, also for
// the flames (default 50); glowlevel.txt = percent of the glow's light, not of the cross (default 50).
void (*g_bj3_fx_capture)(const uint32_t* rect, uint32_t image, uint32_t mode, const int32_t* colour, const float* m) = nullptr;
namespace {
// layers; mirrors 1: left-right, 2: also upside down; own: where the template is, for effects shown at the game's speed and brightness
struct FxShareCfg { const char* name; uint32_t glow, cross, mirrors, own; };
constexpr FxShareCfg kFxShareCfg[] = {
    {"PIEFFECT_HYPERCUBE", ~0u, 0, 3, 0},
    {"PIEFFECT_STARGEM", 0xFEu, 0x100u, 1, 0},  // layers 1..7: lightning along the outline of the gem's shape; layer 8: the cross
    {"PIEFFECT_CRYSTALBALL", ~0u, 0, 3, 0x82FAE060u},  // the menus' crystal balls (829FE298 / 829FEE20)
    {"PIEFFECT_CRYSTALRAYS", ~0u, 0, 3, 0x82FAD5E4u},
};
uint32_t FxPercent(const char* file, uint32_t normal) {
  unsigned n = normal;
  if (std::FILE* f = std::fopen(file, "rb")) { if (std::fscanf(f, "%u", &n) != 1) n = normal; std::fclose(f); }
  return std::clamp(n, 5u, 200u);
}
uint32_t FxPlaySpeed() { static const uint32_t n = FxPercent("ux0:data/bejeweled3/glowspeed.txt", 50); return n; }
float FxGlowLevel() { static const float n = float(FxPercent("ux0:data/bejeweled3/glowlevel.txt", 50)) / 100.0f; return n; }
constexpr int kFxShareCfgN = int(sizeof(kFxShareCfg) / sizeof(kFxShareCfg[0]));
// The sheets have the size of the flames' (flame_loop_block.cpp: at most 320 wide, all of one size, drawn whole in one go).
constexpr int32_t kFxCols = 3, kFxRows = 5, kFxCellW = 96, kFxCellH = 104, kFxPx = 94;
constexpr int32_t kFxPics = kFxCols * kFxRows, kFxStep = 8, kFxBlend = 5, kFxLoop = kFxPics * kFxStep;
constexpr int32_t kFxRound = 70, kFxCrossWarm = 350, kFxGlowWarm = 50;  // updates; updates; steps of 4 updates
constexpr uint32_t kFxFade = 40;
struct FxCrossSprite { uint32_t rect[4], image, mode; int32_t colour[4]; float m[6]; };
struct FxLoop {
  uint32_t def = 0, mask = 0, dup = 0, img = 0, holder = 0;  // def 0: free (it keeps its picture)
  bool cross = false, ready = false;
  int32_t warm = 0;
  float size = 0.0f;  // the edge of a picture in effect units
  std::vector<FxCrossSprite> round[kFxRound];
};
struct FxUser { uint32_t fx = 0, all = 0, age = 0, seen = 0, phase = 0, flip = 0; int32_t glow = -1, cross = -1; };
FxLoop g_fx_loops[12];
FxUser g_fx_users[256];  // by address; 64 gems at most
uint32_t g_fx_share_def[kFxShareCfgN];
uint32_t g_fx_share_frames = 0, g_fx_share_leader = 0, g_fx_share_clock = 0;  // the clock: updates, counted on one effect
bool g_fx_share_led = false;
std::vector<FxCrossSprite>* g_fx_cross_into = nullptr;
float g_fx_extent = 0.0f;

bool FxShareOn() {
  static const bool off = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/nofxshare.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
  return !off && REXCVAR_GET(bejeweled3_fx_bake);
}
FxUser* FxShareFind(uint32_t fx, bool make) {
  const uint32_t at = (fx * 2654435761u) >> 24;
  FxUser* empty = nullptr;
  for (uint32_t i = 0; i < 16; ++i) {
    FxUser& u = g_fx_users[(at + i) & 255];
    if (u.fx == fx) return &u;
    if (!u.fx && !empty) empty = &u;
  }
  if (!make || !empty) return nullptr;
  *empty = FxUser{};
  empty->fx = fx;
  return empty;
}
int FxShareKind(uint32_t def) {
  for (int i = 0; i < kFxShareCfgN; ++i) if (g_fx_share_def[i] && g_fx_share_def[i] == def) return i;
  return -1;
}
void FxSpriteSeen(const uint32_t* rect, uint32_t image, uint32_t mode, const int32_t* colour, const float* m) {
  if (g_fx_cross_into) {
    FxCrossSprite s;
    for (int i = 0; i < 4; ++i) { s.rect[i] = rect[i]; s.colour[i] = colour[i]; }
    for (int i = 0; i < 6; ++i) s.m[i] = m[i];
    s.image = image; s.mode = mode;
    g_fx_cross_into->push_back(s);
    return;
  }
  const float w = 0.5f * float(int32_t(rect[2])), h = 0.5f * float(int32_t(rect[3]));
  const float x = std::fabs(m[2]) + std::fabs(m[0]) * w + std::fabs(m[1]) * h, y = std::fabs(m[5]) + std::fabs(m[3]) * w + std::fabs(m[4]) * h;
  if (x < 4096.0f && y < 4096.0f) g_fx_extent = std::max(g_fx_extent, std::max(x, y));
}
void FxLoopDrop(PPCContext& ctx, uint8_t* base, int32_t i, bool free) {
  FxLoop& l = g_fx_loops[i];
  for (FxUser& u : g_fx_users) if (u.fx && (u.glow == i || u.cross == i)) u = FxUser{};
  if (free && l.dup) FxFreeCopy(ctx, base, l.dup);
  const uint32_t img = l.img, holder = l.holder;
  l = FxLoop{};
  l.img = img; l.holder = holder;
}
// The recording of these layers, started if there is none; -1 while it is not ready.
int32_t FxLoopFor(PPCContext& ctx, uint8_t* base, uint32_t fx, uint32_t def, uint32_t mask, bool cross) {
  int32_t room = -1;
  for (int32_t i = 0; i < int32_t(std::size(g_fx_loops)); ++i) {
    FxLoop& l = g_fx_loops[i];
    if (!l.def) { if (room < 0 || (!cross && l.img)) room = i; continue; }
    if (l.def == def && l.mask == mask) return l.ready ? i : -1;
  }
  if (room < 0) return -1;
  FxLoop& l = g_fx_loops[room];
  const PPCContext saved = ctx;
  const uint32_t frame = ctx.r1.u32 - kFxFrame;
  BgStore32(base, frame, ctx.r1.u32);
  ctx.r1.u32 = frame;
  l.dup = FxCall(ctx, base, sub_82462580, fx);  // PIEffect::Duplicate: the settings, no particles yet
  ctx = saved;
  if (!l.dup) return -1;
  l.def = def; l.mask = mask; l.cross = cross;
  const uint32_t n = FxLayerCount(base, def), layers = BgLoad32(base, l.dup + 2764);
  for (uint32_t i = 0; i < n; ++i) *::rex::memory::GuestPtr(base, layers + i * 88 + 20) = (mask >> i) & 1;
  *::rex::memory::GuestPtr(base, l.dup + 2902) = *::rex::memory::GuestPtr(base, fx + 2902);
  for (int i = 0; i < 4; ++i) BgStore32(base, l.dup + 2884 + 4 * i, 255);
  FxSetXform(base, l.dup, 1.0f, 0.0f, 0.0f);
  return -1;
}
void FxShareStep(PPCContext& ctx, uint8_t* base, uint32_t dup, uint32_t steps) {  // one update as long as `steps` updates
  const uint32_t rate = BgLoad32(base, dup + 2880);
  FxStoreF(base, dup + 2880, FxLoadF(base, dup + 2880) * float(steps));
  g_fx_whole_turn = true;
  FxCall(ctx, base, sub_82467838, dup);
  g_fx_whole_turn = false;
  BgStore32(base, dup + 2880, rate);
}
void FxLook(PPCContext& ctx, uint8_t* base, uint32_t g, uint32_t dup) {  // the effect's sprites go to FxSpriteSeen, not to a picture
  FxGraphicsBegin(ctx, base, g, 0);
  g_bj3_fx_capture = FxSpriteSeen;
  ctx.r3.u64 = dup; ctx.r4.u64 = g;
  sub_824562B8(ctx, base);
  g_bj3_fx_capture = nullptr;
  FxCall(ctx, base, sub_8240F5F0, g);
}
void FxRecordCross(PPCContext& ctx, uint8_t* base, uint32_t g, FxLoop& l) {
  size_t most = 0;
  for (auto& r : l.round) {
    r.clear();
    g_fx_cross_into = &r;
    FxLook(ctx, base, g, l.dup);
    g_fx_cross_into = nullptr;
    FxShareStep(ctx, base, l.dup, 1);
    most = std::max(most, r.size());
  }
  std::vector<FxCrossSprite> again;  // the next round must begin like this one
  g_fx_cross_into = &again;
  FxLook(ctx, base, g, l.dup);
  g_fx_cross_into = nullptr;
  float off = again.size() == l.round[0].size() ? 0.0f : 999.0f;
  for (size_t i = 0; i < again.size() && off < 999.0f; ++i) off = std::max(off, std::fabs(again[i].m[0] - l.round[0][i].m[0]) * float(again[i].rect[2]));
  l.ready = most > 0;
  REXLOG_INFO("[fxloop] cross: at most {} sprites, the next round begins {:.2f} units off", most, off);
}
void FxRecordGlow(PPCContext& ctx, uint8_t* base, uint32_t frame, FxLoop& l) {
  const uint32_t g = frame + 128;
  if (!l.img) {
    l.holder = FxCall(ctx, base, sub_82316958, 16);
    for (int i = 0; i < 4; ++i) BgStore32(base, l.holder + 4 * i, 0);
    l.img = FxCall(ctx, base, sub_8243A970, l.holder, kFxCols * kFxCellW, kFxRows * kFxCellH, 0, 0);
    if (!l.img) return;
  }
  const auto t0 = std::chrono::steady_clock::now();
  FxGraphicsBegin(ctx, base, g, l.img);
  FxCall(ctx, base, sub_82409BB0, g, 0);
  FxSetColor(ctx, base, g, frame + 448, 0, 0, 0, 255);
  FxCall(ctx, base, sub_8240A9D8, g, 0, 0, kFxCols * kFxCellW, kFxRows * kFxCellH);
  for (int32_t i = 0; i < kFxPics + kFxBlend; ++i) {
    FxShareStep(ctx, base, l.dup, kFxStep / 2);
    FxShareStep(ctx, base, l.dup, kFxStep / 2);
    const int32_t pic = i % kFxPics;
    const int32_t alpha = i < kFxBlend ? 255 * i / kFxBlend : i < kFxPics ? 255 : 255 - 255 * pic / kFxBlend;
    if (alpha <= 0) continue;
    const int32_t cx = pic % kFxCols * kFxCellW, cy = pic / kFxCols * kFxCellH;
    BgStore32(base, g + 32, uint32_t(cx + 1)); BgStore32(base, g + 36, uint32_t(cy + 1));  // a black edge of 1 pixel
    BgStore32(base, g + 40, uint32_t(kFxPx)); BgStore32(base, g + 44, uint32_t(kFxPx));
    const float half = 1.0f + 0.5f * float(kFxPx);
    FxSetXform(base, l.dup, float(kFxPx) / l.size, float(cx) + half, float(cy) + half);
    BgStore32(base, l.dup + 2896, uint32_t(alpha));
    ctx.r3.u64 = l.dup; ctx.r4.u64 = g;
    sub_824562B8(ctx, base);
  }
  FxCall(ctx, base, sub_8240F5F0, g);
  l.ready = true;
  REXLOG_INFO("[fxloop] layers {:X}: {:.0f} units across, recorded in {} us", l.mask, l.size,
              int64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count()));
}
}  // namespace

// Between frames (after Bejeweled3FxBakeFrame): recordings under way.
void Bejeweled3FxShareFrame(PPCContext& ctx, uint8_t* base) {
  if (g_fx_share_frames++ % 60 == 0)
    for (int i = 0; i < kFxShareCfgN; ++i) {
      const uint32_t own = kFxShareCfg[i].own ? BgLoad32(base, kFxShareCfg[i].own) : 0;
      const uint32_t def = kFxShareCfg[i].own ? (own ? BgLoad32(base, own + 2760) : 0) : FxTemplateDef(base, kFxShareCfg[i].name);
      if (g_fx_share_def[i] && def != g_fx_share_def[i])  // the game unloaded the effect: its copies must not be touched again
        for (int32_t k = 0; k < int32_t(std::size(g_fx_loops)); ++k) if (g_fx_loops[k].def == g_fx_share_def[i]) FxLoopDrop(ctx, base, k, false);
      g_fx_share_def[i] = def;
    }
  if (!FxShareOn()) return;
  for (FxUser& u : g_fx_users)
    if (u.fx && g_fx_share_clock - u.seen > 100) u = FxUser{};  // removed with its board
  if (!g_fx_share_led) g_fx_share_leader = 0;  // it ended: another one counts from now on
  g_fx_share_led = false;
  const PPCContext saved = ctx;
  const uint32_t frame = ctx.r1.u32 - kFxFrame, g = frame + 128;
  BgStore32(base, frame, ctx.r1.u32);
  ctx.r1.u32 = frame;
  g_bj3_fx_baking = true;  // every particle
  bool drawn = false;
  for (int32_t i = 0; i < int32_t(std::size(g_fx_loops)); ++i) {
    FxLoop& l = g_fx_loops[i];
    if (!l.def) continue;
    if (l.ready) {
      if (!l.cross && !*::rex::memory::GuestPtr(base, l.img + 8)) FxLoopDrop(ctx, base, i, true);  // the picture was lost
      continue;
    }
    if (l.warm < (l.cross ? kFxCrossWarm : kFxGlowWarm)) {
      for (int k = 0; k < (l.cross ? 12 : 3); ++k, ++l.warm) {
        FxShareStep(ctx, base, l.dup, l.cross ? 1 : 4);
        if (l.cross || l.warm < 10) continue;
        g_fx_extent = 0.5f * l.size;
        FxLook(ctx, base, g, l.dup);
        l.size = 2.0f * g_fx_extent;
      }
      continue;
    }
    if (l.cross) {
      FxRecordCross(ctx, base, g, l);
    } else {
      if (drawn || g_fx_share_frames % 6 != 3) continue;  // one sheet a frame, not together with the flames'
      drawn = true;
      l.size = std::clamp(l.size * 1.02f, 16.0f, 1536.0f);
      FxRecordGlow(ctx, base, frame, l);
    }
    if (l.ready) { FxFreeCopy(ctx, base, l.dup); l.dup = 0; }
  }
  g_bj3_fx_baking = false;
  ctx = saved;
}

// The board's effect objects (829D8660), in front of the update: object = the particle object, its gem at +40.
static void FxEffectUpdateOwn(PPCContext& ctx, uint8_t* base);
static void FxShareUpdate(PPCContext& ctx, uint8_t* base, uint32_t gem) {
  const uint32_t fx = ctx.r3.u32, def = BgLoad32(base, fx + 2760);
  const int kind = FxShareOn() ? FxShareKind(def) : -1;
  if (kind < 0) { FxEffectUpdateOwn(ctx, base); return; }
  if (!g_fx_share_leader) g_fx_share_leader = fx;
  if (g_fx_share_leader == fx) { ++g_fx_share_clock; g_fx_share_led = true; }
  FxUser* u = FxShareFind(fx, false);
  const uint32_t all = FxLayerMask(base, fx, def);
  if (u && (!gem || u->all != all)) { *u = FxUser{}; u = nullptr; }  // the gem is gone (the effect's own end), or another effect at this address
  if (!gem) { FxEffectUpdateOwn(ctx, base); return; }
  if (!u) {
    FxUser n;
    if (BgLoad32(base, fx + 2812) >= 30) {  // the gem gets its flags after its effect
      const uint32_t glow = all & kFxShareCfg[kind].glow, cross = all & kFxShareCfg[kind].cross;
      n.glow = glow ? FxLoopFor(ctx, base, fx, def, glow, false) : -1;
      n.cross = cross ? FxLoopFor(ctx, base, fx, def, cross, true) : -1;
      if ((glow || cross) && (!glow || n.glow >= 0) && (!cross || n.cross >= 0)) u = FxShareFind(fx, true);
    }
    if (!u) { FxEffectUpdateOwn(ctx, base); return; }
    static uint32_t turn = 0;
    ++turn;
    u->all = all; u->glow = n.glow; u->cross = n.cross;
    u->phase = turn * 37u; u->flip = (turn >> 1) & kFxShareCfg[kind].mirrors;
  }
  u->seen = g_fx_share_clock;
  if (u->age < kFxFade) { ++u->age; FxEffectUpdateOwn(ctx, base); }
}
void Bejeweled3EffectUpdate(PPCContext& ctx, uint8_t* base, uint32_t object) { FxShareUpdate(ctx, base, BgLoad32(base, object + 40)); }
// The two effects of a crystal ball (829FE298): there as long as the ball is.
void Bejeweled3BallEffectUpdate(PPCContext& ctx, uint8_t* base) { if (ctx.r3.u32) FxShareUpdate(ctx, base, 1); else sub_82467838(ctx, base); }
// From Bejeweled3FxDraw: true = drawn.
bool Bj3FxShareDraw(PPCContext& ctx, uint8_t* base, uint32_t fx, uint32_t def, uint32_t g) {
  const int kind = FxShareOn() ? FxShareKind(def) : -1;
  if (kind < 0) return false;
  const bool own = kFxShareCfg[kind].own != 0;
  const float level = own ? 1.0f : FxGlowLevel();
  const FxUser* const u = FxShareFind(fx, false);
  if (!u || u->all != FxLayerMask(base, fx, def)) return false;
  const uint64_t lr = ctx.lr;
  const int32_t full = std::clamp<int32_t>(int32_t(BgLoad32(base, fx + 2896)), 0, 255);
  if (u->age < kFxFade) {  // its own effect fades out
    const uint32_t alpha = BgLoad32(base, fx + 2896);
    BgStore32(base, fx + 2896, uint32_t(full) * (kFxFade - u->age) / kFxFade);
    g_bj3_fx_keep_scale = 12800;
    ctx.r3.u64 = fx; ctx.r4.u64 = g;
    sub_824562B8(ctx, base);
    g_bj3_fx_keep_scale = 128;
    BgStore32(base, fx + 2896, alpha);
  }
  const float top = float(full) * float(u->age) / float(kFxFade);
  auto row = [&](uint32_t at) { const float a = FxLoadF(base, fx + at), b = FxLoadF(base, fx + at + 4); return std::sqrt(a * a + b * b); };
  const float s = row(2924), v = row(2936);  // across and down: a crystal ball changes them separately
  const float x = FxLoadF(base, fx + 2932), y = FxLoadF(base, fx + 2944);
  if (top >= 1.0f && std::isfinite(s) && std::isfinite(v) && std::isfinite(x) && std::isfinite(y)) {
    const uint32_t frame = ctx.r1.u32 - kFxFrame, M = frame + 128, R = frame + 176;
    BgStore32(base, frame, ctx.r1.u32);
    ctx.r1.u32 = frame;
    uint32_t saved[4], tint[3];
    for (int i = 0; i < 4; ++i) saved[i] = BgLoad32(base, g + 80 + 4 * i);
    for (int i = 0; i < 3; ++i) tint[i] = BgLoad32(base, fx + 2884 + 4 * i);
    const uint32_t mode = BgLoad32(base, g + 100);
    uint8_t* const colorize = ::rex::memory::GuestPtr(base, g + 104);
    const uint8_t was = *colorize;
    *colorize = 1;
    auto sprite = [&](uint32_t image, float a, float b, float tx, float c, float d, float ty) {
      const float mat[9] = {a, b, tx, c, d, ty, 0.0f, 0.0f, 1.0f};
      for (int i = 0; i < 9; ++i) FxStoreF(base, M + 4 * i, mat[i]);
      BgStore32(base, M + 36, 0x00010000u);  // a plain matrix
      ctx.f1.f64 = 0.0; ctx.f2.f64 = 0.0;
      FxCall(ctx, base, sub_8240C508, g, image, M, R);
    };
    const uint32_t ticks = (g_fx_share_clock + 2 * u->phase) * (own ? 100u : FxPlaySpeed()), now = ticks / 100;
    if (u->glow >= 0) {
      const FxLoop& l = g_fx_loops[u->glow];
      const uint32_t t = now % uint32_t(kFxLoop), pic = t / kFxStep;
      const float mix = float(ticks % (kFxStep * 100u)) / float(kFxStep * 100), z = s * l.size / float(kFxPx), zv = v * l.size / float(kFxPx);
      static uint32_t told = 0;
      if (own && !(told >> kind & 1)) { told |= 1u << kind; REXLOG_INFO("[fxloop] {}: {:.0f} x {:.0f} pixels on the screen", kFxShareCfg[kind].name, s * l.size, v * l.size); }
      FxCall(ctx, base, sub_82409BB0, g, 1);
      for (uint32_t i = 0; i < 2; ++i) {
        const uint32_t alpha = uint32_t(std::min(top * level * (i ? mix : 1.0f - mix) + 0.5f, 255.0f)), c = (pic + i) % kFxPics;
        if (!alpha) continue;
        FxSetColor(ctx, base, g, frame + 448, tint[0], tint[1], tint[2], alpha);
        BgStore32(base, R, c % kFxCols * kFxCellW + 1); BgStore32(base, R + 4, c / kFxCols * kFxCellH + 1);
        BgStore32(base, R + 8, kFxPx); BgStore32(base, R + 12, kFxPx);
        sprite(l.img, u->flip & 1 ? -z : z, 0.0f, x, 0.0f, u->flip & 2 ? -zv : zv, y);
      }
    }
    if (u->cross >= 0)
      for (const FxCrossSprite& c : g_fx_loops[u->cross].round[now % uint32_t(kFxRound)]) {
        FxCall(ctx, base, sub_82409BB0, g, c.mode);
        FxSetColor(ctx, base, g, frame + 448, uint32_t(c.colour[0]) * tint[0] / 255, uint32_t(c.colour[1]) * tint[1] / 255,
                   uint32_t(c.colour[2]) * tint[2] / 255, uint32_t(float(c.colour[3]) * top / 255.0f));
        for (int i = 0; i < 4; ++i) BgStore32(base, R + 4 * i, c.rect[i]);
        sprite(c.image, s * c.m[0], s * c.m[1], x + s * c.m[2], v * c.m[3], v * c.m[4], y + v * c.m[5]);
      }
    FxCall(ctx, base, sub_82409BB0, g, mode);
    FxSetColor(ctx, base, g, frame + 448, saved[0], saved[1], saved[2], saved[3]);
    *colorize = was;
    ctx.r1.u32 = BgLoad32(base, frame);
  }
  ctx.lr = lr;
  return true;
}
