
#if defined(__vita__)
REX_EXTERN(__imp__sub_82409BA0);  // Graphics::SetFont
REX_EXTERN(__imp__sub_8240BB58);  // SetColor
REX_EXTERN(__imp__sub_8240A9D8);  // FillRect
REX_EXTERN(__imp__sub_82415310);  // ImageFont::PushLayerColor (layer name, colour)
REX_EXTERN(__imp__sub_824155A8);  // PopLayerColor
REX_EXTERN(__imp__sub_8240E0C0);  // DrawImageBox (frame, picture)
REX_EXTERN(__imp__sub_8240C730);  // DrawImageBox (part of the picture, frame, picture)
REX_EXTERN(__imp__sub_8240D810);  // DrawImage (picture, x, y)
REX_EXTERN(sub_8240E4B8);         // WriteString
REX_EXTERN(sub_82420BD8);         // CurvedVal: its value now
#include <atomic>
namespace bj3sel {
std::atomic<int> g_open{0}, g_fps{30};
// Where things are, in the game's 1280x720.
struct Box { int x, y, w, h; };
constexpr Box kFrame{350, 180, 580, 350}, kButton[2] = {{434, 290, 190, 49}, {656, 290, 190, 49}}, kOk{440, 444, 400, 60};  // kOk: OK and Back
constexpr uint32_t kDialog = 0x82FAE740, kDialogButton = 0x82FAEB8C, kCross = 0x82FAD2C8;                                        // IMAGE_...
constexpr uint32_t kHeader = 0x82FACF80, kText = 0x82FAD7E8, kSmall = 0x82FACFB4, kButtons = 0x82FAE380;  // FONT_DIALOG_...

struct Pen {
  PPCContext& ctx;
  uint8_t* base;
  uint32_t g, sp;
  int ox = 0;  // the game's drawing starts at the left edge of a 4:3 picture: our x is the screen's
  void St(uint32_t a, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(::rex::memory::GuestPtr(base, a), &v, 4); }
  uint32_t Ld(uint32_t a) { return BgLoad32(base, a); }
  template <class F> void Call(F f, uint32_t r4 = 0, uint32_t r5 = 0, uint32_t r6 = 0, uint32_t r7 = 0, uint32_t r8 = 0, uint32_t r9 = 0, uint32_t r10 = 0) {
    ctx.r1.u64 = sp, ctx.r3.u64 = g, ctx.r4.u64 = r4, ctx.r5.s64 = int32_t(r5), ctx.r6.s64 = int32_t(r6), ctx.r7.s64 = int32_t(r7), ctx.r8.u64 = r8, ctx.r9.u64 = r9, ctx.r10.u64 = r10;
    f(ctx, base);
  }
  uint32_t Rect(uint32_t at, int x, int y, int w, int h) { St(at, x), St(at + 4, y), St(at + 8, w), St(at + 12, h); return at; }
  void Color(uint32_t rgb, int alpha = 255) { Call(__imp__sub_8240BB58, Rect(sp + 160, rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, alpha)); }
  void Fill(Box b) { Call(__imp__sub_8240A9D8, uint32_t(b.x - ox), uint32_t(b.y), uint32_t(b.w), uint32_t(b.h)); }
  void Frame(Box b, uint32_t picture, int row = -1, int rows = 1) {
    const uint32_t im = picture ? Ld(picture) : 0;
    if (!im) return;
    const uint32_t to = Rect(sp + 176, b.x - ox, b.y, b.w, b.h);
    if (row < 0) return Call(__imp__sub_8240E0C0, to, im);
    const int w = int(Ld(im + 44)), h = int(Ld(im + 48)) / rows;
    Call(__imp__sub_8240C730, Rect(sp + 192, 0, row * h, w, h), to, im);
  }
  int W(uint32_t picture) { const uint32_t im = picture ? Ld(picture) : 0; return im ? int(Ld(im + 44)) : 0; }
  int H(uint32_t picture, int rows = 1) { const uint32_t im = picture ? Ld(picture) : 0; return im ? int(Ld(im + 48)) / rows : 0; }
  void Picture(uint32_t picture, int x, int y) { if (const uint32_t im = picture ? Ld(picture) : 0) Call(__imp__sub_8240D810, im, uint32_t(x - ox), uint32_t(y), 0); }
  // a layer of a font (letters, outline, glow) in another colour until Pop
  uint32_t Name(const char* name) {
    const uint32_t at = sp + 608;
    std::memset(::rex::memory::GuestPtr(base, at), 0, 28);
    std::memcpy(::rex::memory::GuestPtr(base, at), name, std::strlen(name));
    St(at + 16, uint32_t(std::strlen(name))), St(at + 20, 15);
    return at;
  }
  void Push(uint32_t font, const char* layer, uint32_t rgb, int alpha) {
    const uint32_t c = Rect(sp + 640, rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, alpha), n = Name(layer);
    ctx.r1.u64 = sp, ctx.r3.u64 = font, ctx.r4.u64 = n, ctx.r5.u64 = c;
    __imp__sub_82415310(ctx, base);
  }
  void Pop(uint32_t font, const char* layer) {
    const uint32_t n = Name(layer);
    ctx.r1.u64 = sp, ctx.r3.u64 = font, ctx.r4.u64 = n;
    __imp__sub_824155A8(ctx, base);
  }
  uint32_t String(const char* text, size_t n) {  // the game's wide string: pointer, length (+16), room (+20)
    const uint32_t str = sp + 224, chars = sp + 256;
    uint8_t* c = ::rex::memory::GuestPtr(base, chars);
    for (size_t i = 0; i <= n; ++i) c[2 * i] = 0, c[2 * i + 1] = i < n ? uint8_t(text[i]) : 0;
    St(str, chars), St(str + 16, uint32_t(n)), St(str + 20, uint32_t(n + 8));
    return str;
  }
  int Width(uint32_t font, const char* text) {  // WriteString without drawing: the width
    const uint32_t f = Ld(font);
    if (!f) return 0;
    Call(__imp__sub_82409BA0, f);
    St(sp + 84, 0xFFFFFFFFu), St(sp + 92, 0xFFFFFFFFu);
    Call(sub_8240E4B8, String(text, std::strlen(text)), 0, 0, 0xFFFFFFFFu, 0xFFFFFFFFu, 0, 0);
    return ctx.r3.s32;
  }
  // centred in [x, x + w), the line the letters stand on at y
  void Text(uint32_t font, const char* text, int x, int y, int w, uint32_t rgb, int alpha = 255, bool plain = false) {
    const uint32_t f = Ld(font);
    const size_t n = std::min<size_t>(std::strlen(text), 150);
    if (!f || !n) return;
    Call(__imp__sub_82409BA0, f);
    Color(rgb, alpha);
    const uint32_t str = String(text, n);
    St(sp + 84, 0xFFFFFFFFu), St(sp + 92, 0xFFFFFFFFu);
    if (plain) Push(f, "OUTLINE", 0, 0), Push(f, "GLOW", 0, 0);  // as the game's own dialog texts: dark letters, no edge
    Call(sub_8240E4B8, str, uint32_t(x - ox), uint32_t(y), uint32_t(w), 0, 1, 0);
    if (plain) Pop(f, "OUTLINE"), Pop(f, "GLOW");
  }
  // The colours of a font's three layers, as the game's leaderboard sets them (2026-12-22, the user: the box's text without the shadow and glow)
  struct Look { uint32_t main; int main_a; uint32_t outline; int outline_a; uint32_t glow; int glow_a; };
  // just: -1 left, 0 centred, 1 right in [x, x + w); y the line the letters stand on
  void Styled(uint32_t font, const std::string& s, int x, int y, int w, int just, const Look& look, int alpha = 255) {
    const uint32_t f = Ld(font);
    if (!f || s.empty()) return;
    Call(__imp__sub_82409BA0, f);
    Color(0xFFFFFF, alpha);
    const uint32_t str = String(s.data(), std::min<size_t>(s.size(), 150));
    St(sp + 84, 0xFFFFFFFFu), St(sp + 92, 0xFFFFFFFFu);
    Push(f, "MAIN", look.main, look.main_a), Push(f, "OUTLINE", look.outline, look.outline_a), Push(f, "GLOW", look.glow, look.glow_a);
    Call(sub_8240E4B8, str, uint32_t(x - ox), uint32_t(y), uint32_t(w), uint32_t(just), 1, 0);
    Pop(f, "MAIN"), Pop(f, "OUTLINE"), Pop(f, "GLOW");
  }
};
// the leaderboard's headers (sub_829A8040: MAIN white, GLOW 128,0,80 at 200, OUTLINE 255,0,160 at 128) and rows (sub_829A58D8: yellow 253,241,112
// or white, OUTLINE 106,65,1 / 106,65,106 at 200); the rows' glow, which the bigger dialog fonts have, as a dark soft shadow
constexpr Pen::Look kTitleLook{0xFFFFFF, 255, 0xFF00A0, 128, 0x800050, 200};
constexpr Pen::Look kRowYellow{0xFDF170, 255, 0x6A4101, 200, 0x2A1400, 150};
constexpr Pen::Look kRowWhite{0xFFFFFF, 255, 0x6A416A, 200, 0x2A1400, 150};
constexpr uint32_t kLbHeader = 0x82FAF460;  // the leaderboard's header font (its column names, L/R, its title)
std::atomic<bool> g_quiet{false};
// Pictures of the game with no fixed address here (2026-12-22: Back prompts, the Records look of the Achievements box): their variables are
// looked up by name once (resource number -> name, sub_828FC5A0; its variable in the table at 0x82B037F0, as the box sounds). All are in the
// LoadingThread_720 group, there from the start. 0 = not found (nothing drawn).
enum Pic { kCircle, kPrevFrame, kPrevOn, kNextFrame, kNextOn, kRecDialog, kRecTab, kLightBox, kDarkBox,
           kFColumn, kFName, kFScore, kFDate, kFButtons, kPics };  // the k F... are fonts (the leaderboard's)
uint32_t g_pic[kPics] = {};
void FindPictures(PPCContext& ctx, uint8_t* base) {
  static bool done = false;
  if (done) return;
  done = true;
  static const char* const kNames[kPics] = {"IMAGE_XBOXBUTTONS_BEJEWELED3_B", "IMAGE_LEADERBOARD_PREV_FRAME", "IMAGE_LEADERBOARD_PREV_ON",
                                            "IMAGE_LEADERBOARD_NEXT_FRAME", "IMAGE_LEADERBOARD_NEXT_ON", "IMAGE_RECORDS_DIALOG", "IMAGE_RECORDS_STATS_TAB", "IMAGE_RECORDS_LIGHT_BOX", "IMAGE_RECORDS_DARK_BOX",
                                            "FONT_RECORDS_COLUMN_HEADER", "FONT_RECORDS_NAME", "FONT_RECORDS_SCORE", "FONT_RECORDS_DATE",
                                            "FONT_RECORDS_DIALOG_BUTTONS"};
  const PPCContext was = ctx;
  ctx.r1.u64 = (ctx.r1.u32 - 1024) & ~15u;
  uint32_t cross = 0;
  for (uint32_t i = 0; i < 2706; ++i) {
    const char* name = reinterpret_cast<const char*>(::rex::memory::GuestPtr(base, FxCall(ctx, base, sub_828FC5A0, i)));
    const uint32_t var = BgLoad32(base, 0x82B037F0u + 4 * i);
    if (!std::strcmp(name, "IMAGE_XBOXBUTTONS_BEJEWELED3_A")) cross = var;
    for (int k = 0; k < kPics; ++k)
      if (!std::strcmp(name, kNames[k])) g_pic[k] = var;
  }
  ctx = was;
  REXLOG_INFO("[boxpics] cross {:08X} (kCross {:08X}), circle {:08X}, prev {:08X}/{:08X}, next {:08X}/{:08X}, dialog {:08X}, tab {:08X}, light {:08X}, dark {:08X}; fonts {:08X} {:08X} {:08X} {:08X} {:08X}", cross, kCross,
              g_pic[kCircle], g_pic[kPrevFrame], g_pic[kPrevOn], g_pic[kNextFrame], g_pic[kNextOn], g_pic[kRecDialog], g_pic[kRecTab], g_pic[kLightBox], g_pic[kDarkBox], g_pic[kFColumn], g_pic[kFName],
              g_pic[kFScore], g_pic[kFDate], g_pic[kFButtons]);
}
// A box's prompts (2026-12-22, the user: "add the back button prompt next to the OK prompt"): Cross OK and Circle Back side by side, the pair in
// the middle, each as the game's prompts (button picture, then the word in the buttons font), cy their middle.
void OkBack(Pen& p, int cy, uint32_t font = kButtons, const char* ok = "OK", const char* back = "BACK") {
  const int cw = p.W(kCross), ch = p.H(kCross), bw = p.W(g_pic[kCircle]), bh = p.H(g_pic[kCircle]);
  const int ow = p.Width(font, ok), kw = p.Width(font, back), gap = 40;
  int x = 640 - (cw + 6 + ow + gap + bw + 6 + kw) / 2;
  p.Color(0xFFFFFF);
  p.Picture(kCross, x, cy - ch / 2);
  p.Text(font, ok, x + cw + 6, cy + 13, ow, 0xFFFFFF);
  x += cw + 6 + ow + gap;
  p.Color(0xFFFFFF);
  p.Picture(g_pic[kCircle], x, cy - bh / 2);
  p.Text(font, back, x + bw + 6, cy + 13, kw, 0xFFFFFF);
  p.Color(0xFFFFFF);
}
// The main menu's hint's SELECT glyph: the game has no such picture, so it goes on ImGui's layer (bejeweled3_ach_icons.cpp) at the place the
// hint leaves for it (1280 x 720, its top left), with the hint's alpha (0: not shown).
constexpr int kGlyphW = 96, kGlyphH = 42;
std::atomic<int> g_glyph_x{0}, g_glyph_y{0}, g_glyph_a{0};
}  // namespace bj3sel
extern "C" int bj3_select_glyph(int* x, int* y) {
  if (x) *x = bj3sel::g_glyph_x.load(std::memory_order_relaxed), *y = bj3sel::g_glyph_y.load(std::memory_order_relaxed);
  return bj3sel::g_glyph_a.load(std::memory_order_relaxed);
}
extern "C" int bj3_main_menu_quiet(void) { return bj3sel::g_quiet.load(std::memory_order_relaxed); }  // trophies_vita.cpp
extern "C" void bj3_select_menu_state(int open, int fps) {
  if (fps) bj3sel::g_fps.store(fps, std::memory_order_relaxed);
  bj3sel::g_open.store(open, std::memory_order_relaxed);
}
extern "C" int bj3_select_menu_hit(float x, float y) {
  const int px = int(x * 1280.0f), py = int(y * 720.0f);
  auto in = [&](const bj3sel::Box& b) { return px >= b.x && py >= b.y && px < b.x + b.w && py < b.y + b.h; };
  for (int i = 0; i < 2; ++i) if (in(bj3sel::kButton[i])) return i;
  return in(bj3sel::kOk) || !in(bj3sel::kFrame) ? 2 : -1;
}
extern "C" int bj3_main_menu_shown(void);
extern "C" int bj3_ach_menu_open(void);  // apply_vita_ach_menu.py
void Bj3SelectMenuDraw(PPCContext& ctx, uint8_t* base, uint32_t g) {
  using namespace bj3sel;
  const bool open = g_open.load(std::memory_order_relaxed) != 0;
  static int shown = 0;  // the hint: only when the main menu has been there for a moment
  const uint32_t title = g_bj3_title_menu;
  // flame_loop_block.cpp (before this in the file): the flame gems' fire is drawn on the title screen and the main menu, a sheet every 6
  // frames, instead of in the first second of a game (2026-12-22, the hiccups when a mode opens: 7 shapes x 7-22 ms there)
  if (title) g_fl_wanted = true;
  bool menu = !open && title && bj3_main_menu_shown();
  Pen p{ctx, base, g, (ctx.r1.u32 - 1024) & ~15u};
  { const uint32_t v = p.Ld(g + 8); float f; std::memcpy(&f, &v, 4); p.ox = int(f); }
  if (open || menu) p.St(p.sp, ctx.r1.u32);
  if (menu) {  // "Loading" (+2984) and "Press START" (+2744) on the same page: not there
    auto curve = [&](uint32_t at) { ctx.r1.u64 = p.sp, ctx.r3.u64 = title + at; sub_82420BD8(ctx, base); return ctx.f1.f64; };
    const double loading = curve(2984), press = curve(2744);
    static const bool check = [] { FILE* f = std::fopen("ux0:data/bejeweled3/fpsmenucheck.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
    static uint32_t calls = 0;
    if (check && ++calls % 30 == 1) {
      auto fl = [&](uint32_t at) { const uint32_t v = p.Ld(title + at); float f; std::memcpy(&f, &v, 4); return f; };
      REXLOG_INFO("[fpsmenucheck] title: loading {:.2f}, press {:.2f}, +2608 {:.2f}, +2612 {}, +3248 {:.2f}, +304 {:.2f}, +1928 {:.2f}, +968 {:.2f}, +2624 {:.2f}", loading, press, fl(2608),
                  int(*::rex::memory::GuestPtr(base, title + 2612)), fl(3248), curve(304), curve(1928), curve(968), curve(2624));
    }
    menu = loading <= 0.0 && press <= 0.0;
  }
  shown = menu ? std::min(shown + 1, 40) : 0;
  g_quiet.store(shown >= 40, std::memory_order_relaxed);
  if (open || shown < 10 || bj3_ach_menu_open()) g_glyph_a.store(0, std::memory_order_relaxed);  // the hint stays away while the Achievements box is up
  if (!open && shown < 10) return;
  if (!open && bj3_ach_menu_open()) return;  // apply_vita_ach_menu.py
  FindPictures(ctx, base);
  if (!open) {
    // "Hold [SELECT] Frame Rate" (2026-12-22, the user: "a SELECT icon with Hold next to it and Frame Rate on right, recenter to make it it's
    // centered, and modify the text style to match the game's text prompt style"): the words in the prompts' font and look, the glyph between them
    // (drawn on ImGui's layer), the three together in the middle, as a prompt (the glyph's middle at cy, the words' line 13 below).
    const int a = std::min((shown - 10) * 10, 255), cy = 688;
    const int hw = p.Width(kButtons, "HOLD"), fw = p.Width(kButtons, "FRAME RATE"), gap = 2;
    const int x = 640 - (hw + gap + kGlyphW + gap + fw) / 2;
    p.Text(kButtons, "HOLD", x, cy + 13, hw, 0xFFFFFF, a);
    p.Text(kButtons, "FRAME RATE", x + hw + gap + kGlyphW + gap, cy + 13, fw, 0xFFFFFF, a);
    g_glyph_x.store(x + hw + gap, std::memory_order_relaxed), g_glyph_y.store(cy - kGlyphH / 2, std::memory_order_relaxed);
    g_glyph_a.store(a, std::memory_order_relaxed);
  } else {
    // behind it the game's grey blur, as behind its own dialogs (apply_vita_ach_menu.py)
    p.Color(0xFFFFFF);
    p.Frame(kFrame, kDialog);
    const bool fast = g_fps.load(std::memory_order_relaxed) == 60;
    p.Text(kHeader, "FRAME RATE", kFrame.x, kFrame.y + 48, kFrame.w, 0xFFFFFF);
    for (int i = 0; i < 2; ++i) {
      const Box& b = kButton[i];
      p.Color(0xFFFFFF);
      p.Frame(b, kDialogButton, fast == (i == 1) ? 1 : 0, 3);
      p.Text(kButtons, i ? "60 FPS" : "30 FPS", b.x, b.y + 37, b.w, 0xFFFFFF);
    }
    p.Text(kText, fast ? "45 to 60 fps, for an overclocked Vita." : "Steady and easy on the battery.", kFrame.x, 398, kFrame.w, 0x3A1402, 255, true);
    p.Text(kText, fast ? "Recommended CPU: up to 500 MHz" : "Recommended CPU: 444 MHz, GPU default", kFrame.x, 430, kFrame.w, 0x3A1402, 255, true);
    OkBack(p, 474);
  }
  p.Color(0xFFFFFF);
}
#endif
