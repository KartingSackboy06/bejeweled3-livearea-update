
// The Achievements button (2026-12-22, the user: "the achievement button on main menu and other places do nothing, shows all the xbox related
// achievements in a custom menu instead like what you did on selecting frame rate"; "if there's an achievement menu in the game, use it, else make
// it"). The game has none of its own: on the Xbox 360 the button opened the console's Guide (XamShowAchievementsUI); the game's Badges (Records)
// are its own collection, not the achievements. The SDK's XamShowAchievementsUI calls bj3_achievements_open(); the box is drawn by the game
// with its own dialog frame, fonts and prompt picture (bj3sel::Pen, the frame rate box's), at the end of the game's frame. While it is open the
// game gets no buttons or taps; it closes on the release of the button, and the game gets its buttons back only once all are up (else the press
// that closed it would reach the game's button underneath and open the box again).
#if defined(__vita__)
#include <rex/system/kernel_state.h>
#include <rex/ui/imgui_dialog.h>
extern "C" uint32_t bj3_pad_raw(void);
extern "C" int bj3_menu_take_tap(float* x, float* y);
extern "C" REX_FUNC(__imp__sub_823FE038);  // SexyAppBase::PlaySample(id): the app's vtable +204 (sound manager +1376 -> instance -> Play)
namespace bj3ach {
struct Row { rex::system::AchievementInfo info; std::string name, text; char grade; bool got; };
std::mutex g_mutex;
std::vector<Row> g_rows;
std::atomic<int> g_state{0};  // 0 closed, 1 open, 2 closing (waits for all buttons up)
std::atomic<int> g_tab{0};    // 0 Achievements, 1 Stats
int g_page = 0, g_got = 0;
uint32_t g_was = 0;
constexpr int kPerPage = 5, kTabs = 2;
constexpr const char* kTabNames[kTabs] = {"Achievements", "Stats"};
// The game's Records look (2026-12-22, the user, with a picture of Records / Stats: "make a stats page that we can switch between the achievement
// menu and the stats menu"): the Records dialog frame, two of its tabs on top (L / R glyphs at their sides), a light panel joined to the chosen
// tab. Achievements: each in a dark box, its name in the game's yellow; under the panel the count and page. Stats: the game's own Stats tab's
// values in three dark boxes, as it groups them. Then the OK and Back prompts. 1280 x 720.
// Laid out even about the middle (2026-12-22, the user: "the layout of the page looks odd and uneven"): the tab row is the leaderboard's
// L button (its copper sleeve, pink arrow and letter), the two tabs, its R button, equal gaps; the panel is the same on both pages (the
// Achievements' count line inside it, the Stats boxes spread over all of it), the prompts under it.
constexpr bj3sel::Box kFrame{170, 20, 940, 680};
constexpr int kTabW = 240, kTabH = 97, kTabGap = 10, kSleeveW = 93, kSleeveH = 61, kSleeveGap = 14;
constexpr int kRowX0 = 640 - (2 * kSleeveW + 2 * kSleeveGap + 2 * kTabW + kTabGap) / 2;  // the L sleeve's left edge
constexpr int kTabX = kRowX0 + kSleeveW + kSleeveGap, kTabY = 64, kTabMid = kTabY + 43, kNextX = kTabX + 2 * kTabW + kTabGap + kSleeveGap;
constexpr bj3sel::Box kPanel{kFrame.x + 46, kTabY + kTabH - 8, kFrame.w - 92, 598 - (kTabY + kTabH - 8)};
constexpr int kIn = 14, kRowH = 70, kRowGap = 8, kRowTop = kPanel.y + kIn, kRowX = kPanel.x + kIn, kRowW = kPanel.w - 2 * kIn;
constexpr int kListEnd = kRowTop + kPerPage * kRowH + (kPerPage - 1) * kRowGap;
constexpr int kSumY = kListEnd + (kPanel.y + kPanel.h - kListEnd) / 2 + 8, kPromptY = 626;  // (the user, twice: the prompts a bit higher)  // the count's line, the prompts' middle
constexpr bj3sel::Box kPrev{kPanel.x + 10, kSumY - 32, 60, 44}, kNext{kPanel.x + kPanel.w - 70, kSumY - 32, 60, 44},
                      kOk{440, kPromptY - 30, 400, 60}, kLBox{kRowX0, kTabMid - 35, kSleeveW, 70}, kRBox{kNextX, kTabMid - 35, kSleeveW, 70};
// A row: the icon at the left, the text beside it, the trophy cup at the right (the icon and the cup on ImGui's layer, bejeweled3_ach_icons.cpp,
// at these same places).
constexpr int kIconPad = 8;
constexpr int kIcon = kRowH - 2 * kIconPad, kIconX = kRowX + 12, kTextX = kIconX + kIcon + 18, kCup = 50, kCupX = kRowX + kRowW - 16 - kCup,
              kTextW = kCupX - 14 - kTextX;
// The leaderboard's text colours (2026-12-22, the user: "see the text, apply the right color and text again"; then: too small, no shadow, the
// titles without the magenta glow): bj3sel::kTitleLook / kRowYellow / kRowWhite in the bigger dialog fonts, locked rows faded.
constexpr uint32_t kYellow = 0xFDF170, kLocked = 0xC8B8A0;
constexpr bj3sel::Pen::Look kRowLocked{kLocked, 255, 0x6A4101, 200, 0x2A1400, 150};
constexpr bj3sel::Box Tab(int i) { return {kTabX + i * (kTabW + kTabGap), kTabY, kTabW, kTabH}; }

void Load() {
  std::vector<Row> rows;
  int got = 0;
  if (auto* ks = REX_KERNEL_STATE()) {
    const auto& am = ks->achievements();
    for (const auto& a : am.ListAchievements()) {
      const bool u = am.IsUnlocked(a.id);
      std::string text = u || a.unachieved_description.empty() ? a.description : a.unachieved_description;
      // the trophy's grade as in the trophy pack (trophies_vita.cpp grade_for)
      const char grade = a.gamerscore >= 50 ? 'G' : a.gamerscore >= 20 ? 'S' : 'B';
      rows.push_back({a, a.label, text, grade, u});
      got += u;
    }
  }
  std::lock_guard lock(g_mutex);
  g_rows = std::move(rows), g_got = got, g_page = 0;
  g_tab.store(0);
}
// The game's own button sounds for both boxes (the user, 2026-12-22: "add UI sounds like the game for the UI, both frame rate and achievement").
// Asked for from any thread (the frame rate box reads its buttons on ImGui's), played here on the game's thread at the end of its frame.
// 0 SOUND_BUTTON_PRESS (open, OK), 1 SOUND_BUTTON_MOUSEOVER (another choice, another page). The ids are looked up by name once: resource
// number -> name (sub_828FC5A0), its variable in the table at 0x82B037F0 (apply_vita_res_names.py's kRnSlots), the id in that variable.
std::atomic<uint32_t> g_sounds{0};
void PlaySounds(PPCContext& ctx, uint8_t* base) {
  const uint32_t want = g_sounds.exchange(0);
  if (!want) return;
  static int32_t ids[2] = {-2, -2};
  if (ids[0] == -2) {
    static const char* const kNames[2] = {"SOUND_BUTTON_PRESS", "SOUND_BUTTON_MOUSEOVER"};
    ids[0] = ids[1] = -1;
    for (uint32_t i = 0; i < 2706; ++i) {
      const char* name = reinterpret_cast<const char*>(::rex::memory::GuestPtr(base, FxCall(ctx, base, sub_828FC5A0, i)));
      for (int k = 0; k < 2; ++k)
        if (!std::strcmp(name, kNames[k])) ids[k] = int32_t(BgLoad32(base, BgLoad32(base, 0x82B037F0u + 4 * i)));
    }
    REXLOG_INFO("[boxsound] press {}, move {}", ids[0], ids[1]);
  }
  const uint32_t app = BgLoad32(base, 0x82FB23DCu);
  if (!app || !BgLoad32(base, app + 1376)) return;
  for (int k = 0; k < 2; ++k)
    if ((want >> k & 1) && ids[k] >= 0) FxCall(ctx, base, __imp__sub_823FE038, app, uint32_t(ids[k]));
}
std::atomic<bool> g_fps_ok{false};  // the frame rate menu may open: the main menu alone, settled, no game dialog, no Achievements box
int Pages() { return std::max(1, int((g_rows.size() + kPerPage - 1) / kPerPage)); }
// Latin-1 only (the game's fonts and String()): other letters become '?'
std::string Plain(const std::string& s, size_t room) {
  std::string out;
  for (size_t i = 0; i < s.size() && out.size() < room; ++i) {
    const uint8_t c = uint8_t(s[i]);
    if (c < 0x80) { out += char(c); continue; }
    uint32_t cp = 0; int more = 0;
    if ((c & 0xE0) == 0xC0) cp = c & 0x1F, more = 1; else if ((c & 0xF0) == 0xE0) cp = c & 0x0F, more = 2; else if ((c & 0xF8) == 0xF0) cp = c & 0x07, more = 3; else continue;
    for (int k = 0; k < more && i + 1 < s.size(); ++k) cp = cp << 6 | (uint8_t(s[++i]) & 0x3F);
    out += cp < 0x100 ? char(cp) : '?';
  }
  return out;
}
}  // namespace bj3ach

// For the icons on ImGui's layer (bejeweled3_ach_icons.cpp): the rows shown now, none while the box is closed (1280 x 720 places).
struct Bj3AchIconRow { uint32_t id; int grade, got, x, y, icon, cup_x, cup_y, cup; };
extern "C" int bj3_ach_icon_rows(Bj3AchIconRow* out, int room) {
  using namespace bj3ach;
  if (g_state.load() != 1 || g_tab.load() != 0) return 0;
  std::lock_guard lock(g_mutex);
  int n = 0;
  for (int i = 0; i < kPerPage && n < room; ++i) {
    const size_t k = size_t(g_page * kPerPage + i);
    if (k >= g_rows.size()) break;
    const Row& r = g_rows[k];
    const int y = kRowTop + i * (kRowH + kRowGap);
    out[n++] = {r.info.id, r.grade, r.got, kIconX, y + kIconPad, kIcon, kCupX, y + kRowH / 2 - kCup / 2, kCup};
  }
  return n;
}
// The page arrows (Achievements page, more than one page): the up arrow's middle (out[0], out[1]) at the count line's left, the down arrow's at
// its right, their size (out[2]); 0 = none.
extern "C" int bj3_ach_page_arrows(int* out) {
  using namespace bj3ach;
  if (g_state.load() != 1 || g_tab.load() != 0) return 0;
  std::lock_guard lock(g_mutex);
  if (Pages() < 2) return 0;
  out[0] = kPrev.x + kPrev.w / 2, out[1] = kPrev.y + kPrev.h / 2, out[2] = 26, out[3] = kNext.x + kNext.w / 2, out[4] = kNext.y + kNext.h / 2;
  return 1;
}
extern "C" int bj3_ach_menu_open(void) { return bj3ach::g_state.load() != 0; }
extern "C" void bj3_box_sound(int which) { bj3ach::g_sounds.fetch_or(1u << which); }
extern "C" int bj3_fps_menu_allowed(void) { return bj3ach::g_fps_ok.load(); }
// Either box is up: the game's grey blur (the dialogs' widget, app +2856) goes on top of everything (n_82A4FE50.h, apply_vita_ach_menu.py).
extern "C" int bj3_any_box_open(void) { return bj3ach::g_state.load() == 1 || bj3sel::g_open.load(std::memory_order_relaxed) != 0; }

extern "C" void bj3_achievements_open(void) {  // the SDK's XamShowAchievementsUI (the game's thread)
  using namespace bj3ach;
  if (g_state.load() != 0) return;
  Load();
  g_was = bj3_pad_raw();  // the press that opened it is not a press in the box
  float x, y;
  bj3_menu_take_tap(&x, &y);  // nor is a tap from before
  rex::ui::SetGameInputBlocked(true);
  g_state.store(1);
  REXLOG_INFO("[achmenu] open: {} of {} unlocked", g_got, g_rows.size());
}

void Bj3AchMenuDraw(PPCContext& ctx, uint8_t* base, uint32_t g) {
  using namespace bj3ach;
  using bj3sel::Box;
  const int state = g_state.load();
  {
    const PPCContext was = ctx;
    ctx.r1.u64 = (ctx.r1.u32 - 1024) & ~15u;
    PlaySounds(ctx, base);
    const uint32_t app = BgLoad32(base, 0x82FB23DCu);
    g_fps_ok.store(bj3_main_menu_quiet() && !state && app && BgLoad32(base, app + 892) == 0);
    ctx = was;
  }
  if (!state) return;
  const uint32_t now = bj3_pad_raw(), down = now & ~g_was, up = g_was & ~now;
  g_was = now;
  if (state == 2) {  // closed: the game gets its buttons back once all are up
    if (!now) rex::ui::SetGameInputBlocked(false), g_state.store(0);
    return;
  }
  std::lock_guard lock(g_mutex);
  const int pages = Pages();
  float tx = 0, ty = 0;
  bool close = (up & (0x1000 | 0x2000 | 0x0010)) != 0;  // cross, circle, START: on the release
  // L / R and left / right: another tab; down / up: another page
  // (the pad's bits as the 360's: up 0x1, down 0x2, left 0x4, right 0x8, START 0x10, L 0x100, R 0x200, cross 0x1000, circle 0x2000)
  int step = ((down & (0x0200 | 0x0008)) ? 1 : 0) - ((down & (0x0100 | 0x0004)) ? 1 : 0), turn = ((down & 0x0002) ? 1 : 0) - ((down & 0x0001) ? 1 : 0);
  int to_tab = -1;
  if (bj3_menu_take_tap(&tx, &ty)) {
    const int px = int(tx * 1280.0f), py = int(ty * 720.0f);
    auto in = [&](const Box& b) { return px >= b.x && py >= b.y && px < b.x + b.w && py < b.y + b.h; };
    for (int i = 0; i < kTabs; ++i)
      if (in(Tab(i))) to_tab = i;
    if (in(kLBox)) to_tab = (g_tab.load() + kTabs - 1) % kTabs;
    else if (in(kRBox)) to_tab = (g_tab.load() + 1) % kTabs;
    if (to_tab >= 0) {
    } else if (pages > 1 && g_tab.load() == 0 && in(kPrev)) turn = -1;
    else if (pages > 1 && g_tab.load() == 0 && in(kNext)) turn = 1;
    else if (in(kOk) || !in(kFrame)) close = true;
  }
  const int tab_now = g_tab.load();
  if (step) to_tab = (tab_now + step + kTabs) % kTabs;
  if (to_tab >= 0 && to_tab != tab_now) g_tab.store(to_tab), g_sounds.fetch_or(2);
  else if (turn && pages > 1 && tab_now == 0) g_page = (g_page + turn + pages) % pages, g_sounds.fetch_or(2);
  if (close) {
    g_sounds.fetch_or(1);
    g_state.store(2);
    REXLOG_INFO("[achmenu] closed");
    if (!now) rex::ui::SetGameInputBlocked(false), g_state.store(0);
    return;
  }
  bj3sel::FindPictures(ctx, base);  // (opened from elsewhere than the main menu: not looked up yet)
  bj3sel::Pen p{ctx, base, g, (ctx.r1.u32 - 1024) & ~15u};
  { const uint32_t v = p.Ld(g + 8); float f; std::memcpy(&f, &v, 4); p.ox = int(f); }
  p.St(p.sp, ctx.r1.u32);
  // WriteString in [x, x + w): justification -1 left, 0 middle, 1 right; plain: dark letters with no edge, as the game's dialog texts
  using bj3sel::g_pic;
  using bj3sel::kTitleLook, bj3sel::kRowYellow, bj3sel::kRowWhite;
  const int tab = g_tab.load();
  p.Color(0xFFFFFF);  // behind it the game's grey blur, as behind its own dialogs
  p.Frame(kFrame, g_pic[bj3sel::kRecDialog] ? g_pic[bj3sel::kRecDialog] : bj3sel::kDialog);
  // the tabs: the others first, then the panel, then the chosen one on it (its foot joins the panel)
  auto tab_draw = [&](int i) {
    const bool on = i == tab;
    p.Color(0xFFFFFF);
    p.Frame(Tab(i), g_pic[bj3sel::kRecTab], on ? 2 : 0, 3);
    p.Styled(bj3sel::kText, kTabNames[i], Tab(i).x, kTabY + (on ? 44 : 42) + 10, kTabW, 0, kTitleLook);  // (the user: a bit up, the tab's middle)
  };
  for (int i = 0; i < kTabs; ++i)
    if (i != tab) tab_draw(i);
  p.Color(0xFFFFFF);
  p.Frame(kPanel, g_pic[bj3sel::kLightBox]);
  tab_draw(tab);
  // L and R as the leaderboard's: the copper sleeve, the pink arrow on it, the letter on the arrow, at the tabs' middle
  for (int k = 0; k < 2; ++k) {
    const int x = k ? kNextX : kRowX0;
    const uint32_t sleeve = g_pic[k ? bj3sel::kNextFrame : bj3sel::kPrevFrame], arrow = g_pic[k ? bj3sel::kNextOn : bj3sel::kPrevOn];
    p.Color(0xFFFFFF);
    p.Picture(sleeve, x + (kSleeveW - p.W(sleeve)) / 2, kTabMid - p.H(sleeve) / 2);
    p.Color(0xFFFFFF);
    p.Picture(arrow, x + (kSleeveW - p.W(arrow)) / 2, kTabMid - p.H(arrow) / 2);
    p.Styled(bj3sel::kLbHeader, k ? "R" : "L", x + (k ? 3 : -3), kTabMid + 13, kSleeveW, 0, kTitleLook);  // (the user, twice: was above the arrow)
  }
  if (tab == 0) {
    std::string sum = fmt::format("{} of {} unlocked", g_got, g_rows.size());
    if (pages > 1) sum += fmt::format("  -  page {} of {}", g_page + 1, pages);
    p.Styled(bj3sel::kText, sum, kFrame.x, kSumY, kFrame.w, 0, kTitleLook);
    const int w = kTextW;
    for (int i = 0; i < kPerPage; ++i) {
      const size_t k = size_t(g_page * kPerPage + i);
      if (k >= g_rows.size()) break;
      const Row& r = g_rows[k];
      const int y = kRowTop + i * (kRowH + kRowGap);
      p.Color(0xFFFFFF);  // (the same place as bj3_ach_icon_rows)
      p.Frame({kRowX, y, kRowW, kRowH}, g_pic[bj3sel::kDarkBox]);
      // the description over up to two lines, broken between words
      const std::string text = Plain(r.text, 140);
      std::string line[2];
      int n = 0;
      size_t at = 0;
      while (at < text.size() && n < 2) {
        size_t end = at, fit = std::string::npos;
        while (end <= text.size()) {
          const size_t sp = text.find(' ', end);
          const size_t stop = sp == std::string::npos ? text.size() : sp;
          if (p.Width(bj3sel::kSmall, text.substr(at, stop - at).c_str()) > w && fit != std::string::npos) break;
          fit = stop;
          if (sp == std::string::npos) break;
          end = sp + 1;
        }
        line[n++] = text.substr(at, fit - at);
        at = fit + 1;
      }
      // the name and its lines as one block, its middle at the row's (the name's letters ~20 above its line, the last line's ~5 below)
      const int mid = y + kRowH / 2, name_y = mid - 4 - 12 * (n - 1) + (n ? 0 : 7);  // (the user: just a little down)
      p.Styled(bj3sel::kText, Plain(r.name, 60), kTextX, name_y, w, -1, r.got ? kRowYellow : kRowLocked);
      for (int l = 0; l < n; ++l) p.Styled(bj3sel::kSmall, line[l], kTextX, name_y + 27 + l * 24, w, -1, r.got ? kRowWhite : kRowLocked);
    }
    // the page arrows: up and down (the D-pad's up and down turn the pages; the user: "<" and ">" were misleading), drawn by the overlay
    // (bj3_ach_page_arrows)
  } else {
    // The game's Stats tab (StatsTab::Draw, sub_8295CC90), from the profile (app +2428): its labels, its values as it makes them.
    const uint32_t app = p.Ld(0x82FB23DCu), prof = app ? p.Ld(app + 2428) : 0;
    auto u = [&](uint32_t at) { return prof ? p.Ld(prof + at) : 0u; };
    auto commas = [](uint32_t v) {
      std::string d = std::to_string(v), o;
      for (size_t i = 0; i < d.size(); ++i) { if (i && (d.size() - i) % 3 == 0) o += ','; o += d[i]; }
      return o;
    };
    static const char* const kColours[7] = {"Red", "White", "Green", "Yellow", "Purple", "Orange", "Blue"};
    static const uint32_t kColourRgb[7] = {0xFF0000, 0xFFFFFF, 0x00FF00, 0xFFFF00, 0xFF00FF, 0xFF9900, 0x0099FF};
    int fav = -1;  // the colour matched most (+80.., seven counts in the gems' order); none matched: N/A
    for (int c = 0; c < 7; ++c)
      if (u(80 + 4 * c) && (fav < 0 || u(80 + 4 * c) > u(80 + 4 * fav))) fav = c;
    int quests = 0;  // Quest: the quests done (a byte each from +212, 40 of them), as a share (the game's two factors)
    for (int q = 0; q < 40; ++q) quests += prof && *::rex::memory::GuestPtr(base, prof + 212 + q) != 0;
    auto fl = [&](uint32_t a) { const uint32_t v = p.Ld(a); float f; std::memcpy(&f, &v, 4); return f; };
    const float share = quests > 0 ? float(quests) * fl(0x82277660u + 260) : fl(0x82277660u);
    const int percent = int(share * fl(0x82277660u + 292));
    const uint32_t secs = u(60);
    std::string played;
    if (secs < 60) played = fmt::format("{} second{}", secs, secs == 1 ? "" : "s");
    else if (secs < 3600) played = fmt::format("{} minute{}", secs / 60, secs / 60 == 1 ? "" : "s");
    else played = fmt::format("{:.1f} hours", secs / 3600.0);
    struct Line { const char* label; std::string value; uint32_t rgb; };
    const Line groups[3][5] = {
        {{"Gems Matched:", commas(u(76)), kYellow}, {"Flame Gems:", commas(u(108)), kYellow}, {"Star Gems:", commas(u(112)), kYellow},
         {"Hypercubes:", commas(u(116)), kYellow}, {"Favorite Gem Color:", fav < 0 ? "N/A" : kColours[fav], fav < 0 ? kYellow : kColourRgb[fav]}},
        {{"Zen Mode High Score:", commas(u(68)), kYellow}, {"Quest Mode Completion:", fmt::format("{}%", percent), kYellow}},
        {{"All-Time Best Move:", commas(u(160)) + " pts", kYellow}, {"Total Time Played:", played, kYellow}}};
    const int counts[3] = {5, 2, 2}, lh = 38, pad = 12, gap = 10;  // the three boxes over the whole panel, in its middle
    const int all = (5 + 2 + 2) * lh + 3 * 2 * pad + 2 * gap;
    int y = kRowTop + (kPanel.y + kPanel.h - kIn - kRowTop - all) / 2;
    for (int g = 0; g < 3; ++g) {
      const bj3sel::Box b{kRowX, y, kRowW, counts[g] * lh + 2 * pad};
      p.Color(0xFFFFFF);
      p.Frame(b, g_pic[bj3sel::kDarkBox]);
      for (int l = 0; l < counts[g]; ++l) {
        const int base_y = b.y + pad + l * lh + 27;
        p.Styled(bj3sel::kText, groups[g][l].label, b.x + 34, base_y, b.w - 68, -1, kRowWhite);
        bj3sel::Pen::Look value = kRowYellow;
        value.main = groups[g][l].rgb;
        p.Styled(bj3sel::kText, groups[g][l].value, b.x + 34, base_y, b.w - 68, 1, value);
      }
      y += b.h + gap;
    }
  }
  bj3sel::OkBack(p, kPromptY);  // as the frame-rate box's (the user: the Records font's prompts had the wrong glow and text)
}
#else
extern "C" int bj3_ach_menu_open(void) { return 0; }
extern "C" int bj3_any_box_open(void) { return 0; }
extern "C" int bj3_ach_icon_rows(void*, int) { return 0; }
extern "C" int bj3_ach_page_arrows(int*) { return 0; }
extern "C" void bj3_achievements_open(void) {}
void Bj3AchMenuDraw(PPCContext&, uint8_t*, uint32_t) {}
#endif
