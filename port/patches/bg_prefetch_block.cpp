// apply_vita_bg_prefetch.py
// The game's resource streams (app +1836): +60 the groups, 136 bytes each: +0 name, +28 state (0 not there, 2 on its way, 3 there). A background's animation needs two
// groups, BG_<place>_Common (the animation) and BG_<place>_720 (its pictures).
extern "C" REX_FUNC(sub_8244DEE8);  // (streams, path) -> the group that holds a file, -1: none
extern "C" REX_FUNC(sub_8244E548);  // (streams, group): on its way from now on, read by the loader thread
namespace {
struct BgNext { uint32_t bg = 0, streams = 0, group[2] = {}; bool asked = false; std::chrono::steady_clock::time_point since; };
BgNext g_bg_next[4];
uint32_t g_bg_next_at = 0;
uint32_t GroupAt(uint8_t* base, uint32_t streams, uint32_t group) { return BgLoad32(base, streams + 60) + group * 136; }
std::string GuestText(uint8_t* base, uint32_t s, bool wide) {  // std::string or std::wstring of the game
  const uint32_t n = std::min<uint32_t>(BgLoad32(base, s + 16), 250), p = BgLoad32(base, s + 20) < (wide ? 8u : 16u) ? s : BgLoad32(base, s);
  std::string t;
  for (uint32_t i = 0; p && i < n; ++i) t += char(*::rex::memory::GuestPtr(base, wide ? p + 2 * i + 1 : p + i));
  return t;
}
bool BgGroups(PPCContext& ctx, uint8_t* base, BgNext& b, const std::string& path, uint32_t* still = nullptr) {
  const uint32_t app = BgLoad32(base, 0x82FB23DCu);
  b.streams = app ? BgLoad32(base, app + 1836) : 0;
  if (!b.streams) return false;
  const PPCContext saved = ctx;
  const uint32_t sp = ctx.r1.u32, frame = sp - 512;
  BgStore32(base, frame, sp);
  for (uint32_t i = 0; i <= path.size(); ++i) *::rex::memory::GuestPtr(base, frame + 160 + i) = i < path.size() ? uint8_t(path[i]) : 0;
  BgStore32(base, frame + 112, frame + 160), BgStore32(base, frame + 128, uint32_t(path.size())), BgStore32(base, frame + 132, 255);
  ctx.r1.u32 = frame;
  ctx.r3.u64 = b.streams, ctx.r4.u64 = frame + 112;
  sub_8244DEE8(ctx, base);
  const uint32_t common = ctx.r3.u32;
  ctx = saved;
  if (common & 0xF0000000u) { REXLOG_INFO("[background] no group for '{}'", path); return false; }
  std::string name = GuestText(base, GroupAt(base, b.streams, common), false);
  const size_t end = name.rfind('_');
  if (end == std::string::npos) return false;
  const std::string place = name.substr(0, end);
  name = place + "_720";
  if (still)  // the still picture's group
    for (uint32_t d = 1; d <= 3; ++d)
      for (const uint32_t g : {common - d, common + d})
        if (g < 4096 && GuestText(base, GroupAt(base, b.streams, g), false) == place + "_FLAT_720") *still = g;
  for (uint32_t d = 1; d <= 3; ++d)  // its neighbour
    for (const uint32_t g : {common - d, common + d})
      if (g < 4096 && BgLoad32(base, GroupAt(base, b.streams, g) + 16) == name.size() && GuestText(base, GroupAt(base, b.streams, g), false) == name) {
        b.group[0] = common, b.group[1] = g;
        return true;
      }
  REXLOG_INFO("[background] no group '{}'", name);
  return false;
}
void BgAsk(PPCContext& ctx, uint8_t* base, uint32_t streams, uint32_t group) {
  const PPCContext saved = ctx;
  const uint32_t sp = ctx.r1.u32, frame = sp - 256;
  BgStore32(base, frame, sp);
  ctx.r1.u32 = frame;
  ctx.r3.u64 = streams, ctx.r4.u64 = group;
  sub_8244E548(ctx, base);
  ctx = saved;
}
bool BgThere(uint8_t* base, const BgNext& b) {
  for (const uint32_t g : b.group) if (BgLoad32(base, GroupAt(base, b.streams, g) + 28) != 3) return false;
  return true;
}
}  // namespace
static bool BgPrefetchOff() {
  static const bool off = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/nobgprefetch.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
  return off;
}
// The hyperspace (829BC638: its state is about to change). State 1 lasts 1.6 s; the board takes its next background two states later (82A35BF8: the next of the 19
// in the order of 82B0FFD8, names at 82B0FF80), and waited for the card there. Everything that background needs is asked for here.
void Bj3HyperspaceState(PPCContext& ctx, uint8_t* base) {
  const uint32_t warp = ctx.r3.u32, board = BgLoad32(base, warp + 8172);
  if (ctx.r4.u32 != 1 || BgLoad32(base, warp + 172) == 1 || !board || BgPrefetchOff()) return;
  const uint32_t bg = BgLoad32(base, board + 10480), at = BgLoad32(base, board + 10476);
  if (!bg || at >= 19) return;
  std::string path = GuestText(base, bg + 168, true);
  for (int up = 0; up < 2; ++up) {  // ...\backgrounds\<place>\<place>.pam
    const size_t dir = path.find_last_of("\\/");
    if (dir == std::string::npos) return;
    path.resize(dir);
  }
  std::string file;
  for (uint32_t p = BgLoad32(base, 0x82B0FF80u + BgLoad32(base, 0x82B0FFD8u + (at + 1) % 19 * 4) * 4); *::rex::memory::GuestPtr(base, p); ++p) file += char(*::rex::memory::GuestPtr(base, p));
  path += "\\" + file.substr(0, file.rfind('.')) + "\\" + file;
  BgNext b;
  uint32_t still = ~0u;
  if (!BgGroups(ctx, base, b, path, &still)) return;
  REXLOG_INFO("[background] next: '{}', groups {}, {}, {}", path, int32_t(still), b.group[0], b.group[1]);
  if (still != ~0u) BgAsk(ctx, base, b.streams, still);
  for (const uint32_t g : b.group) BgAsk(ctx, base, b.streams, g);
}
// a background has its still and will want its animation
void Bj3BackgroundComes(uint32_t bg) {
  if (BgPrefetchOff()) return;
  BgNext* b = nullptr;
  for (auto& x : g_bg_next) if (x.bg == bg) b = &x;
  if (!b) b = &g_bg_next[g_bg_next_at++ & 3];
  *b = BgNext{};
  b->bg = bg;
  b->since = std::chrono::steady_clock::now();
}
// A mode opens: the new board's background is loaded at once, as the game does, without waiting for the card. Waiting left it empty for
// 1-1.4 s, the mode menu's sky behind the falling gems (seen often once c98 took the load stall away). From the board's update (82A40A50):
// a board, or a class, it did not update before.
static std::chrono::steady_clock::time_point g_bg_board_at;
void Bj3BackgroundBoard(uint32_t board, uint32_t type) {
  static uint32_t was = 0, was_type = 0;
  if (board == was && type == was_type) return;
  was = board, was_type = type;
  g_bg_board_at = std::chrono::steady_clock::now();
}
// may its animation be made now? (called each time the game would make it)
bool Bj3BackgroundReady(uint8_t* base, uint32_t bg) {
  for (auto& b : g_bg_next) {
    if (b.bg != bg) continue;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - b.since).count();
    const bool board = g_bg_board_at.time_since_epoch().count() != 0 &&
                       (b.since > g_bg_board_at ? b.since - g_bg_board_at : g_bg_board_at - b.since) < std::chrono::milliseconds(1500);
    if (!board && (b.asked ? !BgThere(base, b) : true) && ms < 4000) return false;
    REXLOG_INFO("[background] {:08X}: groups {} and {} {} after {} ms{}", bg, b.group[0], b.group[1], b.asked && BgThere(base, b) ? "there" : "NOT there", ms,
                board ? " (a new board: not waited for)" : "");
    b = BgNext{};
    return true;
  }
  return true;
}
// before a frame
static void Bj3BackgroundPrefetch(PPCContext& ctx, uint8_t* base) {
  for (auto& b : g_bg_next) {
    if (!b.bg || b.asked) continue;
    // only where there will be one: animations allowed, and this background has one (+229; a pop-up, app +904, takes that back for as long as it is open)
    const uint32_t app = BgLoad32(base, 0x82FB23DCu);
    if (!*::rex::memory::GuestPtr(base, 0x82B1A578u) || !app || (!*::rex::memory::GuestPtr(base, b.bg + 229) && !BgLoad32(base, app + 904))) continue;
    if (BgLoad32(base, b.bg + 260) != 1 || !BgGroups(ctx, base, b, GuestText(base, b.bg + 168, true))) { b = BgNext{}; continue; }
    for (const uint32_t g : b.group) BgAsk(ctx, base, b.streams, g);
    b.asked = true;
  }
}
