
// bejeweled3-vita (apply_vita_sky_defer.py, 2026-12-19): a background whose still picture is shown (Bejeweled3StaticBackground)
// advances its animation only when the picture is about to be rendered again, or after kSkyMost updates' worth of time when
// it is hidden. The main menu's wide panorama keeps the game's own still (Bejeweled3BgRefresh), so its animation never shows:
// it does not advance at all (the game updates it in the mode selection as well: 16 % of the main thread there). The game's update (sub_82A63150) advances every part
// and walks the whole tree 100 times a second, for a picture made 12 times a second. The time is added up, so the
// animation keeps its speed; particle effects hanging on parts, if there are any, still get all their steps. Off: noskydefer.txt.
extern "C" REX_FUNC(sub_82420BD8);  // CurvedVal -> its value
extern "C" REX_FUNC(sub_8242DE88);  // the animation's effects: placed on their parts
extern "C" REX_FUNC(sub_8242E190);  // ... and advanced
namespace {
constexpr float kSkyMost = 60.0f;  // updates' worth of time at most (100 a second)
constexpr float kSkyStep = 3.0f;   // per advance: no more than one animation frame (30 a second), so none is jumped over
constexpr uint32_t kSkyFlag = 0x82B4F8B4u;  // -> app; its byte +1576: the animation's Update does not advance by itself
struct Sky { uint32_t bg = 0, pam = 0; float units = 0; uint32_t updates = 0, runs = 0; };
Sky g_skies[4];
uint32_t g_sky_next = 0;
Sky* SkyOf(uint32_t bg) {
  for (auto& s : g_skies) if (s.bg == bg) return &s;
  return nullptr;
}
bool SkyHasEffects(uint8_t* base, uint32_t part) {  // as bganim::HasEffects (bganim_block.h)
  if (int32_t((BgLoad32(base, part + 104) - BgLoad32(base, part + 100)) & ~63u) > 0) return true;
  for (uint32_t c = BgLoad32(base, part + 80), end = BgLoad32(base, part + 84); c < end; c += 120)
    if (const uint32_t p = BgLoad32(base, c + 4))
      if (SkyHasEffects(base, p)) return true;
  return false;
}
void SkyRun(PPCContext& ctx, uint8_t* base, Sky& s) {
  if (s.units <= 0) return;
  ++s.runs;
  const uint32_t pam = s.pam, vt = BgLoad32(base, pam), app = BgLoad32(base, kSkyFlag);
  uint8_t* const flag = ::rex::memory::GuestPtr(base, app + 1576);
  const uint8_t saved = *flag;
  *flag = 1;
  float acc = FxLoadF(base, s.bg + 320) + s.units;
  while (s.units > 0) {
    const float step = std::min(s.units, kSkyStep);
    s.units -= step;
    ctx.fpscr.disableFlushMode();
    ctx.r3.u64 = pam;
    ctx.f1.f64 = double(step);
    Bejeweled3BgCallGuest(ctx, base, BgLoad32(base, vt + 96));
  }
  const int n = int(acc);
  FxStoreF(base, s.bg + 320, acc - float(n));
  const uint32_t root = BgLoad32(base, pam + 396);
  const bool effects = n > 1 && root && !*::rex::memory::GuestPtr(base, pam + 2986) && SkyHasEffects(base, root);
  for (int i = 1; effects && i < n; ++i) {
    ctx.r3.u64 = pam; ctx.r4.u64 = root; ctx.r5.u64 = 0; sub_8242DE88(ctx, base);
    ctx.r3.u64 = pam; ctx.r4.u64 = root; ctx.r5.u64 = 0; sub_8242E190(ctx, base);
  }
  if (n > 0) {
    ctx.r3.u64 = pam;
    Bejeweled3BgCallGuest(ctx, base, BgLoad32(base, vt + 88));
  }
  *flag = saved;
}
}  // namespace
// In the background's update, before it advances the animation. true = the time was noted (or used up) here.
bool Bejeweled3SkyDefer(PPCContext& ctx, uint8_t* base, uint32_t bg, bool first) {
  static const bool on = !RnFile("ux0:data/bejeweled3/noskydefer.txt");
  Sky* s = on ? SkyOf(bg) : nullptr;
  if (!s) return false;
  if (first || s->pam != BgLoad32(base, bg + 224)) { *s = Sky{}; return false; }
  if (++s->updates == 2000) {
    REXLOG_INFO("[sky] background {:08X} ({} wide): {} updates, advanced {} times", bg, int32_t(BgLoad32(base, bg + 52)), s->updates, s->runs);
    s->updates = s->runs = 0;
  }
  const uint32_t app = BgLoad32(base, 0x82FB23DCu);
  if (app && int32_t(BgLoad32(base, bg + 52)) > int32_t(BgLoad32(base, app + 1628))) return true;  // never rendered again
  ctx.r3.u64 = bg + 328;
  sub_82420BD8(ctx, base);
  s->units += float(ctx.f1.f64) * FxLoadF(base, bg + 324);
  if (s->units >= kSkyMost) SkyRun(ctx, base, *s);
  return true;
}
// Its still picture was drawn: from now on the updates may wait.
void Bejeweled3SkySeen(uint8_t* base, uint32_t bg) {
  if (SkyOf(bg)) return;
  Sky& s = g_skies[g_sky_next++ & 3];
  s = Sky{};
  s.bg = bg;
  s.pam = BgLoad32(base, bg + 224);
}
// Before the picture is rendered again.
void Bejeweled3SkyCatchUp(PPCContext& ctx, uint8_t* base, uint32_t bg) {
  Sky* s = SkyOf(bg);
  if (s && s->pam == BgLoad32(base, bg + 224)) SkyRun(ctx, base, *s);
}
