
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
constexpr Box kFrame{350, 180, 580, 350}, kButton[2] = {{434, 290, 190, 49}, {656, 290, 190, 49}}, kOk{560, 452, 160, 60};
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
    const uint32_t im = Ld(picture);
    if (!im) return;
    const uint32_t to = Rect(sp + 176, b.x - ox, b.y, b.w, b.h);
    if (row < 0) return Call(__imp__sub_8240E0C0, to, im);
    const int w = int(Ld(im + 44)), h = int(Ld(im + 48)) / rows;
    Call(__imp__sub_8240C730, Rect(sp + 192, 0, row * h, w, h), to, im);
  }
  void Picture(uint32_t picture, int x, int y) { if (const uint32_t im = Ld(picture)) Call(__imp__sub_8240D810, im, uint32_t(x - ox), uint32_t(y), 0); }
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
};
std::atomic<bool> g_quiet{false};
}  // namespace bj3sel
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
void Bj3SelectMenuDraw(PPCContext& ctx, uint8_t* base, uint32_t g) {
  using namespace bj3sel;
  const bool open = g_open.load(std::memory_order_relaxed) != 0;
  static int shown = 0;  // the hint: only when the main menu has been there for a moment
  const uint32_t title = g_bj3_title_menu;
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
  if (!open && shown < 10) return;
  if (!open) {
    p.Text(kSmall, "Hold SELECT: Frame Rate", 340, 708, 600, 0xFFFFFF, std::min((shown - 10) * 10, 255));
  } else {
    p.Color(0, 120);
    p.Fill({0, 0, 1280, 720});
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
    p.Color(0xFFFFFF);
    const uint32_t cross = p.Ld(kCross);  // the prompt: button and word side by side, the two together in the middle
    const int cw = cross ? int(p.Ld(cross + 44)) : 0, ch = cross ? int(p.Ld(cross + 48)) : 0, tw = p.Width(kButtons, "OK"), left = 640 - (cw + 6 + tw) / 2;
    p.Picture(kCross, left, 474 - ch / 2);
    p.Text(kButtons, "OK", left + cw + 6, 487, tw, 0xFFFFFF);
  }
  p.Color(0xFFFFFF);
}
#endif
