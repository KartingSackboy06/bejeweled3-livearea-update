
// bejeweled3-vita (apply_vita_res_names.py, 2026-12-19): the game looks up its 2,706 resource names at every launch
// (sub_829099F8, five rounds): for each name seven maps, up to four spellings each (with the art size and the language
// added), every one a walk through a sorted tree that compares texts. 5-6 s on the Vita. Here one hash table per round
// holds every entry of the seven maps; the results are written to the same places in the same order.
// Off: ux0:data/bejeweled3/noresnames.txt. Check: resnamescheck.txt (the game's round runs afterwards; results compared).
extern "C" REX_FUNC(sub_829099F8);  // one round: every resource name looked up
extern "C" REX_FUNC(sub_82441508);  // resource manager, name -> image reference
extern "C" REX_FUNC(sub_828FC5A0);  // number -> resource name
extern "C" REX_FUNC(sub_8243EC38);  // owners' map [key]
namespace {
// The layout of this game's resource manager and tables.
constexpr uint32_t kRnNames = 2706, kRnSlots = 0x82B037F0, kRnIds = 0x82FAF990, kRnTypes = 7;
constexpr uint32_t kRnMaps = 20, kRnOwners = 148, kRnSuffixes[3] = {664, 608, 636};  // in the order the game tries them
constexpr uint32_t kRnOwner = 8, kRnImageRef = 284;                                  // in a resource
struct RnEntry { const uint8_t* key; uint32_t len, hash, value; };
bool g_rn_inside = false;

bool RnFile(const char* f) { std::FILE* h = std::fopen(f, "rb"); if (h) std::fclose(h); return h != nullptr; }
uint32_t RnHash(uint32_t h, const uint8_t* p, uint32_t n) {
  for (uint32_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
  return h;
}
uint32_t RnOfType(uint32_t h, uint32_t type) { h ^= type * 0x9E3779B9u; return (h ^ (h >> 15)) * 2654435761u; }
const uint8_t* RnText(uint8_t* base, uint32_t str, uint32_t& len) {  // a std::string of the game
  len = BgLoad32(base, str + 16);
  return ::rex::memory::GuestPtr(base, BgLoad32(base, str + 20) < 16 ? str : BgLoad32(base, str));
}
// Every entry of the map, in no particular order: fn(node).
template <class F>
void RnWalk(uint8_t* base, uint32_t map, F&& fn) {
  std::vector<uint32_t> todo{BgLoad32(base, BgLoad32(base, map + 4) + 4)};
  while (!todo.empty()) {
    const uint32_t n = todo.back();
    todo.pop_back();
    if (*::rex::memory::GuestPtr(base, n + 45)) continue;
    fn(n);
    todo.push_back(BgLoad32(base, n));
    todo.push_back(BgLoad32(base, n + 8));
  }
}
void RnRound(PPCContext& ctx, uint8_t* base, uint32_t mgr) {
  const PPCContext saved = ctx;
  ctx.r1.u64 = (ctx.r1.u32 - 512) & ~15u;
  BgStore32(base, ctx.r1.u32, saved.r1.u32);
  const uint32_t slot = ctx.r1.u32 + 256, text = ctx.r1.u32 + 288;
  // One search by the game for a name that does not exist: it makes its suffixes and its empty image on first use.
  BgStore32(base, text, 0x01000000);
  BgStore32(base, text + 16, 1);
  BgStore32(base, text + 20, 15);
  const uint32_t no_image = FxCall(ctx, base, sub_82441508, mgr, text);

  std::vector<RnEntry> entries;
  entries.reserve(8192);
  for (uint32_t t = 0; t < kRnTypes; ++t)
    RnWalk(base, mgr + kRnMaps + 16 * t, [&](uint32_t n) {
      RnEntry e;
      e.key = RnText(base, n + 12, e.len);
      e.hash = RnOfType(RnHash(2166136261u, e.key, e.len), t);
      e.value = BgLoad32(base, n + 40);
      entries.push_back(e);
    });
  uint32_t bits = 10;
  while ((1u << bits) < entries.size() * 2) ++bits;
  std::vector<int32_t> table(size_t(1) << bits, -1);
  const uint32_t mask = (1u << bits) - 1;
  for (size_t i = 0; i < entries.size(); ++i) {
    uint32_t at = entries[i].hash & mask;
    while (table[at] >= 0) at = (at + 1) & mask;
    table[at] = int32_t(i);
  }
  uint32_t slen[4] = {};
  const uint8_t* stext[4] = {};
  for (int k = 0; k < 3; ++k) stext[k] = RnText(base, mgr + kRnSuffixes[k], slen[k]);

  static std::vector<uint32_t> names;  // constant texts of the program
  if (names.empty())
    for (uint32_t i = 0; i < kRnNames; ++i) names.push_back(FxCall(ctx, base, sub_828FC5A0, i));
  for (uint32_t i = 0; i < kRnNames; ++i) {
    const uint8_t* name = ::rex::memory::GuestPtr(base, names[i]);
    const uint32_t len = uint32_t(std::strlen(reinterpret_cast<const char*>(name)));
    const uint32_t h = RnHash(2166136261u, name, len), owner = BgLoad32(base, kRnSlots + 4 * i);
    uint32_t hashes[4];
    for (int k = 0; k < 4; ++k) hashes[k] = slen[k] ? RnHash(h, stext[k], slen[k]) : h;
    uint32_t image = 0;
    for (uint32_t t = 0; t < kRnTypes; ++t) {
      int32_t hit = -1;
      for (int k = 0; k < 4 && hit < 0; ++k) {
        const uint32_t want = RnOfType(hashes[k], t);
        for (uint32_t at = want & mask; table[at] >= 0; at = (at + 1) & mask) {
          const RnEntry& e = entries[table[at]];
          if (e.hash != want || e.len != len + slen[k] || std::memcmp(e.key, name, len) ||
              (slen[k] && std::memcmp(e.key + len, stext[k], slen[k]))) continue;
          hit = table[at];
          break;
        }
      }
      const uint32_t res = hit < 0 ? 0 : entries[hit].value;
      if (!res) continue;
      BgStore32(base, res + kRnOwner, owner);
      BgStore32(base, slot, owner);
      BgStore32(base, FxCall(ctx, base, sub_8243EC38, mgr + kRnOwners, slot), res);
      if (t == 0) image = res;
    }
    BgStore32(base, kRnIds + 4 * i, image ? image + kRnImageRef : no_image);
  }
  ctx = saved;
}
// Everything a round writes: the image of every name, the owner of every resource, the owners' map.
std::vector<uint32_t> RnState(uint8_t* base, uint32_t mgr) {
  std::vector<uint32_t> v;
  for (uint32_t i = 0; i < kRnNames; ++i) v.push_back(BgLoad32(base, kRnIds + 4 * i));
  for (uint32_t t = 0; t < kRnTypes; ++t)
    RnWalk(base, mgr + kRnMaps + 16 * t, [&](uint32_t n) { const uint32_t r = BgLoad32(base, n + 40); v.push_back(r ? BgLoad32(base, r + kRnOwner) : 0); });
  std::vector<uint32_t> todo{BgLoad32(base, BgLoad32(base, mgr + kRnOwners + 4) + 4)};
  while (!todo.empty()) {
    const uint32_t n = todo.back();
    todo.pop_back();
    if (*::rex::memory::GuestPtr(base, n + 21)) continue;
    v.push_back(BgLoad32(base, n + 12));
    v.push_back(BgLoad32(base, n + 16));
    todo.push_back(BgLoad32(base, n));
    todo.push_back(BgLoad32(base, n + 8));
  }
  return v;
}
}  // namespace
bool Bejeweled3ResNames(PPCContext& ctx, uint8_t* base) {
  static const bool off = RnFile("ux0:data/bejeweled3/noresnames.txt"), check = RnFile("ux0:data/bejeweled3/resnamescheck.txt");
  if (off || g_rn_inside) return false;
  const uint32_t mgr = ctx.r3.u32;
  const auto t0 = std::chrono::steady_clock::now();
  RnRound(ctx, base, mgr);
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  if (!check) {
    REXLOG_INFO("[resnames] a round took {:.1f} ms", ms);
    return true;
  }
  const std::vector<uint32_t> ours = RnState(base, mgr);
  const PPCContext saved = ctx;
  g_rn_inside = true;
  sub_829099F8(ctx, base);
  g_rn_inside = false;
  ctx = saved;
  const std::vector<uint32_t> game = RnState(base, mgr);
  size_t wrong = ours.size() == game.size() ? 0 : 1, images = 0;
  for (size_t i = 0; i < std::min(ours.size(), game.size()); ++i) wrong += ours[i] != game[i];
  for (uint32_t i = 0; i < kRnNames; ++i) images += game[i] != 0x82B4F8BC;
  REXLOG_INFO("[resnamescheck] {} words compared, {} differ; {} of {} names are images", game.size(), wrong, images, kRnNames);
  return true;
}
