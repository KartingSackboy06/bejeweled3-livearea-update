#!/usr/bin/env python3
"""Option bejeweled3_static_background: the level backgrounds as the game's own pre-rendered still.

Every level background is a PopAnim scene (drawn by PopAnim::Draw, vtable+104 = sub_8242E2C0) plus a still of it,
`<dir>\\flattenedpam`, which the game loads for every background and fades over the animation at level transitions.
The background's draw, sub_82A61020 (r30 = the background, r31 = the Graphics), calls the animation's Draw at
0x82A61154 (lr 0x82A61158). With the option on, that one call draws the still instead, the way the game's own still
path in the same function does (loc_82A6120C / loc_82A61284) at full colour: colorize on, colour white, DrawImage
(sub_8240D810) at x = (app[2160] * 1920 / 1200 - width) / 2 when byte bg+256 is set (else 0), or the scaled
DrawImage (sub_8240BFD0) when the still's height differs from bg+56. The Graphics' colour (+80..+95) and colorize
flag (+104) are put back afterwards. The animation keeps updating (only its drawing is replaced); no game logic is
touched. Hardware profile hw21: the animation's drawing was 26% of the main thread on level 1.
On by default (bejeweled3_static_background = false in bejeweled3.toml for the animation); off, or with no still loaded, the original call runs.
"""
import re, sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.') / 'app'
MARK = 'apply_vita_static_bg.py'

# 1. the call site in the generated code
hits = [p for p in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_82A61020)' in p.read_text()]
if len(hits) != 1: sys.exit(f'static_bg: sub_82A61020 found in {len(hits)} files')
f = hits[0]; s = f.read_text()
if MARK not in s:
    old = '\tctx.lr = 0x82A61158;\n\tREX_CALL_INDIRECT_FUNC(ctr.u32);\n'
    if s.count(old) != 1: sys.exit('static_bg: call site not found once')
    s = s.replace(old, '\tctx.lr = 0x82A61158;\n\tif (!Bejeweled3StaticBackground(ctx, base, r30.u32)) REX_CALL_INDIRECT_FUNC(ctr.u32);  // ' + MARK + '\n')
    first = s.index('\n') + 1  # after the first #include line
    s = s[:first] + f'bool Bejeweled3StaticBackground(PPCContext& ctx, uint8_t* base, uint32_t bg);  // {MARK}\n' + s[first:]
    f.write_text(s); print('static_bg: call site in', f.name)

# 1a. the refresh at the entry of sub_82A61020 (before its screen transform; see Bejeweled3BgRefresh)
f = [p for p in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_82A61020)' in p.read_text()][0]
s0 = f.read_text()
if 'Bejeweled3BgRefresh' not in s0:
    i = s0.index('DEFINE_REX_FUNC(sub_82A61020) {')
    j = s0.index('\t// mflr r12\n', i)
    s0 = s0[:j] + '\tBejeweled3BgRefresh(ctx, base);  // ' + MARK + '\n' + s0[j:]
    s0 = s0.replace('\n', f'\nvoid Bejeweled3BgRefresh(PPCContext& ctx, uint8_t* base);  // {MARK}\n', 1)
    s0 += ('\n// ' + MARK + ': a guest call through a function pointer (the animation\'s Draw, vtable+104), for the refresh.\n'
           'void Bejeweled3BgCallGuest(PPCContext& ctx, uint8_t* base, uint32_t target) { REX_CALL_INDIRECT_FUNC(target); }\n')
    f.write_text(s0); print('static_bg: refresh at the entry in', f.name)

# 1b. the flatten's closing release of its render target (see g_bg_refreshing)
hits = [p for p in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_82A60D40)' in p.read_text()]
if len(hits) != 1: sys.exit('static_bg: sub_82A60D40 not found once')
f = hits[0]; s1 = f.read_text()
if 'Bejeweled3BgKeepTarget' not in s1:
    old = '\tctx.lr = 0x82A60FB0;\n\t__imp__sub_8243A228(ctx, base);\n'
    if s1.count(old) != 1: sys.exit('static_bg: flatten release site not found once')
    s1 = s1.replace(old, '\tctx.lr = 0x82A60FB0;\n\tif (Bejeweled3BgKeepTarget()) ctx.r3.u64 = 0; else __imp__sub_8243A228(ctx, base);  // ' + MARK + '\n')
    s1 = s1.replace('\n', f'\nbool Bejeweled3BgKeepTarget();  // {MARK}\n', 1)
    f.write_text(s1); print('static_bg: flatten release site in', f.name)

# 2. the native code
h = root / 'src/bejeweled3_frame_hooks.cpp'
s = h.read_text()
if MARK not in s:
    s += r'''
// bejeweled3-vita (apply_vita_static_bg.py): the level backgrounds as the game's own still (see the script).
REXCVAR_DEFINE_BOOL(bejeweled3_static_background, true, "Bejeweled3",
                    "Draw each level's background as the game's own pre-rendered still picture instead of the "
                    "animated scene (much faster on the Vita; the board and effects are unchanged)");

REXCVAR_DEFINE_INT32(bejeweled3_background_fps, 12, "Bejeweled3",
                     "With bejeweled3_static_background: how often per second the still is re-rendered from the live "
                     "animation (birds, water and so on keep moving, just less smoothly); 0 = the game's still only");

extern "C" REX_FUNC(sub_82A60D40);  // the background's flatten: renders the animation into the still (bg+212)
extern "C" REX_FUNC(sub_8244D408);  // SharedImageRef release
extern "C" REX_FUNC(sub_8240F390);  // Graphics::Graphics(Image*)
extern "C" REX_FUNC(sub_8240F5F0);  // Graphics::~Graphics
extern "C" REX_FUNC(sub_82409BD8);
extern "C" REX_FUNC(sub_82409BD0);
extern "C" REX_FUNC(sub_82409EC8);  // Graphics::Translate(g, x, y)
void Bejeweled3BgCallGuest(PPCContext& ctx, uint8_t* base, uint32_t target);
extern "C" REX_FUNC(sub_8240BB58);  // Graphics::SetColor(g, Color*)
extern "C" REX_FUNC(sub_8240D810);  // Graphics::DrawImage(g, img, x, y)
extern "C" REX_FUNC(sub_8240BFD0);  // Graphics::DrawImage(g, img, x, y, w, h)

// While our refresh runs the game's flatten, its closing release of the render target (sub_8243A228 called at
// 0x82A60FA8, lr 0x82A60FB0; call site patched below) is skipped, so the pool never lends our still to another effect (power gems use the
// pool too: the background glitched when one went off). The next refresh's allocation releases it first.
static bool g_bg_refreshing = false;
bool Bejeweled3BgKeepTarget() { return g_bg_refreshing; }

namespace {
uint32_t BgLoad32(uint8_t* base, uint32_t a) {
  uint32_t v;
  std::memcpy(&v, ::rex::memory::GuestPtr(base, a), 4);
  return __builtin_bswap32(v);
}
void BgStore32(uint8_t* base, uint32_t a, uint32_t v) {
  v = __builtin_bswap32(v);
  std::memcpy(::rex::memory::GuestPtr(base, a), &v, 4);
}
}  // namespace

// The refresh, called at the entry of the background's draw (sub_82A61020: r3 = the background, r4 = the Graphics),
// before that function pushes its screen transform (bg+257): run inside it, the flatten's picture got the transform
// once while rendering and again when drawn (zoomed). Re-renders the live animation into the still with the game's
// own flatten (sub_82A60D40), which takes a render target from the game's pool, draws the animation's current frame
// into it and stores it at bg+212; bg+231 (runtime still) / bg+232 (lost) set make it render even when a still
// exists. Each background has its own timer (a level draws two background objects each frame). Only the argument
// registers and lr are live at the entry; they are put back.
void Bejeweled3BgRefresh(PPCContext& ctx, uint8_t* base) {
  static const bool on = REXCVAR_GET(bejeweled3_static_background);
  static const int32_t fps = std::clamp<int32_t>(REXCVAR_GET(bejeweled3_background_fps), 0, 60);
  const uint32_t bg = ctx.r3.u32;
  if (!on || fps <= 0 || !bg) return;
  // Only an animation that is drawn (the same test as the draw: [bg+224] with its byte +228, and bg+228).
  const uint32_t pam = BgLoad32(base, bg + 224);
  if (!pam || !*::rex::memory::GuestPtr(base, pam + 228) || !*::rex::memory::GuestPtr(base, bg + 228)) return;
  // Only backgrounds no wider than the flatten's render target (app+1628); the main menu's 2304-wide panorama
  // keeps the game's still (the flatten would leave its right part black).
  const uint32_t app0 = BgLoad32(base, 0x82FB23DCu);
  if (!app0 || int32_t(BgLoad32(base, bg + 52)) > int32_t(BgLoad32(base, app0 + 1628))) return;
  struct Slot { uint32_t bg; uint32_t img; std::chrono::steady_clock::time_point last; };
  static Slot slots[4];
  static uint32_t next_slot = 0;
  Slot* sl = nullptr;
  for (auto& x : slots) if (x.bg == bg) sl = &x;
  const auto now = std::chrono::steady_clock::now();
  if (!sl) {
    sl = &slots[next_slot++ & 3];
    sl->bg = bg;
    sl->img = 0;
    sl->last = {};
  }
  if (now - sl->last < std::chrono::microseconds(1000000 / fps)) return;
  sl->last = now;
  const uint64_t r3 = ctx.r3.u64, r4 = ctx.r4.u64, lr = ctx.lr;
  // Our picture from an earlier refresh, still the background's still and not lost (Image +8, the game's own
  // test): draw the animation into the same picture again (no new render target from the pool; under load a fresh
  // one could be shown before it held anything: pink / white flashes on the console).
  uint32_t cur = BgLoad32(base, bg + 212 + 4);
  if (!cur) { const uint32_t p = BgLoad32(base, bg + 212); cur = p ? BgLoad32(base, p) : 0; }
  if (sl->img && cur == sl->img && BgLoad32(base, cur + 8) != 0) {
    const uint32_t sp1 = ctx.r1.u32, fr1 = sp1 - 400, gl = fr1 + 128;
    BgStore32(base, fr1, sp1);
    ctx.r1.u32 = fr1;
    ctx.r3.u64 = gl; ctx.r4.u64 = cur; sub_8240F390(ctx, base);           // Graphics on the picture
    ctx.r3.u64 = gl; ctx.r4.u64 = 1; sub_82409BD8(ctx, base);             // as the flatten
    ctx.r3.u64 = gl; ctx.r4.u64 = 0; sub_82409BD0(ctx, base);
    const int32_t a1620 = int32_t(BgLoad32(base, app0 + 1620)), a2160 = int32_t(BgLoad32(base, app0 + 2160));
    ctx.r3.u64 = gl; ctx.r4.s64 = -a1620 - (a2160 * 160) / 1200; ctx.r5.u64 = 0; sub_82409EC8(ctx, base);  // translate
    ctx.r3.u64 = pam; ctx.r4.u64 = gl;
    const uint32_t draw = BgLoad32(base, BgLoad32(base, pam) + 104);
    ctx.lr = 0x82A60F48;
    Bejeweled3BgCallGuest(ctx, base, draw);                               // the animation's Draw into it
    ctx.r3.u64 = gl; sub_8240F5F0(ctx, base);                             // ~Graphics
    ctx.r1.u32 = sp1;
    ctx.r3.u64 = r3; ctx.r4.u64 = r4; ctx.lr = lr;
    return;
  }
  const uint32_t sp0 = ctx.r1.u32, fr = sp0 - 112;
  BgStore32(base, fr, sp0);
  ctx.r1.u32 = fr;
  for (int i = 0; i < 3; ++i) BgStore32(base, fr + 64 + 4 * i, 0);
  *::rex::memory::GuestPtr(base, bg + 231) = 1;
  *::rex::memory::GuestPtr(base, bg + 232) = 1;
  // bg+257 off during the flatten: the transform it adds is applied when the still is drawn.
  uint8_t* const b257 = ::rex::memory::GuestPtr(base, bg + 257);
  const uint8_t saved257 = *b257;
  *b257 = 0;
  ctx.r3.u64 = fr + 64;
  ctx.r4.u64 = bg;
  ctx.r5.u64 = 1;
  ctx.r6.u64 = 0;
  g_bg_refreshing = true;
  sub_82A60D40(ctx, base);
  g_bg_refreshing = false;
  *b257 = saved257;
  ctx.r3.u64 = fr + 64;
  sub_8244D408(ctx, base);
  ctx.r1.u32 = sp0;
  {
    uint32_t img = BgLoad32(base, bg + 212 + 4);
    if (!img) { const uint32_t p = BgLoad32(base, bg + 212); img = p ? BgLoad32(base, p) : 0; }
    sl->img = img;
  }
  ctx.r3.u64 = r3;
  ctx.r4.u64 = r4;
  ctx.lr = lr;
  static bool logged_refresh = false;
  if (!logged_refresh) {
    logged_refresh = true;
    REXLOG_INFO("[background] the still is re-rendered from the animation {} times a second", fps);
  }
}

bool Bejeweled3StaticBackground(PPCContext& ctx, uint8_t* base, uint32_t bg) {
  static const bool on = REXCVAR_GET(bejeweled3_static_background);
  if (!on || !bg) return false;
  const uint32_t g = ctx.r4.u32;
  // The still: the SharedImageRef at bg+212 -> Image* (sub_8244D5E8).
  uint32_t img = BgLoad32(base, bg + 212 + 4);
  if (!img) {
    const uint32_t p = BgLoad32(base, bg + 212);
    img = p ? BgLoad32(base, p) : 0;
  }
  if (!img || !g) return false;
  const int32_t iw = int32_t(BgLoad32(base, img + 44)), ih = int32_t(BgLoad32(base, img + 48));
  const int32_t bh = int32_t(BgLoad32(base, bg + 56));
  if (iw <= 0 || ih <= 0) return false;
  static uint32_t logged_img = 0;
  if (logged_img != img) {
    logged_img = img;
    const uint32_t app = BgLoad32(base, 0x82FB23DCu);
    REXLOG_INFO("[background] static: still {:08X} {}x{} (bg {:08X}: +52 {} +56 {} +231 {} +256 {} +257 {}; app 1620 {} "
                "1628 {} 1632 {} 2160 {} 2476 {})",
                img, iw, ih, bg, int32_t(BgLoad32(base, bg + 52)), bh, *::rex::memory::GuestPtr(base, bg + 231),
                *::rex::memory::GuestPtr(base, bg + 256), *::rex::memory::GuestPtr(base, bg + 257),
                int32_t(BgLoad32(base, app + 1620)), int32_t(BgLoad32(base, app + 1628)),
                int32_t(BgLoad32(base, app + 1632)), int32_t(BgLoad32(base, app + 2160)),
                int32_t(BgLoad32(base, app + 2476)));
  }
  uint32_t saved[4];
  for (int i = 0; i < 4; ++i) saved[i] = BgLoad32(base, g + 80 + 4 * i);
  uint8_t* const colorize = ::rex::memory::GuestPtr(base, g + 104);
  const uint8_t saved_colorize = *colorize;
  // A frame of our own on the guest stack (back chain at 0, the colour at +48).
  const uint32_t sp = ctx.r1.u32, frame = sp - 96;
  BgStore32(base, frame, sp);
  ctx.r1.u32 = frame;
  *colorize = 1;
  for (int i = 0; i < 4; ++i) BgStore32(base, frame + 48 + 4 * i, 255);
  ctx.r3.u64 = g;
  ctx.r4.u64 = frame + 48;
  sub_8240BB58(ctx, base);
  if (ih == bh) {
    int32_t x = 0;
    if (*::rex::memory::GuestPtr(base, bg + 256)) {
      const uint32_t app = BgLoad32(base, 0x82FB23DCu);
      const int32_t sh = int32_t(BgLoad32(base, app + 2160));
      x = (sh * 1920 / 1200 - iw) / 2;
    }
    ctx.r3.u64 = g;
    ctx.r4.u64 = img;
    ctx.r5.s64 = x;
    ctx.r6.s64 = 0;
    sub_8240D810(ctx, base);
  } else {
    const int32_t k = bh / ih;
    ctx.r3.u64 = g;
    ctx.r4.u64 = img;
    ctx.r5.s64 = 0;
    ctx.r6.s64 = 0;
    ctx.r7.s64 = int64_t(iw) * k;
    ctx.r8.s64 = int64_t(ih) * k;
    sub_8240BFD0(ctx, base);
  }
  for (int i = 0; i < 4; ++i) BgStore32(base, frame + 48 + 4 * i, saved[i]);
  ctx.r3.u64 = g;
  ctx.r4.u64 = frame + 48;
  sub_8240BB58(ctx, base);
  *colorize = saved_colorize;
  ctx.r1.u32 = sp;
  return true;
}
'''
    h.write_text(s); print('static_bg: native code')
