
// bejeweled3-vita (apply_vita_flame_loop.py, 2026-12-19): full flames for any number of flame gems. The game thins the fire when
// many flame gems are on the board (3 sprites an update up to 5 gems, half of one above 16). Here the fire of each gem shape is
// drawn once, at full density, into 15 small pictures, and every flame gem shows them: no sprites to make, move or draw.
// The sprites follow the game's own rules (82993608 makes them, 829D8BB8 moves them, 82992520 is the outline of the gem) on a
// spawn plan that repeats every 120 updates. No sprite lives longer than 100, so the loop has no seam. Two pictures are blended,
// each gem starts elsewhere in the loop and every other one is mirrored.
// Two parts like the game's: below the gems (manager board+4716) and above them (board+4720).
// The lights of the flame gems stay the game's. Until the pictures are ready a gem burns the game's way.
// Off: ux0:data/bejeweled3/noflameloop.txt. One picture at a time, no blending: flamestep.txt.
extern "C" REX_FUNC(sub_829E0E60);  // effects manager: draw one list
extern "C" REX_FUNC(sub_82420BD8);  // CurvedVal::GetOutVal
inline bool g_bj3_fxlist_exact = false;  // the list drawing leaves the alpha as it is (same variable as in bj3_fxlist_native.h)
namespace {
constexpr int32_t kFlShapes = 7, kFlPics = 15, kFlStep = 8, kFlLoop = kFlPics * kFlStep;  // 120 updates = 1.2 s
constexpr int32_t kFlCols = 3, kFlRows = kFlPics / kFlCols;
constexpr int32_t kFlRate = 3, kFlMost = kFlLoop * kFlRate;
constexpr int32_t kFlW[2] = {96, 96}, kFlH[2] = {104, 104};  // a cell: below, above
// Every shape and part has a sheet of its own, drawn whole in one go and at most 320 wide: the renderer rounds the row width up
// (320, 640, 960, 1280) and gives all targets of one width the same surface. 640 and 1280 are in use by the menus and the main
// picture, and sheets of those widths came out with their pixels; nothing else in the game was seen to use 320.
// Both parts have the same size: on a shared surface a sheet of another size than the one before it lost its sprites.
constexpr uint32_t kFlObj = 464, kFlMgr = 1024;
struct FlSprite { bool cel, above; int32_t born; float x, y, vx, vy, a, da, s, ds, rot; uint32_t r, g, b; };
struct FlBox { float cx = 0, cy = 0, s = 1; };  // middle of the cell in board units; picture pixels per game pixel
struct FlGem { uint32_t gem = 0, id = 0, board = 0, last = 0; int32_t shape = 0; float level = 0, x = 0, y = 0; };
FlSprite g_fl_spr[kFlMost];
FlBox g_fl_box[kFlShapes][2];
FlGem g_fl_gems[64];
int32_t g_fl_done[kFlShapes];  // parts drawn; 2 = ready
int32_t g_fl_shape = -1;       // being drawn
bool g_fl_wanted = false;
uint32_t g_fl_img[kFlShapes][2], g_fl_holder[kFlShapes][2], g_fl_mem = 0, g_fl_rng = 1;

bool FlFile(const char* n) { std::FILE* f = std::fopen(n, "rb"); if (f) std::fclose(f); return f != nullptr; }
bool FlOn() { static const bool off = FlFile("ux0:data/bejeweled3/noflameloop.txt"); return !off; }
int32_t FlRand(int32_t n) { g_fl_rng ^= g_fl_rng << 13; g_fl_rng ^= g_fl_rng >> 17; g_fl_rng ^= g_fl_rng << 5; return int32_t(g_fl_rng % uint32_t(n)); }
float FlSpan(float mid, float reach) { return mid + reach * (float(FlRand(1000001)) / 500000.0f - 1.0f); }
float FlOutline(uint8_t* base, int32_t shape, float a) {  // 82992520, the gem not turned
  while (a >= 6.2831855f) a -= 6.2831855f;
  while (a < 0.0f) a += 6.2831855f;
  const float p = a * 40.743664f;
  const int32_t i = std::clamp(int32_t(p), 0, 255);
  const uint32_t t = 0x821E2510u + uint32_t(shape) * 1024;
  const float v = FxLoadF(base, t + 4 * uint32_t(i));
  return i >= 255 ? v : v + (FxLoadF(base, t + 4 * uint32_t(i) + 4) - v) * (p - float(i));
}
void FlPlan(uint8_t* base, int32_t shape) {
  const bool hd = *::rex::memory::GuestPtr(base, 0x82B1A578u) != 0;
  g_fl_rng = 0x9E3779B1u * uint32_t(shape + 1);
  for (int32_t i = 0; i < kFlMost; ++i) {
    FlSprite& p = g_fl_spr[i];
    p = FlSprite{};
    p.born = i / kFlRate;
    p.cel = FlRand(2) == 0;
    if (p.cel) {
      p.above = FlRand(32) == 0;
      p.da = FlSpan(0.0075f, 0.0015f);
      p.s = hd ? FlSpan(0.12f, 0.035f) : 0.75f;
      p.ds = hd ? FlSpan(0.01f, 0.005f) : 0.005f;
      p.vy = -FlSpan(0.12f, 0.05f);
      p.r = 255; p.g = p.b = shape == 3 ? 128 : 255;
    } else {
      p.above = FlRand(2) == 0;
      p.a = 1.0f; p.da = -0.01f; p.s = hd ? 2.0f : 0.75f; p.ds = -0.01f;
      p.vy = FlSpan(-0.4f, 0.15f);
      p.rot = FlSpan(0.0f, 3.1415927f);
      p.r = 128; p.g = 48 + uint32_t(FlRand(32)); p.b = 24 + uint32_t(FlRand(24));
      if (shape == 0) { p.r = 240; p.g = 128; p.b = 64; }
      if (shape == 3) { p.r = 255; p.g = p.b = 0; }
    }
    const float ang = std::fabs(FlSpan(0.0f, 6.2831855f)) + 3.1415927f, c = std::cos(ang), s = std::sin(ang);
    const float out = FlOutline(base, shape, ang);
    p.x = c * out; p.y = s * out;
    if (p.cel && s > 0.0f && FlRand(2)) {  // along the outline, upwards
      const float way = c >= 0.0f ? -1.0f : 1.0f, speed = FlSpan(0.12f, 0.05f);
      p.vx = -s * way * speed * 0.5f;
      p.vy = (p.vy + c * way * speed) * 0.5f;
    }
  }
}
struct FlNow { float x, y, a, s, rot; };
bool FlAt(const FlSprite& p, int32_t pic, FlNow* o) {  // 829D8BB8 applied n times (alpha and size move twice an update)
  const float n = float((pic * kFlStep - p.born + kFlLoop) % kFlLoop + 1);
  o->x = p.x + p.vx * n; o->y = p.y + p.vy * n;
  o->a = p.a + 2.0f * p.da * n; o->s = p.s + 2.0f * p.ds * n; o->rot = p.cel ? 0.0f : p.rot + 0.01f * n;
  if (!p.cel) o->a = p.a + p.da * n;
  return o->s > 0.0f && (p.cel ? o->a < 1.0f : o->a > 0.0f);
}
void FlImages(uint8_t* base, uint32_t* soft, uint32_t* cel) {
  *soft = BgLoad32(base, *::rex::memory::GuestPtr(base, 0x82B1A578u) ? 0x82FAD88Cu : 0x82FAD6B4u);
  *cel = BgLoad32(base, 0x82FAF914u);
}
void FlFit(uint8_t* base, int32_t shape, uint32_t soft, uint32_t cel, float k) {  // the cell around everything this fire covers
  for (int32_t part = 0; part < 2; ++part) {
    float l = 1e9f, r = -1e9f, t = 1e9f, b = -1e9f;
    for (const FlSprite& p : g_fl_spr) {
      if (p.above != (part == 1)) continue;
      const uint32_t img = p.cel ? cel : soft;
      const float hw = 0.5f * float(BgLoad32(base, img + 44) / std::max(1u, p.cel ? BgLoad32(base, img + 56) : 1u)) / k;
      const float hh = 0.5f * float(BgLoad32(base, img + 48) / std::max(1u, p.cel ? BgLoad32(base, img + 52) : 1u)) / k;
      FlNow o;
      for (int32_t i = 0; i < kFlPics; ++i) {
        if (!FlAt(p, i, &o)) continue;
        l = std::min(l, o.x - hw * o.s); r = std::max(r, o.x + hw * o.s);
        t = std::min(t, o.y - hh * o.s); b = std::max(b, o.y + hh * o.s);
      }
    }
    FlBox& x = g_fl_box[shape][part];
    x.cx = 0.5f * (l + r); x.cy = 0.5f * (t + b);
    x.s = std::min(1.0f, std::min(float(kFlW[part] - 4) / ((r - l) * k), float(kFlH[part] - 4) / ((b - t) * k)));
    REXLOG_INFO("[flame] shape {} {}: {:.0f} x {:.0f} game pixels, scale {:.2f}", shape, part ? "above" : "below", (r - l) * k, (b - t) * k, x.s);
  }
}
void FlSheet(PPCContext& ctx, uint8_t* base, uint32_t frame, int32_t shape, int32_t part, uint32_t soft, uint32_t cel, float k) {
  const uint32_t g = frame + 128, col = frame + 448, img = g_fl_img[shape][part];
  FxGraphicsBegin(ctx, base, g, img);
  FxCall(ctx, base, sub_82409BB0, g, 0);
  FxSetColor(ctx, base, g, col, 0, 0, 0, 255);
  FxCall(ctx, base, sub_8240A9D8, g, 0, 0, uint32_t(kFlCols * kFlW[part]), uint32_t(kFlRows * kFlH[part]));
  for (int32_t pic = 0; pic < kFlPics; ++pic) {
    const FlBox& x = g_fl_box[shape][part];
    uint32_t e = g_fl_mem + kFlMgr + 4 * kFlMost, n[2] = {0, 0};
    uint32_t at[2] = {g_fl_mem + kFlMgr, g_fl_mem + kFlMgr + 4 * kFlMost};  // the soft ones from the front, the others from the back
    for (const FlSprite& p : g_fl_spr) {
      FlNow o;
      if (p.above != (part == 1) || !FlAt(p, pic, &o)) continue;
      std::memset(::rex::memory::GuestPtr(base, e), 0, kFlObj);
      BgStore32(base, e + 8, p.cel ? 6 : 5);
      FxStoreF(base, e + 16, (o.x - x.cx) * x.s); FxStoreF(base, e + 20, (o.y - x.cy) * x.s);
      FxStoreF(base, e + 76, o.a); FxStoreF(base, e + 88, o.s * x.s); FxStoreF(base, e + 144, o.rot);
      BgStore32(base, e + 112, p.r); BgStore32(base, e + 116, p.g); BgStore32(base, e + 120, p.b); BgStore32(base, e + 124, 255);
      BgStore32(base, e + 400, p.cel ? cel : soft);
      BgStore32(base, e + 444, 0x40000000u);  // kMade: never left out by the list drawing
      if (p.cel) BgStore32(base, at[1] -= 4, e); else { BgStore32(base, at[0], e); at[0] += 4; }
      ++n[p.cel];
      e += kFlObj;
    }
    BgStore32(base, g_fl_mem + 164 + 5 * 16, g_fl_mem + kFlMgr); BgStore32(base, g_fl_mem + 168 + 5 * 16, at[0]);
    BgStore32(base, g_fl_mem + 164 + 6 * 16, at[1]); BgStore32(base, g_fl_mem + 168 + 6 * 16, g_fl_mem + kFlMgr + 4 * kFlMost);
    const int32_t cx = pic % kFlCols * kFlW[part], cy = pic / kFlCols * kFlH[part];
    BgStore32(base, g + 32, uint32_t(cx + 1)); BgStore32(base, g + 36, uint32_t(cy + 1));  // a black edge of 1 pixel
    BgStore32(base, g + 40, uint32_t(kFlW[part] - 2)); BgStore32(base, g + 44, uint32_t(kFlH[part] - 2));
    FxStoreF(base, g + 8, float(cx + kFlW[part] / 2)); FxStoreF(base, g + 12, float(cy + kFlH[part] / 2));
    g_bj3_fxlist_exact = true;
    for (uint32_t list = 5; list <= 6; ++list) if (n[list - 5]) FxCall(ctx, base, sub_829E0E60, g_fl_mem, list, g, 0);
    g_bj3_fxlist_exact = false;
  }
  FxCall(ctx, base, sub_8240F5F0, g);
}
}  // namespace

// Between frames: one sheet every 6 frames, until every shape has its fire.
void Bejeweled3FlameFrame(PPCContext& ctx, uint8_t* base) {
  if (!g_fl_wanted || !FlOn() || g_fx_share_frames % 6) return;
  for (int32_t i = 0; i < kFlShapes; ++i)
    for (int part = 0; part < 2; ++part)
      if (g_fl_done[i] > part && !*::rex::memory::GuestPtr(base, g_fl_img[i][part] + 8)) g_fl_done[i] = 0;  // the sheet was lost
  if (g_fl_shape < 0 || g_fl_done[g_fl_shape] >= 2) {
    g_fl_shape = -1;
    for (const FlGem& m : g_fl_gems) if (m.gem && g_fl_done[m.shape] < 2) g_fl_shape = m.shape;  // the ones on the board first
    for (int32_t i = 0; i < kFlShapes && g_fl_shape < 0; ++i) if (g_fl_done[i] < 2) g_fl_shape = i;
  }
  const PPCContext saved = ctx;
  if (g_fl_shape < 0) {
    if (g_fl_mem) { FxCall(ctx, base, sub_825DD3B8, g_fl_mem); g_fl_mem = 0; ctx = saved; }
    return;
  }
  uint32_t soft, cel;
  FlImages(base, &soft, &cel);
  const float k = float(int32_t(BgLoad32(base, BgLoad32(base, 0x82FB23DCu) + 2160))) / 1200.0f;
  if (!soft || !cel || !(k > 0.0f)) return;
  const uint32_t frame = ctx.r1.u32 - kFxFrame;
  BgStore32(base, frame, ctx.r1.u32);
  ctx.r1.u32 = frame;
  if (!g_fl_mem) {
    g_fl_mem = FxCall(ctx, base, sub_82316958, kFlMgr + 4 * kFlMost + kFlObj * kFlMost);
    if (!g_fl_mem) { ctx = saved; return; }
    std::memset(::rex::memory::GuestPtr(base, g_fl_mem), 0, kFlMgr);
    FxStoreF(base, g_fl_mem + 580, 1.0f);
  }
  const int32_t shape = g_fl_shape, part = g_fl_done[shape];
  uint32_t& img = g_fl_img[shape][part];
  if (!img) {
    uint32_t& holder = g_fl_holder[shape][part];
    holder = FxCall(ctx, base, sub_82316958, 16);
    for (int j = 0; j < 4; ++j) BgStore32(base, holder + 4 * j, 0);
    img = FxCall(ctx, base, sub_8243A970, holder, uint32_t(kFlCols * kFlW[part]), uint32_t(kFlRows * kFlH[part]), 0, 0);
  }
  if (img) {
    static int32_t planned = -1;
    if (planned != shape) { FlPlan(base, shape); FlFit(base, shape, soft, cel, k); planned = shape; }
    const auto t0 = std::chrono::steady_clock::now();
    FlSheet(ctx, base, frame, shape, part, soft, cel, k);
    ++g_fl_done[shape];
    REXLOG_INFO("[flame] shape {} {}: ready, {} us", shape, part ? "above" : "below",
                int64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count()));
  }
  ctx = saved;
}

// 82993608, before the sprites of a flame gem are made: true = none are needed. Reads memory only. slow: the game's reduced mode.
bool Bejeweled3FlameTake(uint8_t* base, uint32_t gem, bool slow) {
  if (!FlOn() || slow) return false;
  const uint32_t board = BgLoad32(base, gem);
  const int32_t shape = int32_t(BgLoad32(base, gem + 576));
  if (shape < 0 || shape >= kFlShapes || *::rex::memory::GuestPtr(base, board + 12429)) return false;
  g_fl_wanted = true;
  const uint32_t id = BgLoad32(base, gem + 4);
  FlGem *u = nullptr, *room = nullptr;
  for (FlGem& m : g_fl_gems) {
    if (m.gem && m.board != board) m = FlGem{};
    if (m.gem == gem && m.id == id) { u = &m; break; }
    if (!m.gem && !room) room = &m;
  }
  if (!u) {
    if (!room) return false;
    u = room;
    u->gem = gem; u->id = id; u->board = board; u->last = BgLoad32(base, board + 36);
  }
  if (u->shape != shape) { u->shape = shape; u->level = 0.0f; }
  return g_fl_done[shape] == 2;
}

// After the manager's list 5 is drawn: the flames of this part.
void Bejeweled3FlameStamps(PPCContext& ctx, uint8_t* base, uint32_t mgr, uint32_t list, uint32_t g, uint32_t layer,
                           float (*offset)(PPCContext&, uint8_t*, uint32_t board, uint32_t slot)) {
  if (list != 5 || (layer & 0xFF) || !g_fl_wanted || !FlOn()) return;
  const uint32_t board = BgLoad32(base, mgr + 160);
  if (!board) return;
  const int32_t part = mgr == BgLoad32(base, board + 4716) ? 0 : mgr == BgLoad32(base, board + 4720) ? 1 : -1;
  if (part < 0) return;
  bool any = false;
  for (const FlGem& m : g_fl_gems) any = any || (m.gem && m.board == board);
  if (!any) return;
  static const bool step = FlFile("ux0:data/bejeweled3/flamestep.txt");
  const PPCContext saved = ctx;
  const uint32_t frame = ctx.r1.u32 - kFxFrame, M = frame + 128, R = frame + 176, now = BgLoad32(base, board + 36);
  BgStore32(base, frame, ctx.r1.u32);
  ctx.r1.u32 = frame;
  float bx = offset(ctx, base, board, 700);
  const float by = offset(ctx, base, board, 704);
  if (part == 1) { FxCall(ctx, base, sub_82420BD8, board + 11056); bx += float(int32_t(ctx.f1.f64)); }
  const float k = float(int32_t(BgLoad32(base, BgLoad32(base, 0x82FB23DCu) + 2160))) / 1200.0f;
  const float fade = FxLoadF(base, mgr + 580) * (1.0f - FxLoadF(base, board + 4728));
  uint32_t color[4];
  for (int i = 0; i < 4; ++i) color[i] = BgLoad32(base, g + 80 + 4 * i);
  const uint32_t mode = BgLoad32(base, g + 100);
  uint8_t* const colorize = ::rex::memory::GuestPtr(base, g + 104);
  const uint8_t was = *colorize;
  *colorize = 1;
  FxCall(ctx, base, sub_82409BB0, g, 1);
  for (int32_t shape = 0; shape < kFlShapes; ++shape)  // the gems of one sheet together
  for (FlGem& m : g_fl_gems) {
    if (!m.gem || m.board != board || m.shape != shape || g_fl_done[shape] < 2) continue;
    bool lives = false;
    for (uint32_t i = 0; i < 64 && !lives; ++i) lives = BgLoad32(base, board + 204 + 4 * i) == m.gem;
    lives = lives && BgLoad32(base, m.gem + 4) == m.id && (BgLoad32(base, m.gem + 584) & 1) && int32_t(BgLoad32(base, m.gem + 576)) == m.shape;
    if (part == 0) {  // once a frame
      const float gone = float(std::min<uint32_t>(now - m.last, 20u));
      m.last = now;
      m.level = lives ? std::min(1.0f, m.level + gone / 60.0f) : m.level - gone / 30.0f;  // the game's last sprites burn out meanwhile
      if (m.level < 0.0f || (!lives && m.level == 0.0f)) { m = FlGem{}; continue; }
    }
    if (lives) {
      FxCall(ctx, base, sub_82420BD8, m.gem + 152);
      if (!(ctx.f1.f64 > 0.0)) continue;
      m.x = FxLoadF(base, m.gem + 16); m.y = FxLoadF(base, m.gem + 20);
    }
    const FlBox& b = g_fl_box[m.shape][part];
    const bool flip = m.id & 1;
    const float x = (bx + m.x + 64.0f + (flip ? -b.cx : b.cx)) * k, y = (by + m.y + 66.0f + b.cy) * k, s = 1.0f / b.s;
    if (!std::isfinite(x) || !std::isfinite(y)) continue;
    const uint32_t ticks = (now + 2 * 37u * m.id) * FxPlaySpeed(), t = ticks / 100 % uint32_t(kFlLoop), pic = t / kFlStep;
    const float mix = step ? 0.0f : float(ticks % (kFlStep * 100u)) / float(kFlStep * 100);
    for (uint32_t i = 0; i < 2; ++i) {
      const int32_t alpha = int32_t(255.0f * m.level * fade * (i ? mix : 1.0f - mix) + 0.5f);
      if (alpha <= 0) continue;
      FxSetColor(ctx, base, g, frame + 448, 255, 255, 255, uint32_t(std::min(alpha, 255)));
      const float mat[9] = {flip ? -s : s, 0.0f, x, 0.0f, s, y, 0.0f, 0.0f, 1.0f};
      for (int j = 0; j < 9; ++j) FxStoreF(base, M + 4 * j, mat[j]);
      BgStore32(base, M + 36, 0x00010000u);  // a plain matrix
      const uint32_t c = (pic + i) % kFlPics;
      BgStore32(base, R, c % kFlCols * uint32_t(kFlW[part]) + 1); BgStore32(base, R + 4, c / kFlCols * uint32_t(kFlH[part]) + 1);
      BgStore32(base, R + 8, uint32_t(kFlW[part] - 2)); BgStore32(base, R + 12, uint32_t(kFlH[part] - 2));
      ctx.f1.f64 = 0.0; ctx.f2.f64 = 0.0;
      FxCall(ctx, base, sub_8240C508, g, g_fl_img[shape][part], M, R);
    }
  }
  static const bool show = FlFile("ux0:data/bejeweled3/flameshow.txt");  // testing: the pictures themselves, over the board
  if (show && part == 1)
    for (int i = 0; i < 2 * kFlShapes; ++i) {
      const int32_t q = i & 1, n = i >> 1;
      if (g_fl_done[n] < 2) continue;
      FxCall(ctx, base, sub_82409BB0, g, 0);
      FxSetColor(ctx, base, g, frame + 448, 255, 255, 255, 255);
      const float w = float(kFlCols * kFlW[q]), t = float(kFlRows * kFlH[q]), z = 0.45f;
      const float mat[9] = {z, 0.0f, float(n) * 170.0f + 130.0f, 0.0f, z, q ? 380.0f : 140.0f, 0.0f, 0.0f, 1.0f};
      for (int j = 0; j < 9; ++j) FxStoreF(base, M + 4 * j, mat[j]);
      BgStore32(base, M + 36, 0x00010000u);
      BgStore32(base, R, 0); BgStore32(base, R + 4, 0); BgStore32(base, R + 8, uint32_t(w)); BgStore32(base, R + 12, uint32_t(t));
      ctx.f1.f64 = 0.0; ctx.f2.f64 = 0.0;
      FxCall(ctx, base, sub_8240C508, g, g_fl_img[n][q], M, R);
    }
  FxCall(ctx, base, sub_82409BB0, g, mode);
  FxSetColor(ctx, base, g, frame + 448, color[0], color[1], color[2], color[3]);
  *colorize = was;
  ctx = saved;
}
