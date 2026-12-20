// bejeweled3-vita (apply_vita_quest.py, 2026-12-19): the turning temple behind the Quest screen's relics is drawn into a picture of its own 12 times a
// second (bejeweled3_background_fps, as every animated background) and the picture is shown in between. While the screen slides in, the game draws it as
// ever. Off: ux0:data/bejeweled3/nobackdrop.txt.
extern "C" REX_FUNC(sub_8240A120);  // Graphics3D: push a matrix
extern "C" REX_FUNC(sub_8240A178);  // Graphics3D: pop it
// g3d / matrix: the matrix the game has pushed (0: none); target: the scene's Draw.
// A picture drawn with see-through layers keeps alpha below 1 there and would be shown too dark (clouds). So it starts black at full alpha and the drawing leaves
// its alpha alone (blend mode 6; before 2026-12-20: black at full alpha added at the end, which went to the screen and back once more). w = 0: done.
namespace renut::gpu::native { void SetLayerBlend(int mode); }
extern "C" REX_FUNC(sub_8255F470);  // device: send the batch
static void Bj3PictureSolid(PPCContext& ctx, uint8_t* base, uint32_t g, uint32_t colour, uint32_t w, uint32_t h) {
  const uint32_t dev = BgLoad32(base, g + 112);
  if (w) {
    FxSetColor(ctx, base, g, colour, 0, 0, 0, 255);
    FxCall(ctx, base, sub_8240A9D8, g, 0, 0, w, h);
    FxSetColor(ctx, base, g, colour, 255, 255, 255, 255);
  }
  if (dev) FxCall(ctx, base, sub_8255F470, dev);
  renut::gpu::native::SetLayerBlend(w ? 6 : 0);
}
void Bejeweled3BgSolid(PPCContext& ctx, uint8_t* base, uint32_t g, uint32_t colour, uint32_t picture) {  // for Bejeweled3BgRefresh
  Bj3PictureSolid(ctx, base, g, colour, picture ? BgLoad32(base, picture + 44) : 0, picture ? BgLoad32(base, picture + 48) : 0);
}
// The temple's pillars and floor (8296D990: a mesh of 12,400 corners, see-through, ~10 ms of GPU) turn only with the page (+304) and the screen's
// sliding in (+1712). At rest they are in the picture as well; while they turn, the game draws them. Off: notemplepic.txt.
extern "C" REX_FUNC(__imp__sub_8296D990);
static struct { uint32_t quest = 0, rest = 0, frame = 0; uint64_t page = 0; double rise = -1; bool in_picture = false; uint32_t shown = 0, skipped = 0, live = 0; } g_bj3_temple;
static uint64_t Bj3TemplePage(uint8_t* base, uint32_t quest) { return uint64_t(BgLoad32(base, quest + 304)) << 32 | BgLoad32(base, quest + 308); }
static double Bj3TempleRise(PPCContext& ctx, uint8_t* base, uint32_t quest) {
  const PPCContext was = ctx;
  FxCall(ctx, base, sub_82420BD8, quest + 1712);
  const double v = ctx.f1.f64;
  ctx = was;
  return v;
}
static bool Bj3TempleRests(PPCContext& ctx, uint8_t* base) {
  static const bool off = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/notemplepic.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
  auto& t = g_bj3_temple;
  return !off && t.quest && t.rest >= 4 && g_bj3_drawn_frames - t.frame <= 2 && Bj3TemplePage(base, t.quest) == t.page && Bj3TempleRise(ctx, base, t.quest) == t.rise;
}
REX_HOOK_RAW(sub_8296D990) {  // r3 the Quest screen, r4 Graphics
  auto& t = g_bj3_temple;
  const uint32_t quest = ctx.r3.u32;
  const uint64_t page = Bj3TemplePage(base, quest);
  const double rise = Bj3TempleRise(ctx, base, quest);
  const bool same = t.quest == quest && t.page == page && t.rise == rise && g_bj3_drawn_frames - t.frame <= 2;
  t.rest = same ? t.rest + 1 : 0;
  t.quest = quest, t.page = page, t.rise = rise, t.frame = g_bj3_drawn_frames;
  if (((t.skipped + t.live) & 511) == 511) REXLOG_INFO("[temple] {} frames from the picture, {} drawn", t.skipped, t.live);
  if (t.in_picture && t.shown == g_bj3_drawn_frames) { ++t.skipped; return; }
  ++t.live;
  __imp__sub_8296D990(ctx, base);
}
bool Bj3QuestBackdrop(PPCContext& ctx, uint8_t* base, uint32_t g3d, uint32_t matrix, uint32_t target) {
  static const bool off = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/nobackdrop.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
  static const int32_t fps = std::clamp<int32_t>(REXCVAR_GET(bejeweled3_background_fps), 0, 60);
  static struct { uint32_t holder = 0, img = 0, pam = 0, x = 0, y = 0, seen_x = 0, seen_y = 0, kept = 0, moving = 0, made = 0; std::chrono::steady_clock::time_point at; } k;
  const uint32_t pam = ctx.r3.u32, g = ctx.r4.u32, dev = BgLoad32(base, g + 112);
  if (off || fps <= 0 || !pam || !dev) return false;
  const uint32_t x = BgLoad32(base, g + 8), y = BgLoad32(base, g + 12), w = BgLoad32(base, dev + 56), h = BgLoad32(base, dev + 60);
  const bool still = x == k.seen_x && y == k.seen_y;
  ++(still ? k.kept : k.moving);
  if (((k.kept + k.moving) & 511) == 0) REXLOG_INFO("[backdrop] {} frames at rest, {} moving, drawn {} times", k.kept, k.moving, k.made);
  k.seen_x = x, k.seen_y = y;
  if (!still || w < 320 || w > 2048 || h < 200 || h > 1200) return false;
  const uint64_t lr = ctx.lr, r3 = ctx.r3.u64, r4 = ctx.r4.u64;
  const uint32_t sp = ctx.r1.u32, frame = sp - 704, gl = frame + 128;
  BgStore32(base, frame, sp);
  ctx.r1.u32 = frame;
  const auto now = std::chrono::steady_clock::now();
  bool popped = false;
  const bool lost = !k.img || BgLoad32(base, k.img + 8) == 0;
  const bool temple = Bj3TempleRests(ctx, base);
  if (lost || temple != g_bj3_temple.in_picture || k.pam != pam || k.x != x || k.y != y || now - k.at >= std::chrono::microseconds(1000000 / fps)) {
    if (!k.holder) {
      k.holder = FxCall(ctx, base, sub_82316958, 16);
      for (uint32_t i = 0; k.holder && i < 16; i += 4) BgStore32(base, k.holder + i, 0);
    }
    if (k.holder && lost) {
      k.img = FxCall(ctx, base, sub_8243A970, k.holder, w, h, 0, 0);
      REXLOG_INFO("[backdrop] a picture of {}x{} for the Quest screen's temple: {:X}", w, h, k.img);
    }
    if (!k.img) { ctx.r1.u32 = sp; ctx.r3.u64 = r3; ctx.r4.u64 = r4; ctx.lr = lr; return false; }
    Bj3PictureFresh(base, dev, k.img);
    FxCall(ctx, base, sub_8240F390, gl, k.img);
    FxCall(ctx, base, sub_82409BD8, gl, 1);
    FxCall(ctx, base, sub_82409BD0, gl, 0);
    Bj3PictureSolid(ctx, base, gl, frame + 600, w, h);
    BgStore32(base, gl + 8, x);
    BgStore32(base, gl + 12, y);
    ctx.r3.u64 = pam; ctx.r4.u64 = gl; ctx.lr = 0x8296DCACu;
    Bejeweled3BgCallGuest(ctx, base, target);
    if (g3d && matrix) {  // the picture has the matrix in it. Taken off through the picture's own Graphics3D (+120): the screen's would go back to the screen
      const uint32_t own = BgLoad32(base, gl + 120);
      FxCall(ctx, base, sub_8240A178, own ? own : g3d);
      popped = true;
    }
    if (temple) FxCall(ctx, base, __imp__sub_8296D990, g_bj3_temple.quest, gl);
    g_bj3_temple.in_picture = temple;
    Bj3PictureSolid(ctx, base, gl, frame + 600, 0, 0);
    FxCall(ctx, base, sub_8240F5F0, gl);
    ++k.made, k.pam = pam, k.x = x, k.y = y, k.at = now;
  }
  if (g3d && matrix && !popped) FxCall(ctx, base, sub_8240A178, g3d);
  uint32_t colour[4];
  for (uint32_t i = 0; i < 4; ++i) colour[i] = BgLoad32(base, g + 80 + 4 * i), BgStore32(base, g + 80 + 4 * i, 255);
  uint8_t* const colorize = ::rex::memory::GuestPtr(base, g + 104);
  const uint8_t was = *colorize;
  *colorize = 0;
  BgStore32(base, g + 8, 0);
  BgStore32(base, g + 12, 0);
  FxCall(ctx, base, sub_8240D810, g, k.img, 0, 0);
  g_bj3_temple.shown = g_bj3_drawn_frames;
  BgStore32(base, g + 8, x);
  BgStore32(base, g + 12, y);
  *colorize = was;
  for (uint32_t i = 0; i < 4; ++i) BgStore32(base, g + 80 + 4 * i, colour[i]);
  if (g3d && matrix) FxCall(ctx, base, sub_8240A120, g3d, matrix, 1);
  ctx.r1.u32 = sp; ctx.r3.u64 = r3; ctx.r4.u64 = r4; ctx.lr = lr;
  return true;
}
