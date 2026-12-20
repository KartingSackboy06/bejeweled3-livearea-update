
// bejeweled3-vita (apply_vita_res_path.py, 2026-12-19): sub_8243FA40, the name of the resource with a given file path.
// The game walks the seven resource maps and for every entry copies its path, makes it upper case letter by letter and
// compares: some 80 searches for one board background, 3 s on the Vita. Here the same walk compares in place.
// (manager r4, path std::string r5 -> std::string r3.) Off: norespath.txt. Check: respathcheck.txt.
extern "C" REX_FUNC(sub_8243FA40);
extern "C" REX_FUNC(sub_822C0BA0);  // std::string(const char*)
namespace {
bool g_rp_inside = false;
uint8_t RpUpper(uint8_t c) { return c >= 'a' && c <= 'z' ? uint8_t(c - 32) : c; }
// The first entry in the game's order whose path is `want` (upper case, '\' for '/'); 0: none.
uint32_t RpFind(uint8_t* base, uint32_t mgr, const uint8_t* want, uint32_t len, uint32_t& walked) {
  for (uint32_t t = 0; t < kRnTypes; ++t) {
    const uint32_t head = BgLoad32(base, mgr + kRnMaps + 16 * t + 4);
    for (uint32_t n = BgLoad32(base, head); n != head;) {
      ++walked;
      const uint32_t res = BgLoad32(base, n + 40);
      const uint8_t* p = ::rex::memory::GuestPtr(base, BgLoad32(base, res + 44));
      uint32_t i = 0;
      while (i < len && p[i] && RpUpper(p[i]) == want[i]) ++i;
      if (i == len && !p[i]) return res;
      // the next node in order
      uint32_t r = BgLoad32(base, n + 8);
      if (!*::rex::memory::GuestPtr(base, r + 45)) {
        for (uint32_t l; !*::rex::memory::GuestPtr(base, (l = BgLoad32(base, r)) + 45);) r = l;
        n = r;
      } else {
        uint32_t up = BgLoad32(base, n + 4);
        while (!*::rex::memory::GuestPtr(base, up + 45) && BgLoad32(base, up + 8) == n) { n = up; up = BgLoad32(base, up + 4); }
        n = up;
      }
    }
  }
  return 0;
}
}  // namespace
bool Bejeweled3ResPath(PPCContext& ctx, uint8_t* base) {
  static const bool off = RnFile("ux0:data/bejeweled3/norespath.txt"), check = RnFile("ux0:data/bejeweled3/respathcheck.txt");
  if (off || g_rp_inside) return false;
  const uint32_t dest = ctx.r3.u32, mgr = ctx.r4.u32;
  uint32_t len = 0;
  const uint8_t* path = RnText(base, ctx.r5.u32, len);
  uint8_t want[512];
  if (len > sizeof want) return false;
  for (uint32_t i = 0; i < len; ++i) { const uint8_t c = RpUpper(path[i]); want[i] = c == '/' ? uint8_t('\\') : c; }
  static uint32_t searches = 0, walked = 0, differ = 0;
  static double ms = 0;
  const auto t0 = std::chrono::steady_clock::now();
  const uint32_t res = RpFind(base, mgr, want, len, walked);
  ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  const uint32_t name = res ? BgLoad32(base, res + 32) : 0x820015D9u;  // none: the game's empty text
  if (++searches % 64 == 0)
    REXLOG_INFO("[respath] {} searches, {} entries looked at, {:.1f} ms in all{}", searches, walked, ms, check ? fmt::format("; {} differ", differ) : std::string());
  if (check) {
    g_rp_inside = true;
    sub_8243FA40(ctx, base);
    g_rp_inside = false;
    uint32_t n = 0;
    const uint8_t* game = RnText(base, dest, n);
    const char* ours = reinterpret_cast<const char*>(::rex::memory::GuestPtr(base, name));
    differ += n != std::strlen(ours) || std::memcmp(game, ours, n) != 0;
    return true;
  }
  ctx.r3.u64 = dest;
  ctx.r4.u64 = name;
  sub_822C0BA0(ctx, base);
  ctx.r3.u64 = dest;
  return true;
}
