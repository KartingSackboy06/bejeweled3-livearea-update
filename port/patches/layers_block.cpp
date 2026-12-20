// bejeweled3-vita (apply_vita_layers.py, 2026-12-20): decorations in front of or behind the gems (Diamond Mine's frame, Ice Storm's water gauge and ice
// columns) go into see-through pictures of their own a few times a second, and the picture is drawn in between. The colours in such a picture are already
// multiplied by their cover (normal drawing: cover adds up; additive drawing: light without cover), which SetLayerBlend does for the draws going into it;
// the picture itself is then put on the screen with ONE / INV_SRC_ALPHA. The result is the same picture, only less often.
// 4 the snow and the red glow on Ice Storm's columns (829AE858: 6 % of core 0).
// 5 the board behind the gems in every mode (82A14078: 64 squares one by one, the red border of "time is short", Ice Storm's water tank, the frames).
// 6 Lightning's panel (829573C8: speed, score, multiplier, the time bar's frame; 11 % of core 0 in Blazing Speed, 2026-12-20).
// All of them are as large as the screen: the renderer rounds the width up (320, 640, 960, 1280) and all targets of one width share a surface. A panel of
// 512 x 480 landed on that of the menu's 640-wide pictures and showed the crystal ball.
// Slots: 0 the mine's frame, 1 the shown relic of the Quest screen (its rays cost the GPU ~40 ms), 2 the water gauge, 3 the columns behind the gems.
// Drawn as ever while it slides in or fades. Off: ux0:data/bejeweled3/nolayers.txt; one of them: layers.txt with the slots to keep (e.g. "02").
namespace renut::gpu::native { void SetLayerBlend(int mode); void KeepTarget(bool on); }  // 0 the game's, 1 into a layer, 2 the layer onto the screen, 3 wipe
extern "C" REX_FUNC(sub_823FC458);  // Widget: draw my overlay later in this frame (r4: order)
extern "C" REX_FUNC(sub_8255F470);  // device: send the batch
extern "C" REX_FUNC(sub_8240C508);  // Graphics: a part of a picture through a matrix (its middle is the matrix' origin)
extern "C" REX_FUNC(sub_8243A228);  // give a picture back to the game's pool
static bool g_bj3_in_layer = false;
// The game's mask (8240A6B8: 1 write it, 3 draw inside it, 0 off), on while the green circle opens or closes between the Quest screen and a quest. Going to another
// target and back in the middle of it put the new picture onto the screen for one frame ("the whole screen flashes before the transition", 2026-12-20): while it is
// on, nothing is made anew; it is drawn as ever and made before the next frame (Bj3LayersAhead).
static uint32_t g_bj3_mask = 0;
void Bj3MaskMode(uint32_t mode) { g_bj3_mask = mode; }
static uint32_t g_bj3_ice_frame = 0x80000000u;  // the drawn frame Ice Storm's columns were last seen in
static uint32_t g_bj3_mine_frame = 0x80000000u;  // the drawn frame the mine's ground last moved in (the mine_scroll patch)
void Bj3MineAt(float at) { static float was = -1; if (at != was) was = at, g_bj3_mine_frame = g_bj3_drawn_frames; }
bool Bj3MineMoves() { return g_bj3_drawn_frames - g_bj3_mine_frame <= 3; }
bool Bj3IceStorm() { return g_bj3_drawn_frames - g_bj3_ice_frame <= 3; }

// The shown relic of the Quest screen as a loop (2026-12-20): once it has been at rest for a moment, 2 x kRlPics of its kept pictures, one after the other, become
// kRlPics pictures at the Vita's own size (3/4): the second half of the recording fades into the first half over the whole length, so the loop has no seam
// (until 12:30 that day: 9/16 of the size, blurred, and only two pictures faded). From then on only those are drawn and the relic's ribbons, sparkles and rays are
// not worked out any more (quest::Wait, quest::WaitLines). Anything that happens to the relic (a piece flying in, a completed relic) draws it as ever
// and records it again afterwards. Off: ux0:data/bejeweled3/norelicloop.txt.
// While the page turns or the screen slides in, each relic is one picture that is moved (RelicSlide; off: norelicslide.txt).
static uint32_t g_bj3_relic_loop = 0, g_bj3_relic_loop_frame = 0;  // the relic being played from its sheet, and the drawn frame that was last true in
static struct { uint32_t holder = 0, img = 0, relic = 0, frame = 0; } g_bj3_slide[2];  // relics on the move: the picture, whose it is, last shown in
bool Bj3RelicPlays(uint32_t relic) {
  for (const auto& m : g_bj3_slide) if (m.relic == relic && m.img && g_bj3_drawn_frames - m.frame <= 3) return true;
  return g_bj3_relic_loop == relic && g_bj3_drawn_frames - g_bj3_relic_loop_frame <= 3;
}
namespace {
constexpr int kRlPics = 12, kRlW = 440, kRlH = 466, kRlSettle = 4;
constexpr float kRlScale = 0.75f;                    // of the game's 1280 x 720
constexpr float kRlX = 640.0f, kRlY = 409.0f;        // the middle of the recorded part of the screen: 587 x 622
struct RelicLoop {
  uint32_t holder[kRlPics + 1] = {}, img[kRlPics + 1] = {}, owner = 0, x = 0, y = 0;
  int settle = 0, pics = 0;  // pics: recorded so far, done at 2 * kRlPics. The last of the 13 pictures is the free one
  double rise = -1.0;  // the curve that slides the relic into its place when the screen opens (+1712)
  std::chrono::steady_clock::time_point first, since;  // since: at rest from then on
  int blend = -1;  // the first pictures after the recording go from the kept picture into the loop: the step in the free picture
  int64_t step_us = 80000;
} g_rl;
bool RlOn() {
  static const bool on = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/norelicloop.txt", "rb"); if (f) std::fclose(f); return f == nullptr; }();
  return on;
}
void RlReset() { g_rl.settle = g_rl.pics = 0; g_rl.blend = -1; g_bj3_relic_loop = 0; }
// a part of a picture, its middle at cx/cy of g. M: 56 bytes of the caller's frame
void RlDraw(PPCContext& ctx, uint8_t* base, uint32_t M, uint32_t g, uint32_t img, float cx, float cy, float s, float px, float py, float w, float h) {
  const float mat[9] = {s, 0.0f, cx, 0.0f, s, cy, 0.0f, 0.0f, 1.0f};
  for (int j = 0; j < 9; ++j) FxStoreF(base, M + 4 * j, mat[j]);
  BgStore32(base, M + 36, 0x00010000u);  // a plain matrix
  const uint32_t R = M + 40;
  BgStore32(base, R, uint32_t(px)); BgStore32(base, R + 4, uint32_t(py)); BgStore32(base, R + 8, uint32_t(w)); BgStore32(base, R + 12, uint32_t(h));
  ctx.f1.f64 = 0.0; ctx.f2.f64 = 0.0;
  FxCall(ctx, base, sub_8240C508, g, img, M, R);
}
// a picture of kRlW x kRlH: `a` times a, and b (a small one like it) times wb. a: the kept picture of the whole screen
bool RlMake(PPCContext& ctx, uint8_t* base, uint32_t frame, uint32_t& holder, uint32_t& img, uint32_t a, uint32_t wa, uint32_t b, uint32_t wb) {
  const uint32_t gl = frame + 128, colour = frame + 600, M = frame + 616;
  if (!holder) {
    holder = FxCall(ctx, base, sub_82316958, 16);
    for (uint32_t i = 0; holder && i < 16; i += 4) BgStore32(base, holder + i, 0);
  }
  if (!holder) return false;
  if (!img || BgLoad32(base, img + 8) == 0) img = FxCall(ctx, base, sub_8243A970, holder, kRlW + 2, kRlH + 2, 0, 0);
  if (!img) return false;
  FxCall(ctx, base, sub_8240F390, gl, img);
  FxCall(ctx, base, sub_82409BD8, gl, 1);
  FxCall(ctx, base, sub_82409BD0, gl, 0);
  const uint32_t into = BgLoad32(base, gl + 112);
  BgStore32(base, gl + 8, 0);
  BgStore32(base, gl + 12, 0);
  FxCall(ctx, base, sub_8255F470, into);
  renut::gpu::native::SetLayerBlend(3);
  FxSetColor(ctx, base, gl, colour, 0, 0, 0, 255);
  FxCall(ctx, base, sub_8240A9D8, gl, 0, 0, kRlW + 2, kRlH + 2);
  FxCall(ctx, base, sub_8255F470, into);
  renut::gpu::native::SetLayerBlend(5);
  const float w = float(int(float(kRlW) / kRlScale)), h = float(int(float(kRlH) / kRlScale)), cx = 1.0f + kRlW * 0.5f, cy = 1.0f + kRlH * 0.5f;
  *::rex::memory::GuestPtr(base, gl + 104) = 1;
  FxSetColor(ctx, base, gl, colour, wa, wa, wa, wa);
  RlDraw(ctx, base, M, gl, a, cx, cy, kRlScale, kRlX - float(int(w) / 2), kRlY - float(int(h) / 2), w, h);
  if (b) {
    FxSetColor(ctx, base, gl, colour, wb, wb, wb, wb);
    RlDraw(ctx, base, M, gl, b, cx, cy, 1.0f, 1.0f, 1.0f, kRlW, kRlH);
  }
  FxCall(ctx, base, sub_8255F470, into);
  renut::gpu::native::SetLayerBlend(0);
  FxCall(ctx, base, sub_8240F5F0, gl);
  return true;
}
// The rays round a relic with some quests solved grow for a few seconds once it is updated again; recorded earlier, the loop had none (2026-12-20 12:50).
bool RlSettled(std::chrono::steady_clock::time_point now) {
  if (g_rl.settle++ == 0) g_rl.since = now;
  return g_rl.settle > kRlSettle && (g_rl.pics > 0 || now - g_rl.since >= std::chrono::milliseconds(3500));
}
// the kept picture just made becomes the next one of the loop
void RlRecord(PPCContext& ctx, uint8_t* base, uint32_t frame, uint32_t picture, std::chrono::steady_clock::time_point now) {
  const int n = g_rl.pics, at = n % kRlPics;
  bool ok;
  if (n < kRlPics) {
    ok = RlMake(ctx, base, frame, g_rl.holder[at], g_rl.img[at], picture, 255, 0, 0);
  } else {  // the second half goes out while the first comes in; into the free picture, the one it replaces is free then
    const uint32_t in = uint32_t(255 * at / kRlPics);
    ok = RlMake(ctx, base, frame, g_rl.holder[kRlPics], g_rl.img[kRlPics], picture, 255 - in, g_rl.img[at], in);
    if (ok) std::swap(g_rl.holder[at], g_rl.holder[kRlPics]), std::swap(g_rl.img[at], g_rl.img[kRlPics]);
  }
  if (!ok) { g_rl.settle = -100000; REXLOG_INFO("[relic] no memory for the loop's picture {}", n); return; }
  if (n == 0) g_rl.first = now;
  if (++g_rl.pics == 2 * kRlPics) {
    g_rl.step_us = std::clamp<int64_t>(std::chrono::duration_cast<std::chrono::microseconds>(now - g_rl.first).count() / (2 * kRlPics - 1), 60000, 140000);
    g_rl.first = now;
    REXLOG_INFO("[relic] recorded, {} us a picture", g_rl.step_us);
  }
}
void RlFree(PPCContext& ctx, uint8_t* base) {  // out of the Quest screen: 12 MB back to the pool
  const PPCContext was = ctx;
  const uint32_t sp = ctx.r1.u32, frame = sp - 256;
  BgStore32(base, frame, sp);
  ctx.r1.u32 = frame;
  for (int i = 0; i <= kRlPics; ++i) if (g_rl.img[i]) FxCall(ctx, base, sub_8243A228, g_rl.holder[i]), g_rl.img[i] = 0;
  for (auto& m : g_bj3_slide) { if (m.img) FxCall(ctx, base, sub_8243A228, m.holder); m.img = m.relic = 0; }
  RlReset();
  ctx = was;
  REXLOG_INFO("[relic] pictures given back");
}
uint32_t RlNow(std::chrono::steady_clock::time_point now) {  // the loop's picture for now
  return g_rl.img[std::chrono::duration_cast<std::chrono::microseconds>(now - g_rl.first).count() / g_rl.step_us % kRlPics];
}
// the loop begins half a recording before the last kept picture: the first kRlIn steps go from that one (still there, not renewed any more) into it
constexpr int kRlIn = 6;
uint32_t RlStart(PPCContext& ctx, uint8_t* base, uint32_t frame, uint32_t dev, uint32_t kept, std::chrono::steady_clock::time_point now) {
  const int64_t step = std::chrono::duration_cast<std::chrono::microseconds>(now - g_rl.first).count() / g_rl.step_us;
  if (g_bj3_mask || step >= kRlIn || !kept || g_rl.blend == -2) return RlNow(now);
  if (g_rl.blend != int(step)) {
    const uint32_t in = uint32_t(255 * (step + 1) / (kRlIn + 1));
    FxCall(ctx, base, sub_8255F470, dev);
    if (!RlMake(ctx, base, frame, g_rl.holder[kRlPics], g_rl.img[kRlPics], kept, 255 - in, RlNow(now), in)) { g_rl.blend = -2; return RlNow(now); }
    g_rl.blend = int(step);
  }
  return g_rl.img[kRlPics];
}
struct Kept { uint32_t holder = 0, img = 0, owner = 0, x = 0, y = 0, board_x = 0, board_y = 0, seen_x = 0, seen_y = 0, seen_frame = 0, drawn_frame = 0, shown = 0, made = 0, live = 0, pen[4] = {}, pen_on = 0; std::chrono::steady_clock::time_point at; 
  // how to make it again before the next frame (Bj3LayersAhead): the function, its registers, the place, the size
  uint32_t call = 0, slot = 0, r3 = 0, gx = 0, gy = 0, dev = 0, w = 0, h = 0, ox = 0, relic = 0;
  uint64_t r[4] = {};
  int64_t due = 80;
  bool busy = false;
  uint32_t vt = 0, manager = 0;  // of r3: it is still the same widget on the screen (a board can be deleted between two frames)
  uint32_t columns_frame = 0;  // slot 5: the frame it was shown in with Ice Storm's columns (slot 3) in it
  bool columns = false;
  bool want = false;  // it could not be made where it was needed: before the next frame
};
Kept g_kept[5];
uint32_t g_refreshed = 0;                 // the drawn frame a picture was last renewed in
struct { uint32_t board = 0, gx = 0, gy = 0, frame = 0; } g_layer_columns;  // slot 3 as last asked for
bool AheadOn() {
  static const bool on = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/nolayerahead.txt", "rb"); if (f) std::fclose(f); return f == nullptr; }();
  return on;
}
bool StillThere(uint8_t* base, const Kept& k) {
  if (k.slot == 0) return g_kept[3].slot == 5 && StillThere(base, g_kept[3]) && g_bj3_drawn_frames - g_kept[3].drawn_frame <= 1 && BgLoad32(base, k.r3) == k.vt;  // Diamond Mine's goal: lives as long as its board
  return k.manager && BgLoad32(base, k.r3) == k.vt && BgLoad32(base, k.r3 + 16) == k.manager && *::rex::memory::GuestPtr(base, k.r3 + 80);  // +80 visible
}
bool ColumnsIn(uint8_t* base, uint32_t board, uint32_t gx, uint32_t gy) {  // 829AF868: nothing is drawn between the two while +13060 is set (829777F0)
  return AheadOn() && g_layer_columns.board == board && g_layer_columns.gx == gx && g_layer_columns.gy == gy && g_bj3_drawn_frames - g_layer_columns.frame <= 2 &&
         *::rex::memory::GuestPtr(base, board + 13060);
}
// makes the picture anew; ctx.r1 is the caller's frame (704 bytes)
bool Renew(PPCContext& ctx, uint8_t* base, Kept& k, std::chrono::steady_clock::time_point now) {
  const PPCContext saved = ctx;
  const uint32_t frame = ctx.r1.u32, gl = frame + 128, colour = frame + 600;
  if (!k.holder) {
    k.holder = FxCall(ctx, base, sub_82316958, 16);
    for (uint32_t i = 0; k.holder && i < 16; i += 4) BgStore32(base, k.holder + i, 0);
  }
  const uint32_t w = k.w, h = k.h, slot = k.slot;
  const bool lost = !k.img || BgLoad32(base, k.img + 8) == 0;
  if (k.holder && lost) {
    k.img = FxCall(ctx, base, sub_8243A970, k.holder, w, h, 0, 0);
    REXLOG_INFO("[layer] slot {}: a picture of {}x{}: {:X}", slot, w, h, k.img);
  }
  if (!k.img) return false;
  FxCall(ctx, base, sub_8255F470, k.dev);
  Bj3PictureFresh(base, k.dev, k.img);
  FxCall(ctx, base, sub_8240F390, gl, k.img);
  FxCall(ctx, base, sub_82409BD8, gl, 1);
  FxCall(ctx, base, sub_82409BD0, gl, 0);
  const uint32_t into = BgLoad32(base, gl + 112);
  BgStore32(base, gl + 8, 0);
  BgStore32(base, gl + 12, 0);
  FxCall(ctx, base, sub_8255F470, into);
  renut::gpu::native::SetLayerBlend(3);
  FxSetColor(ctx, base, gl, colour, 0, 0, 0, 255);
  FxCall(ctx, base, sub_8240A9D8, gl, 0, 0, w, h);
  FxCall(ctx, base, sub_8255F470, into);
  renut::gpu::native::SetLayerBlend(1);
  FxSetColor(ctx, base, gl, colour, 255, 255, 255, 255);
  float gx;
  std::memcpy(&gx, &k.gx, 4);
  FxStoreF(base, gl + 8, gx - float(k.ox));  // a float: taking ox from its bits gave no number at all
  BgStore32(base, gl + 12, k.gy);
  g_bj3_in_layer = true;
  ctx.r3.u64 = k.r3, ctx.r4.u64 = gl, ctx.r5.u64 = k.r[0], ctx.r6.u64 = k.r[1], ctx.r7.u64 = k.r[2], ctx.r8.u64 = k.r[3], ctx.lr = saved.lr;
  Bejeweled3BgCallGuest(ctx, base, k.call);
  g_bj3_in_layer = false;
  for (uint32_t i = 0; i < 4; ++i) k.pen[i] = BgLoad32(base, gl + 80 + 4 * i);
  k.pen_on = *::rex::memory::GuestPtr(base, gl + 104);
  k.columns = slot == 5 && ColumnsIn(base, k.r3, k.gx, k.gy);
  if (k.columns) {  // Ice Storm's columns, the next thing the game draws
    g_bj3_in_layer = true;
    ctx.r3.u64 = k.r3, ctx.r4.u64 = gl, ctx.r5.u64 = 0, ctx.lr = saved.lr;
    Bejeweled3BgCallGuest(ctx, base, 0x829ACAD0u);
    g_bj3_in_layer = false;
  }
  FxCall(ctx, base, sub_8255F470, into);
  renut::gpu::native::SetLayerBlend(0);
  FxCall(ctx, base, sub_8240F5F0, gl);
  ++k.made, k.owner = k.r3 + slot + k.relic, k.x = k.gx, k.y = k.gy, k.at = now, g_refreshed = g_bj3_drawn_frames;
  if (slot == 1 && RlOn() && !k.busy && w == 1280 && h == 720 && RlSettled(now)) RlRecord(ctx, base, frame, k.img, now);
  ctx = saved;
  return true;
}
}  // namespace
// sub_8296D098 while the page turns (+304 is between two relics) or the screen slides in (curve +1712): the game moves each relic 780 to the side and 840 * curve +
// 60 * distance ^ 1.3 down (of 720) and darkens it; here one picture of the relic is moved. Both were drawn and worked out anew for each frame.
namespace {
int RelicSlide(PPCContext& ctx, uint8_t* base) {  // 0: at rest, 1: drawn, -1: as the game does it
  static const bool off = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/norelicslide.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
  static double last_rise = -1e9;
  static uint32_t moved = 0;
  const uint32_t screen = ctx.r3.u32, g = ctx.r4.u32, i = ctx.r5.u32, relic = i < 5 ? BgLoad32(base, screen + (506 + i) * 4) : 0, dev = BgLoad32(base, g + 112);
  const uint64_t page = uint64_t(BgLoad32(base, screen + 304)) << 32 | BgLoad32(base, screen + 308);
  double at;
  std::memcpy(&at, &page, 8);
  const double d = double(int32_t(i)) - at, ad = std::fabs(d);
  if (ad > 1.0) return 1;  // not to be seen
  if (off || !relic || !dev) return -1;
  const PPCContext saved = ctx;
  const uint32_t sp = ctx.r1.u32, frame = sp - 704;
  BgStore32(base, frame, sp);
  ctx.r1.u32 = frame;
  FxCall(ctx, base, sub_82420BD8, screen + 1712);
  const double rise = ctx.f1.f64;
  if (rise != last_rise) last_rise = rise, moved = g_bj3_drawn_frames;
  const uint32_t state = BgLoad32(base, relic + 12), w = BgLoad32(base, dev + 56), h = BgLoad32(base, dev + 60);
  int done = -1;
  if (ad == 0.0 && g_bj3_drawn_frames - moved > 2) done = 0;
  else if (state != 1 && state != 3 && BgLoad32(base, relic + 1852) == BgLoad32(base, relic + 1856) && w == 1280 && h == 720) {
    const auto now = std::chrono::steady_clock::now();
    const bool loop = g_rl.pics == 2 * kRlPics && g_rl.owner == screen + 1 + relic;
    auto* m = &g_bj3_slide[0];
    for (auto& x : g_bj3_slide) if (x.relic == relic) m = &x;
    if (m->relic != relic && g_bj3_slide[1].frame < m->frame) m = &g_bj3_slide[1];  // the one not used for longer
    const bool ready = m->relic == relic && m->img && BgLoad32(base, m->img + 8) && g_bj3_drawn_frames - m->frame <= 60;
    bool ok = loop || ready;
    if (!ok && !g_bj3_mask) {  // sub_8296AF48 draws the relic in its place; as fully shown as it gets (+1760)
      Kept& k = g_kept[1];
      const uint32_t s0 = BgLoad32(base, relic + 1760), s1 = BgLoad32(base, relic + 1764);
      BgStore32(base, relic + 1760, 0x3FF00000u), BgStore32(base, relic + 1764, 0);
      k.call = 0x8296AF48u, k.slot = 1, k.r3 = relic, k.gx = BgLoad32(base, g + 8), k.gy = BgLoad32(base, g + 12), k.dev = dev, k.w = w, k.h = h, k.ox = 0, k.relic = relic;
      k.due = 80, k.busy = true, k.vt = k.manager = 0;
      k.r[0] = saved.r6.u64, k.r[1] = saved.r7.u64, k.r[2] = k.r[3] = 0;
      ok = Renew(ctx, base, k, now) && RlMake(ctx, base, frame, m->holder, m->img, k.img, 255, 0, 0);
      k.owner = 0;
      BgStore32(base, relic + 1760, s0), BgStore32(base, relic + 1764, s1);
      m->relic = ok ? relic : 0;
    }
    if (ok) {
      if (loop) g_bj3_relic_loop = relic, g_bj3_relic_loop_frame = g_bj3_drawn_frames;
      const uint64_t show = uint64_t(BgLoad32(base, relic + 1760)) << 32 | BgLoad32(base, relic + 1764);
      double a;
      std::memcpy(&a, &show, 8);
      a = std::clamp(a, 0.0, 1.0);
      const uint32_t alpha = uint32_t(a * 255.0 + 0.5), c = uint32_t(std::max(0.0, 1.0 - ad * 0.6) * a * 255.0 + 0.5), gx = BgLoad32(base, g + 8), gy = BgLoad32(base, g + 12);
      uint32_t was[4];
      for (uint32_t n = 0; n < 4; ++n) was[n] = BgLoad32(base, g + 80 + 4 * n);
      uint8_t* const flags = ::rex::memory::GuestPtr(base, g + 104);
      const uint8_t colorize = *flags;
      *flags = 1;
      FxSetColor(ctx, base, g, frame + 600, c, c, c, alpha);
      BgStore32(base, g + 8, 0), BgStore32(base, g + 12, 0);
      FxCall(ctx, base, sub_8255F470, dev);
      renut::gpu::native::SetLayerBlend(2);
      if (alpha) RlDraw(ctx, base, frame + 616, g, loop ? RlNow(now) : m->img, kRlX + float(780.0 * d), kRlY + float(840.0 * rise + 60.0 * std::pow(ad, 1.2999999523162842)), 1.0f / kRlScale, 1.0f, 1.0f, kRlW, kRlH);
      FxCall(ctx, base, sub_8255F470, dev);
      renut::gpu::native::SetLayerBlend(0);
      BgStore32(base, g + 8, gx), BgStore32(base, g + 12, gy);
      *flags = colorize;
      FxSetColor(ctx, base, g, frame + 600, was[0], was[1], was[2], was[3]);
      if (!loop) m->frame = g_bj3_drawn_frames;
      done = 1;
    }
  }
  ctx = saved;
  return done;
}
}  // namespace
// call: the function being replaced, still to be called with its own r3..r5 (g in r4). True: drawn (from the picture).
bool Bj3Layer(PPCContext& ctx, uint8_t* base, uint32_t slot, uint32_t call) {
  static const char* const which = [] {
    static char b[16] = "01256";  // 3 and 4 (the ice columns, their snow) are drawn in every picture since 2026-12-20 18:20: at 12 a second they jumped
    if (std::FILE* f = std::fopen("ux0:data/bejeweled3/nolayers.txt", "rb")) { std::fclose(f); b[0] = 0; return b; }
    if (std::FILE* f = std::fopen("ux0:data/bejeweled3/layers.txt", "rb")) { const size_t n = std::fread(b, 1, 15, f); b[n] = 0; std::fclose(f); }
    return b;
  }();
  if (g_bj3_in_layer || slot > 6 || !std::strchr(which, char('0' + slot))) return false;
  uint32_t relic = 0;
  if (slot == 1 && !(ctx.r8.u32 & 255)) {
    const int moving = RelicSlide(ctx, base);
    if (moving) return moving > 0;
  }
  if (slot == 1) {  // sub_8296D098: only the relic in the middle, at rest (+304 the place between the pages); not its labels (r8)
    const uint64_t page = uint64_t(BgLoad32(base, ctx.r3.u32 + 304)) << 32 | BgLoad32(base, ctx.r3.u32 + 308);
    double at;
    std::memcpy(&at, &page, 8);
    if ((ctx.r8.u32 & 255) || at != double(ctx.r5.s32) || ctx.r5.u32 > 4) return false;
    relic = BgLoad32(base, ctx.r3.u32 + (506 + ctx.r5.u32) * 4);
    if (!relic) return false;
  }
  if (slot == 3) {
    const uint32_t c = ctx.r4.u32;
    g_layer_columns.board = ctx.r3.u32, g_layer_columns.gx = BgLoad32(base, c + 8), g_layer_columns.gy = BgLoad32(base, c + 12), g_layer_columns.frame = g_bj3_drawn_frames;
    if (g_kept[3].slot == 5 && g_kept[3].columns && g_kept[3].columns_frame == g_bj3_drawn_frames && g_kept[3].r3 == ctx.r3.u32) return true;
  }
  if (slot == 5 && g_rl.img[0] && g_bj3_drawn_frames - g_bj3_relic_loop_frame > 60) RlFree(ctx, base);
  if (slot == 4) g_bj3_ice_frame = g_bj3_drawn_frames;
  Kept& k = g_kept[slot >= 4 ? slot - 2 : slot & 1];  // slots 0 and 2, 1 and 3 belong to different modes and share a picture
  const uint32_t owner = ctx.r3.u32 + slot + relic, g = ctx.r4.u32, dev = BgLoad32(base, g + 112);
  if (!dev) return false;
  const uint32_t x = BgLoad32(base, g + 8), y = BgLoad32(base, g + 12), sw = BgLoad32(base, dev + 56), h = BgLoad32(base, dev + 60);
  uint32_t w = sw, ox = 0;  // the part of the screen in the picture
  bool calm = true;
  if (slot >= 4) {  // the board: at rest, not sliding, no hyperspace or end of the game
    const uint32_t board = ctx.r3.u32, vt = BgLoad32(base, board);
    for (const uint32_t at : {4724u, 4996u, 10808u}) calm = calm && !*::rex::memory::GuestPtr(base, board + at);
    if (calm) {
      const PPCContext was = ctx;
      const uint32_t sp = ctx.r1.u32, frame = sp - 256;
      BgStore32(base, frame, sp);
      ctx.r1.u32 = frame;
      Bejeweled3BgCallGuest(ctx, base, BgLoad32(base, vt + 700));
      const uint32_t bx = ctx.r3.u32;
      ctx.r3.u64 = board;
      Bejeweled3BgCallGuest(ctx, base, BgLoad32(base, vt + 704));
      const uint32_t by = ctx.r3.u32;
      FxCall(ctx, base, sub_82420BD8, board + 11056);
      calm = ctx.f1.f64 == 0.0 && bx == k.board_x && by == k.board_y;
      k.board_x = bx, k.board_y = by;
      ctx = was;
      if (slot == 4) {  // only the board's width
        w = std::min(sw, 736u);
        ox = uint32_t(std::clamp<int32_t>(int32_t(FxLoadF(base, g + 8)) + int32_t(bx) * int32_t(h) / 1200 - 61, 0, int32_t(sw - w)));
      }
    }
  }
  if (slot == 4 && k.seen_frame == g_bj3_drawn_frames && k.drawn_frame == g_bj3_drawn_frames) {  // 829B3408 draws it once more, added in red: "danger"
    const PPCContext was = ctx;
    const uint32_t sp = ctx.r1.u32, frame = sp - 256, colour = frame + 128;
    BgStore32(base, frame, sp);
    ctx.r1.u32 = frame;
    uint32_t c[4];
    for (uint32_t i = 0; i < 4; ++i) c[i] = BgLoad32(base, g + 80 + 4 * i);
    uint8_t* const flags = ::rex::memory::GuestPtr(base, g + 104);
    const uint8_t colorize = *flags;
    *flags = 1;
    FxSetColor(ctx, base, g, colour, c[0] * c[3] / 255, c[1] * c[3] / 255, c[2] * c[3] / 255, 255);
    BgStore32(base, g + 8, 0);
    BgStore32(base, g + 12, 0);
    FxCall(ctx, base, sub_8255F470, dev);
    renut::gpu::native::SetLayerBlend(5);
    FxCall(ctx, base, sub_8240D810, g, k.img, ox, 0);
    FxCall(ctx, base, sub_8255F470, dev);
    renut::gpu::native::SetLayerBlend(0);
    BgStore32(base, g + 8, x);
    BgStore32(base, g + 12, y);
    *flags = colorize;
    FxSetColor(ctx, base, g, colour, c[0], c[1], c[2], c[3]);
    ctx = was;
    return true;
  }
  // at rest: same place as the last frame, no fading colours on the stack
  const bool still = calm && x == k.seen_x && y == k.seen_y && g_bj3_drawn_frames - k.seen_frame <= 2 && BgLoad32(base, g + 48) == BgLoad32(base, g + 52);
  k.seen_x = x, k.seen_y = y, k.seen_frame = g_bj3_drawn_frames;
  if (((k.shown + k.live) & 1023) == 1023) REXLOG_INFO("[layer] slot {}: {} frames from the picture, renewed {} times, {} drawn as ever", slot, k.shown, k.made, k.live);
  if (!still && slot == 1) RlReset();
  if (!still || sw < 320 || sw > 2048 || h < 200 || h > 1200) { ++k.live; return false; }
  const PPCContext saved = ctx;
  const uint32_t sp = ctx.r1.u32, frame = sp - 704, gl = frame + 128, colour = frame + 600;
  BgStore32(base, frame, sp);
  ctx.r1.u32 = frame;
  // treasures on their way to the bucket: smoother
  const uint32_t state = relic ? BgLoad32(base, relic + 12) : 0;  // 1 and 3: pieces flying in, a relic completed
  const bool busy = slot == 0 ? BgLoad32(base, saved.r3.u32 + 1548) != BgLoad32(base, saved.r3.u32 + 1552) : slot != 1 || state == 1 || state == 3;
  const auto now = std::chrono::steady_clock::now();
  const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(now - k.at).count();
  const int64_t due = busy && slot < 4 ? 60 : 80;
  const bool lost = !k.img || BgLoad32(base, k.img + 8) == 0;
  const bool ahead = AheadOn() && (slot != 1 || !busy);  // renewed before the frames (Bj3LayersAhead); here only when it has to be
  const bool must = lost || k.owner != owner || k.x != x || k.y != y || age >= (ahead ? 6 : 2) * due ||
                    (slot == 5 && k.columns && !ColumnsIn(base, saved.r3.u32, x, y));
  k.call = call, k.slot = slot, k.r3 = saved.r3.u32, k.gx = x, k.gy = y, k.dev = dev, k.w = w, k.h = h, k.ox = ox, k.relic = relic, k.due = due, k.busy = busy;
  k.vt = BgLoad32(base, saved.r3.u32), k.manager = BgLoad32(base, saved.r3.u32 + 16);
  k.r[0] = saved.r5.u64, k.r[1] = saved.r6.u64, k.r[2] = saved.r7.u64, k.r[3] = saved.r8.u64;
  bool playing = false, fresh = false;
  if (slot == 1 && RlOn()) {
    FxCall(ctx, base, sub_82420BD8, saved.r3.u32 + 1712);
    const double rise = ctx.f1.f64;
    if (busy || rise != g_rl.rise || g_rl.owner != owner || g_rl.x != x || g_rl.y != y || w != 1280 || h != 720) RlReset();
    g_rl.owner = owner, g_rl.x = x, g_rl.y = y, g_rl.rise = rise;
    playing = g_rl.pics == 2 * kRlPics;
    for (int i = 0; i < kRlPics; ++i) if (playing && BgLoad32(base, g_rl.img[i] + 8) == 0) RlReset(), playing = false;  // a picture was lost
  }
  uint32_t shown = 0;
  if (playing) {
    g_bj3_relic_loop = relic, g_bj3_relic_loop_frame = g_bj3_drawn_frames;
    shown = RlStart(ctx, base, frame, dev, k.owner == owner && BgLoad32(base, k.img + 8) ? k.img : 0, now);
  } else if (must || (!ahead && age >= due && g_refreshed != g_bj3_drawn_frames)) {  // two pictures take turns
    if (g_bj3_mask && ahead) { k.want = true; ctx = saved; ++k.live; return false; }
    if (!Renew(ctx, base, k, now)) { ctx = saved; ++k.live; return false; }
    fresh = true;
  }
  uint32_t was[4];
  for (uint32_t i = 0; i < 4; ++i) was[i] = BgLoad32(base, g + 80 + 4 * i);
  uint8_t* const flags = ::rex::memory::GuestPtr(base, g + 104);
  const uint8_t colorize = *flags;
  *flags = 0;
  FxSetColor(ctx, base, g, colour, 255, 255, 255, 255);
  BgStore32(base, g + 8, 0);
  BgStore32(base, g + 12, 0);
  FxCall(ctx, base, sub_8255F470, dev);
  renut::gpu::native::SetLayerBlend(2);
  if (playing) {
    RlDraw(ctx, base, frame + 616, g, shown, kRlX, kRlY, 1.0f / kRlScale, 1.0f, 1.0f, kRlW, kRlH);
  } else if (slot == 6) {  // the top strip with the time bar's frame; below it only the left side: the column of extra time can reach far down
    const float top = float(h / 12 * 2), left = float(w / 5 * 2), rest = float(h / 12 * 10);
    RlDraw(ctx, base, frame + 616, g, k.img, float(w / 2), top * 0.5f, 1.0f, 0.0f, 0.0f, float(w / 2 * 2), top);
    RlDraw(ctx, base, frame + 616, g, k.img, left * 0.5f, top + rest * 0.5f, 1.0f, 0.0f, top, left, rest);
  } else {
    FxCall(ctx, base, sub_8240D810, g, k.img, ox, 0);
  }
  FxCall(ctx, base, sub_8255F470, dev);
  renut::gpu::native::SetLayerBlend(0);
  BgStore32(base, g + 8, x);
  BgStore32(base, g + 12, y);
  *flags = colorize;
  FxSetColor(ctx, base, g, colour, was[0], was[1], was[2], was[3]);
  if (slot == 5 && k.columns) k.columns_frame = g_bj3_drawn_frames;
  if (slot == 6) {  // what comes after the panel is drawn with the colour it leaves
    *flags = uint8_t(k.pen_on);
    FxSetColor(ctx, base, g, colour, k.pen[0], k.pen[1], k.pen[2], k.pen[3]);
  }
  if (slot == 5) {  // what 82A14078 does besides drawing: it asks for the board's overlay (ice ledge, multiplier, score texts) and leaves its own colour
    if (!fresh) FxCall(ctx, base, sub_823FC458, saved.r3.u32, 1);
    *flags = uint8_t(k.pen_on);
    FxSetColor(ctx, base, g, colour, k.pen[0], k.pen[1], k.pen[2], k.pen[3]);
  }
  ++k.shown, k.drawn_frame = g_bj3_drawn_frames;
  ctx = saved;
  return true;
}
// Before a frame's first drawing (Bj3FrameStart): the picture that is due longest is made now, when nothing has to be saved for it.
void Bj3LayersAhead(PPCContext& ctx, uint8_t* base) {
  g_bj3_mask = 0;
  if (!AheadOn() || g_bj3_in_layer) return;
  const auto now = std::chrono::steady_clock::now();
  Kept* next = nullptr;
  double most = 1.0;
  for (Kept& k : g_kept) {
    if (k.want && k.call && g_bj3_drawn_frames - k.seen_frame <= 1 && StillThere(base, k)) { next = &k; break; }
    if (!k.call || !k.img || (k.slot == 1 && k.busy) || g_bj3_drawn_frames - k.drawn_frame > 1 || !StillThere(base, k)) continue;  // shown from its picture in the last frame
    if (k.slot == 1 && g_rl.pics == 2 * kRlPics) continue;                                             // the relic plays from its loop
    const double late = double(std::chrono::duration_cast<std::chrono::milliseconds>(now - k.at).count()) / double(k.due);
    if (late >= most) most = late, next = &k;
  }
  if (!next) return;
  const PPCContext saved = ctx;
  const uint32_t sp = ctx.r1.u32, frame = sp - 704;
  BgStore32(base, frame, sp);
  ctx.r1.u32 = frame;
  g_bj3_no_overlay = true;
  next->want = false;
  Renew(ctx, base, *next, now);
  g_bj3_no_overlay = false;
  ctx = saved;
}
