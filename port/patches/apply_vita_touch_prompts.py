#!/usr/bin/env python3
"""Touch: the on-screen controller prompts ("(X) SELECT", "(O) BACK", the leaderboards' L / R tabs ...) work as buttons.

The 360 draws its prompts inside each screen's Draw, with no widget to tap. Every one of them is a button glyph,
IMAGE_XBOXBUTTONS_BEJEWELED3_<A|B|X|Y|LEFT|RIGHT> (an Image of its own, path images\\720\\XboxButtons_Bejeweled3\\<name>
at Image+16), drawn through Image::BltF, the screen image's vtable slot 13 + 1 (sub_82567598; Graphics::DrawImage ->
mDestImage(+112)->BltF(src, f1 = x, f2 = y, srcRect*, clipRect*, ...), x / y already in the screen's 1280x720
coordinates, which are also the touches' coordinates). A hook on BltF notes where each glyph was drawn this frame; a
touch that begins on a glyph, or on its label (to its right, up to the next glyph of the row), presses the glyph's
button instead of touching the game.

BltF was a localized hot native (app/src/cpu/hot/localized_bulk.txt, 6 samples): it leaves the list (and the
generated hook include) so the hook can take its place. Idempotent.
"""
import pathlib, re, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
ADDR = '82567598'

# 1. BltF out of the hot list and the generated hook includes
lst = root / 'app/src/cpu/hot/localized_bulk.txt'
s = lst.read_text()
s2 = re.sub(rf'^{ADDR} [^\n]*\n', '', s, flags=re.M)
if s2 != s:
    lst.write_text(s2)
    print(f'{lst.name}: {ADDR} removed')
for inc in sorted((root / 'app/generated/hot').glob('localized_hooks*.inc')):
    s = inc.read_text()
    s2 = re.sub(rf'^#include "n_{ADDR}\.h"\n', '', s, flags=re.M)
    s2 = re.sub(rf'^BEJEWELED3_HOT_HOOK[A-Z_]*\({ADDR},[^\n]*\n', '', s2, flags=re.M)
    if s2 != s:
        inc.write_text(s2)
        print(f'{inc.name}: {ADDR} hook removed')

# 2. the touch code
p = root / 'app/src/bejeweled3_touch.cpp'
s = p.read_text()
MARK = '// [vita] touch prompts'
if MARK in s:
    print('bejeweled3_touch.cpp: already patched')
    sys.exit(0)

decl_at = 'void Dispatch(PPCContext& ctx, uint8_t* base) {'
assert s.count(decl_at) == 1, decl_at
s = s.replace(decl_at, f'''{MARK}: the prompt glyph under a point (its button), the frame count for the glyph notes
uint16_t PromptAt(int32_t x, int32_t y);
void PromptFrame();
void PollLiveTaps(uint64_t frame);

''' + decl_at)

frame_at = '  PollScript(++frame);\n'
assert s.count(frame_at) == 1, frame_at
s = s.replace(frame_at, frame_at + '  PromptFrame();\n  PollLiveTaps(frame);\n')

tap_at = '    if (t.phase != Phase::kBegan && !g_down) continue;\n'
assert s.count(tap_at) == 1, tap_at
s = s.replace(tap_at, tap_at + f'''    if (t.phase == Phase::kBegan) {{  {MARK}
      // the glyphs are noted in screen pixels (1280x720), the touch's x / y are the game's (960 wide, centred)
      const int32_t sx = int32_t(t.x * 1280.0f), sy = int32_t(t.y * 720.0f);
      if (const uint16_t button = t.x >= 0.0f ? PromptAt(sx, sy) : 0) {{
        bejeweled3::input_script::Press(button, 4);
        if (REXCVAR_GET(bejeweled3_touch_log)) REXLOG_INFO("[touch] prompt at ({{}}, {{}}): button 0x{{:04X}}", x, y, button);
        continue;  // the touch's moves and end are not the game's either (g_down stays false)
      }}
    }}
''')

s = s.rstrip('\n') + f'''

{MARK} (port/patches/apply_vita_touch_prompts.py): the controller prompts as buttons.
REXCVAR_DEFINE_BOOL(bejeweled3_touch_prompts, true, "Bejeweled3",
                    "A touch on an on-screen controller prompt (its glyph or its label) presses that button");
REXCVAR_DEFINE_STRING(bejeweled3_touch_live_file, "", "Bejeweled3",
                      "Test tool: a file polled every 15 frames; \\"x y\\" (1280x720) in it is a tap there (read, deleted)");
namespace bejeweled3::touch {{
namespace {{
struct PromptGlyph {{
  uint16_t button;
  int16_t x, y, w, h;
  uint32_t frame;
}};
constexpr size_t kPromptSlots = 16;
std::mutex g_prompt_lock;
PromptGlyph g_prompts[kPromptSlots]{{}};
size_t g_prompt_next = 0;
std::atomic<uint32_t> g_prompt_frame{{1}};

// The button of a glyph image (0: not a glyph), from its path; a small cache by image address.
uint16_t GlyphButton(const uint8_t* base, uint32_t image) {{
  struct Entry {{
    uint32_t image;
    uint16_t button;
  }};
  static Entry cache[64]{{}};
  Entry& e = cache[(image >> 4) & 63];
  if (e.image == image) return e.button;
  uint16_t button = 0;
  const uint32_t path = Readable(image + 16, 4) ? Load32(base, image + 16) : 0;
  if (path >= 0x10000 && Readable(path, 48)) {{
    const char* m = reinterpret_cast<const char*>(::rex::memory::GuestPtr(base, path));
    const std::string_view name(m, strnlen(m, 48));
    constexpr std::string_view kDir = "XboxButtons_Bejeweled3\\\\";
    if (const size_t at = name.find(kDir); at != std::string_view::npos) {{
      const std::string_view b = name.substr(at + kDir.size());
      button = b == "A" ? 0x1000 : b == "B" ? 0x2000 : b == "X" ? 0x4000 : b == "Y" ? 0x8000
             : b == "left" ? 0x0100 : b == "right" ? 0x0200 : 0;
    }}
  }}
  e = {{image, button}};
  return button;
}}
}}  // namespace

void PromptFrame() {{ g_prompt_frame.fetch_add(1, std::memory_order_relaxed); }}

void PollLiveTaps(uint64_t frame) {{  // "x y" taps, "x1 y1 x2 y2" swipes (6 moves, then the end)
  static int step = -1;
  static float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  constexpr int kMoves = 6;
  if (step >= 0) {{
    if (step < kMoves) {{
      ++step;
      const float k = float(step) / kMoves;
      Push(Phase::kMoved, x0 + (x1 - x0) * k, y0 + (y1 - y0) * k);
    }} else {{
      Push(Phase::kEnded, x1, y1);
      step = -1;
    }}
    return;
  }}
  const std::string path = REXCVAR_GET(bejeweled3_touch_live_file);
  if (path.empty() || frame % 15 != 0) return;
  if (FILE* f = std::fopen(path.c_str(), "rb")) {{
    float v[4] = {{}};
    const int n = std::fscanf(f, "%f %f %f %f", &v[0], &v[1], &v[2], &v[3]);
    std::fclose(f);
    std::remove(path.c_str());
    if (n >= 2) {{
      x0 = v[0] / 1280.0f;
      y0 = v[1] / 720.0f;
      x1 = n == 4 ? v[2] / 1280.0f : x0;
      y1 = n == 4 ? v[3] / 720.0f : y0;
      Push(Phase::kBegan, x0, y0);
      step = n == 4 ? 0 : kMoves - 3;  // a tap: up after 3 frames
    }}
  }}
}}

uint16_t PromptAt(int32_t x, int32_t y) {{
  if (!REXCVAR_GET(bejeweled3_touch_prompts)) return 0;
  std::lock_guard<std::mutex> lock(g_prompt_lock);
  const uint32_t now = g_prompt_frame.load(std::memory_order_relaxed);
  constexpr int32_t kPad = 10, kLabel = 190;
  for (const PromptGlyph& g : g_prompts) {{
    if (!g.button || now - g.frame > 3) continue;
    int32_t right = g.x + g.w + kPad;
    if (g.w == g.h) {{  // a face button: its label is to its right, up to the next glyph of the row
      right = g.x + g.w + kLabel;
      for (const PromptGlyph& o : g_prompts)
        if (o.button && now - o.frame <= 3 && o.x > g.x && std::abs(o.y - g.y) < 24) right = std::min(right, o.x - kPad);
    }}
    if (x >= g.x - kPad && x < right && y >= g.y - kPad && y < g.y + g.h + kPad) return g.button;
  }}
  return 0;
}}
}}  // namespace bejeweled3::touch

extern "C" REX_FUNC(__imp__sub_{ADDR});
REX_HOOK_RAW(sub_{ADDR}) {{  // Image::BltF(src, f1 x, f2 y, srcRect*, clipRect*, color, drawMode)
  using namespace bejeweled3::touch;
  if (const uint16_t button = GlyphButton(base, ctx.r4.u32)) {{
    const uint32_t rect = ctx.r5.u32;
    PromptGlyph g{{button, int16_t(ctx.f1.f64), int16_t(ctx.f2.f64), int16_t(Load32(base, rect + 8)),
                  int16_t(Load32(base, rect + 12)), g_prompt_frame.load(std::memory_order_relaxed)}};
    if (g.w <= 0 || g.h <= 0) {{  // the rectangle reads empty here: the glyph images' own sizes
      const bool shoulder = button == 0x0100 || button == 0x0200;
      g.w = shoulder ? 131 : 42;
      g.h = shoulder ? 58 : 42;
    }}
    std::lock_guard<std::mutex> lock(g_prompt_lock);
    bool placed = false;
    for (PromptGlyph& o : g_prompts) {{  // the same glyph at the same place: refresh it
      if (o.button == g.button && o.x == g.x && o.y == g.y) {{
        o = g;
        placed = true;
        break;
      }}
    }}
    if (!placed) {{
      g_prompts[g_prompt_next] = g;
      g_prompt_next = (g_prompt_next + 1) % kPromptSlots;
    }}
  }}
  __imp__sub_{ADDR}(ctx, base);
}}
'''
for inc in ('#include <mutex>', '#include <atomic>', '#include <string_view>'):
    if inc not in s:
        s = s.replace('#include <string>', '#include <string>\n' + inc, 1)
p.write_text(s)
print('bejeweled3_touch.cpp: patched')
