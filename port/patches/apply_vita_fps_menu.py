#!/usr/bin/env python3
"""Frame rate menu (2026-12-20): a key combination the game does not use opens it; it sets the frame rate limit to 30 or 60 fps. A line at the
bottom of the main menu tells how.

 - Hold SELECT (0.7 s): the in-game menu (game_menu.cpp, the Switch port's, until now never opened on the Vita) opens or
   closes. SELECT never reaches the game while held: a short press is given to the game when it is let go (press, then
   release 0.1 s later), so a tap still works as before; a hold is the menu's only.
 - The menu gets the Vita's buttons (it had none: on the Switch its driver fed ImGui), shows the Settings tab only, and its
   first row is "Framerate cap": 30 fps / 60 fps (frame_cap, written to bejeweled3.toml, applied at once). 30 fps = every
   second display refresh (the game's own interval on the Xbox); the game's speed does not change (one logic update per
   1/60 s that passed, bejeweled3_fps_updates). Switch-only rows (rumble, Joy-Con, menu buttons) are left out.
 - The main menu's page shows "Hold SELECT: frame rate" small at the bottom (ImGui, only while that page is up).
 - Check aid: fpsmenucheck.txt logs the main menu's buttons (visible, place) twice a second.
Applies to the work trees (sdk + app). Idempotent: an edit already present is skipped."""
import pathlib, sys

tree = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
MARK = 'apply_vita_fps_menu.py'


def edit(rel, pairs, append=None):
    p = tree / rel
    s = orig = p.read_text()
    if MARK in s:
        return
    for old, new in pairs:
        if s.count(old) != 1:
            sys.exit(f'{rel}: anchor found {s.count(old)} times: {old[:100]!r}')
        s = s.replace(old, new)
    if append:
        s = s.rstrip('\n') + '\n' + append
    if s != orig:
        p.write_text(s)
        print('fps_menu:', rel)


# ---- the gamepad driver: SELECT held = the menu; a tap reaches the game on release ----
edit('sdk/src/input/sdl/sdl_input_driver.cpp', [
    ('''  auto xbutton = xbutton_lookup.at(event.gbutton.button);
''', '''  auto xbutton = xbutton_lookup.at(event.gbutton.button);
#if defined(__vita__)
  // apply_vita_fps_menu.py: the buttons as pressed (the menu reads them), and SELECT kept from the game while held.
  if (event.gbutton.down) bj3pad::g_raw.fetch_or(xbutton); else bj3pad::g_raw.fetch_and(uint16_t(~xbutton));
  if (xbutton == X_INPUT_GAMEPAD_BACK) {
    const uint64_t now = SDL_GetTicks();
    if (event.gbutton.down) {
      bj3pad::g_back_at = now, bj3pad::g_back_held = true, bj3pad::g_back_used = false;
    } else {
      bj3pad::g_back_held = false;
      if (!bj3pad::g_back_used) {  // a tap: the game gets it now
        controller.state.gamepad.buttons = uint16_t(uint16_t(controller.state.gamepad.buttons) | X_INPUT_GAMEPAD_BACK);
        controller.state_changed = true;
        bj3pad::g_back_release = now + 100;
      }
    }
    return;
  }
#endif
'''),
    ('''X_RESULT SDLInputDriver::GetDeviceState(DeviceId id, X_INPUT_STATE* out_state) {
  assert(sdl_events_initialized_ && SDL_Gamepad_initialized_);
''', '''X_RESULT SDLInputDriver::GetDeviceState(DeviceId id, X_INPUT_STATE* out_state) {
  assert(sdl_events_initialized_ && SDL_Gamepad_initialized_);
#if defined(__vita__)
  {  // apply_vita_fps_menu.py: SELECT held long enough opens (or closes) the menu; a tap's release
    const uint64_t now = SDL_GetTicks();
    if (bj3pad::g_back_held && !bj3pad::g_back_used && now - bj3pad::g_back_at >= 700) {
      bj3pad::g_back_used = true;
      bj3pad::g_menu_request.store(true);
      REXLOG_INFO("[fpsmenu] SELECT held: menu");
    }
    if (bj3pad::g_back_release && now >= bj3pad::g_back_release) {
      bj3pad::g_back_release = 0;
      auto guard = DrainAndLock();
      for (auto& c : controllers_) {
        c.state.gamepad.buttons = uint16_t(uint16_t(c.state.gamepad.buttons) & uint16_t(~X_INPUT_GAMEPAD_BACK));
        c.state_changed = true;
      }
    }
  }
#endif
'''),
], append='''
#if defined(__vita__)
// apply_vita_fps_menu.py: for game_menu.cpp
extern "C" uint32_t bj3_pad_raw(void) { return rex::input::sdl::bj3pad::g_raw.load(); }
extern "C" int bj3_menu_take_request(void) { return rex::input::sdl::bj3pad::g_menu_request.exchange(false) ? 1 : 0; }
extern "C" int bj3_menu_request_pending(void) { return rex::input::sdl::bj3pad::g_menu_request.load() ? 1 : 0; }
#endif
''')
# the state, in the driver's namespace (before its first function)
p = tree / 'sdk/src/input/sdl/sdl_input_driver.cpp'
s = p.read_text()
if 'namespace bj3pad' not in s:
    a = 'X_RESULT SDLInputDriver::GetDeviceCapabilities('
    if s.count(a) != 1:
        sys.exit('fps_menu: GetDeviceCapabilities not found once')
    s = s.replace(a, '''#if defined(__vita__)
namespace bj3pad {  // apply_vita_fps_menu.py
std::atomic<uint16_t> g_raw{0};
std::atomic<bool> g_menu_request{false};
uint64_t g_back_at = 0, g_back_release = 0;
bool g_back_held = false, g_back_used = false;
}  // namespace bj3pad
#endif

''' + a, 1)
    if '#include <atomic>' not in s:
        s = s.replace('#include ', '#include <atomic>\n#include ', 1)
    p.write_text(s)

# ---- the menu: the Vita's buttons, Settings only, the request, the main menu's hint ----
edit('app/src/game_menu.h', [
    ('  bool WantsFrame() const override { return state_ != State::kClosed; }',
     '  bool WantsFrame() const override { return state_ != State::kClosed || WantsFrameVita(); }  // apply_vita_fps_menu.py\n'
     '  static bool WantsFrameVita();'),
    ('  void Toggle();\n', '  void Toggle();\n  void Bj3FeedPad(ImGuiIO& io);  // apply_vita_fps_menu.py\n  void Bj3Hint(ImGuiIO& io);\n'),
])
edit('app/src/game_menu.cpp', [
    ('''void GameMenuDialog::OnDraw(ImGuiIO& io) {
  if (state_ == State::kClosed)
    return;
''', '''void GameMenuDialog::OnDraw(ImGuiIO& io) {
#if defined(__vita__)
  Bj3FeedPad(io);  // apply_vita_fps_menu.py
  if (bj3_menu_take_request()) {
    Toggle();
    tab_ = kSettings;
  }
  if (state_ == State::kClosed) {
    Bj3Hint(io);
    return;
  }
#endif
  if (state_ == State::kClosed)
    return;
'''),
    ('''    if (Pressed(ImGuiKey_GamepadL1, ImGuiKey_PageUp, ImGuiKey_None, false))
      tab_ = (tab_ + kTabCount - 1) % kTabCount;
    if (Pressed(ImGuiKey_GamepadR1, ImGuiKey_PageDown, ImGuiKey_None, false))
      tab_ = (tab_ + 1) % kTabCount;
''', '''#if !defined(__vita__)  // apply_vita_fps_menu.py: the Settings tab only
    if (Pressed(ImGuiKey_GamepadL1, ImGuiKey_PageUp, ImGuiKey_None, false))
      tab_ = (tab_ + kTabCount - 1) % kTabCount;
    if (Pressed(ImGuiKey_GamepadR1, ImGuiKey_PageDown, ImGuiKey_None, false))
      tab_ = (tab_ + 1) % kTabCount;
#endif
'''),
    ('''    DrawTabs(width);
''', '''#if !defined(__vita__)  // apply_vita_fps_menu.py
    DrawTabs(width);
#else
    (void)width;
#endif
'''),
    ('''void GameMenuDialog::Toggle() {''', '''#if defined(__vita__)
// apply_vita_fps_menu.py: the Vita's buttons as ImGui's gamepad keys (the Switch's driver fed them there; SDL's does not).
extern "C" uint32_t bj3_pad_raw(void);
extern "C" int bj3_menu_take_request(void);
extern "C" int bj3_menu_request_pending(void);
extern "C" int bj3_main_menu_shown(void);
namespace {
uint32_t g_pad_was = 0;
}
void GameMenuDialog::Bj3FeedPad(ImGuiIO& io) {
  static const struct { uint16_t bit; ImGuiKey key; } kMap[] = {
      {0x1000, ImGuiKey_GamepadFaceDown}, {0x2000, ImGuiKey_GamepadFaceRight}, {0x4000, ImGuiKey_GamepadFaceLeft},
      {0x8000, ImGuiKey_GamepadFaceUp},   {0x0001, ImGuiKey_GamepadDpadUp},    {0x0002, ImGuiKey_GamepadDpadDown},
      {0x0004, ImGuiKey_GamepadDpadLeft}, {0x0008, ImGuiKey_GamepadDpadRight}, {0x0010, ImGuiKey_GamepadStart},
      {0x0020, ImGuiKey_GamepadBack},     {0x0100, ImGuiKey_GamepadL1},        {0x0200, ImGuiKey_GamepadR1}};
  io.BackendFlags |= ImGuiBackendFlags_HasGamepad;  // else ImGui drops every gamepad key
  const uint32_t now = bj3_pad_raw();
  if (now == g_pad_was)
    return;
  for (const auto& m : kMap)
    if ((now ^ g_pad_was) & m.bit)
      io.AddKeyEvent(m.key, (now & m.bit) != 0);
  g_pad_was = now;
}
bool GameMenuDialog::WantsFrameVita() { return bj3_menu_request_pending() || bj3_main_menu_shown() || g_pad_was != 0; }
// The main menu's page: how to reach this menu, small, at the bottom.
void GameMenuDialog::Bj3Hint(ImGuiIO& io) {
  if (!bj3_main_menu_shown())
    return;
  ImFont* font = g_font_small_text ? g_font_small_text : ImGui::GetFont();
  const float size = g_size_text[0] > 0.0f ? g_size_text[0] : 18.0f;
  const char* text = "Hold SELECT: frame rate (30 / 60 fps)";
  const ImVec2 dim = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
  const ImVec2 at(std::floor((io.DisplaySize.x - dim.x) * 0.5f), std::floor(io.DisplaySize.y - dim.y - 6.0f));
  ImDrawList* d = ImGui::GetForegroundDrawList();
  d->AddText(font, size, ImVec2(at.x + 1.0f, at.y + 1.0f), IM_COL32(0, 0, 0, 170), text);
  d->AddText(font, size, at, IM_COL32(235, 235, 235, 200), text);
}
#else
bool GameMenuDialog::WantsFrameVita() { return false; }
#endif

void GameMenuDialog::Toggle() {'''),
])

# ---- the rows: frame cap first (30 / 60), Switch-only rows out; the cap itself ----
p = tree / 'app/src/game_menu_text.h'
s = p.read_text()
n = s.replace('"Up/Down: choose   Left/Right: change   L/R: tabs   +: close"', '"Up/Down: choose   Left/Right: change   START: close"')
if n != s:
    p.write_text(n)
    print('fps_menu: game_menu_text.h')
edit('app/src/bejeweled3_menu_rows.cpp', [
    ('''void Rows(std::vector<Setting>& rows, int /*language_row*/, const std::string& /*file*/) {
  std::vector<Setting> out;
''', '''void Rows(std::vector<Setting>& rows, int /*language_row*/, const std::string& /*file*/) {
  std::vector<Setting> out;
#if defined(__vita__)
  for (Setting& s : rows)  // apply_vita_fps_menu.py: the frame rate first, 30 or 60
    if (s.key == "frame_cap") {
      s.choices.erase(std::remove_if(s.choices.begin(), s.choices.end(), [](const Choice& c) { return c.raw != "30" && c.raw != "60"; }),
                      s.choices.end());
      s.default_choice = int(s.choices.size()) - 1;
      s.help = "30 fps: steadier, and the battery lasts longer. 60 fps: smoother where the Vita keeps up. The game runs at the same speed either way.";
      out.push_back(std::move(s));
    }
#endif
'''),
    ('''  for (Setting& s : rows)
    if (s.key == "input_rumble" || s.key == "input_xbox_layout" || s.key == "input_joycon_sideways")
      out.push_back(std::move(s));''', '''#if !defined(__vita__)  // apply_vita_fps_menu.py: no rumble or Joy-Con on the Vita
  for (Setting& s : rows)
    if (s.key == "input_rumble" || s.key == "input_xbox_layout" || s.key == "input_joycon_sideways")
      out.push_back(std::move(s));
#endif'''),
    ('''  for (const char* key : {"input_menu_combo", "menu_color", "menu_font", "menu_background_opacity"})''',
     '''#if defined(__vita__)
  for (const char* key : {"menu_color", "menu_font", "menu_background_opacity"})  // apply_vita_fps_menu.py: SELECT opens it
#else
  for (const char* key : {"input_menu_combo", "menu_color", "menu_font", "menu_background_opacity"})
#endif'''),
    ('''void BlurSetFrameCapLive(int /*fps*/) {}
int BlurFrameCapNow() { return 0; }''', '''#if defined(__vita__)
// apply_vita_fps_menu.py: the frame rate cap, 30 or 60 (bejeweled3_frame_hooks.cpp, PaceRenutSwap); from the file at start.
REXCVAR_DEFINE_STRING(frame_cap, "30", "Bejeweled3", "Frame rate cap: \\"30\\" or \\"60\\" (the game's speed is the same)");
#include <atomic>
#include <cstdlib>
static std::atomic<int> g_bj3_frame_cap{-1};
void BlurSetFrameCapLive(int fps) {
  g_bj3_frame_cap.store(fps == 30 ? 30 : 60, std::memory_order_relaxed);
  rex::cvar::SetFlagByName("frame_cap", fps == 30 ? "30" : "60");
}
int BlurFrameCapNow() {
  int v = g_bj3_frame_cap.load(std::memory_order_relaxed);
  if (v < 0) {
    v = std::atoi(REXCVAR_GET(frame_cap).c_str()) == 30 ? 30 : 60;
    g_bj3_frame_cap.store(v, std::memory_order_relaxed);
  }
  return v;
}
#else
void BlurSetFrameCapLive(int /*fps*/) {}
int BlurFrameCapNow() { return 0; }
#endif'''),
    ('#include <string>\n#include <vector>\n', '#include <algorithm>\n#include <string>\n#include <vector>\n'),
])

# ---- the pacing ----
edit('app/src/bejeweled3_frame_hooks.cpp', [
    ('''void PaceRenutSwap(uint32_t interval) {
  using Clock = std::chrono::steady_clock;''', '''}  // namespace
int BlurFrameCapNow();  // apply_vita_fps_menu.py (bejeweled3_menu_rows.cpp)
namespace {
void PaceRenutSwap(uint32_t interval) {
#if defined(__vita__)
  if (interval == 1 && BlurFrameCapNow() == 30) interval = 2;  // apply_vita_fps_menu.py: every second refresh
#endif
  using Clock = std::chrono::steady_clock;'''),
], append='''
#if defined(__vita__)
// apply_vita_fps_menu.py: the mode selection wheel is up (its Draw ran within the last frames and its buttons are there).
#include <atomic>
static std::atomic<uint64_t> g_bj3_main_menu_frame{0};
static std::atomic<uint32_t> g_bj3_main_menu_page{0};
extern "C" void bj3_main_menu_drawn(uint8_t* base, uint32_t menu) {
  // The eight buttons (+172..+200): visible (+80) and place (+0x2C x, +0x30 y), as the check found them.
  auto ld32 = [&](uint32_t a) { uint32_t v; std::memcpy(&v, ::rex::memory::GuestPtr(base, a), 4); return __builtin_bswap32(v); };
  uint32_t shown = 0;
  static uint32_t calls = 0;
  static const bool check = [] { FILE* f = std::fopen("ux0:data/bejeweled3/fpsmenucheck.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
  char line[400];
  int at = 0;
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t b = ld32(menu + 172 + 4 * i);
    if (!b) continue;
    const bool vis = *::rex::memory::GuestPtr(base, b + 80) != 0;
    const int32_t x = int32_t(ld32(b + 0x2C)), y = int32_t(ld32(b + 0x30));
    if (vis && x > -200 && x < 1480 && y > -100 && y < 820) ++shown;
    if (check && at < 360) at += std::snprintf(line + at, sizeof line - at, " %u:%d,%d,%d", i, int(vis), int(x), int(y));
  }
  if (check && ++calls % 30 == 0)
    REXLOG_INFO("[fpsmenucheck] menu {:08X} visible {} buttons{}", menu, int(*::rex::memory::GuestPtr(base, menu + 80)), line);
  g_bj3_main_menu_page.store(shown >= 4 ? 1u : 0u, std::memory_order_relaxed);
  g_bj3_main_menu_frame.store(g_bejeweled3_game_frames.load(std::memory_order_relaxed), std::memory_order_relaxed);
}
// The real main menu (PLAY, HELP & OPTIONS, BADGES ...): sub_8299E130 is its Draw, +2622 its "shown" byte, +3248 its fade.
static std::atomic<uint64_t> g_bj3_title_frame{0};
extern "C" void bj3_title_menu_drawn(uint8_t* base, uint32_t menu) {
  static const bool check = [] { FILE* f = std::fopen("ux0:data/bejeweled3/fpsmenucheck.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
  static uint32_t calls = 0;
  const bool up = *::rex::memory::GuestPtr(base, menu + 2622) != 0;
  if (check && ++calls % 60 == 0) {
    uint32_t v; std::memcpy(&v, ::rex::memory::GuestPtr(base, menu + 3248), 4); v = __builtin_bswap32(v);
    float fade; std::memcpy(&fade, &v, 4);
    REXLOG_INFO("[fpsmenucheck] title {:08X} up {} fade {:.2f}; wheel page {}", menu, int(up), fade, g_bj3_main_menu_page.load(std::memory_order_relaxed));
  }
  if (up) g_bj3_title_frame.store(g_bejeweled3_game_frames.load(std::memory_order_relaxed), std::memory_order_relaxed);
}
extern "C" int bj3_main_menu_shown(void) {
  const uint64_t now = g_bejeweled3_game_frames.load(std::memory_order_relaxed);
  const uint64_t title = g_bj3_title_frame.load(std::memory_order_relaxed);
  if (!title || now - title >= 3) return 0;
  const bool wheel = g_bj3_main_menu_page.load(std::memory_order_relaxed) && now - g_bj3_main_menu_frame.load(std::memory_order_relaxed) < 3;
  return !wheel;  // the mode selection wheel (sub_8298C588) has prompts where the hint goes
}
#endif
''')

# the mode selection wheel's Draw (the start of sub_8298C588, beside apply_vita_menu_idle.py's line)
hits = [p for p in sorted((tree / 'app/generated/default').glob('bejeweled3_recomp.*.cpp')) if 'DEFINE_REX_FUNC(sub_8298C588) {' in p.read_text()]
if len(hits) != 1:
    sys.exit(f'fps_menu: sub_8298C588 found in {len(hits)} files')
s = hits[0].read_text()
if MARK not in s:
    a = '\t::bejeweled3::menuidle::Drawn();  // apply_vita_menu_idle.py\n'
    if s.count(a) != 1:
        sys.exit('fps_menu: apply_vita_menu_idle.py\'s line in sub_8298C588 not found (run it first)')
    s = s.replace(a, a + f'#if defined(__vita__)\n\tbj3_main_menu_drawn(base, ctx.r3.u32);  // {MARK}\n#endif\n')
    d = 'DEFINE_REX_FUNC(sub_8298C588) {'
    s = s.replace(d, f'extern "C" void bj3_main_menu_drawn(uint8_t*, uint32_t);  // {MARK}\n' + d, 1)
    hits[0].write_text(s)
    print('fps_menu:', hits[0].name)

# the real main menu's Draw (the start of sub_8299E130)
hits = [p for p in sorted((tree / 'app/generated/default').glob('bejeweled3_recomp.*.cpp')) if 'DEFINE_REX_FUNC(sub_8299E130) {' in p.read_text()]
if len(hits) != 1:
    sys.exit(f'fps_menu: sub_8299E130 found in {len(hits)} files')
s = hits[0].read_text()
if 'bj3_title_menu_drawn' not in s:
    d = 'DEFINE_REX_FUNC(sub_8299E130) {\n\tREX_FUNC_PROLOGUE();\n'
    s = s.replace(d, f'extern "C" void bj3_title_menu_drawn(uint8_t*, uint32_t);  // {MARK}\n' + d
                  + f'#if defined(__vita__)\n\tbj3_title_menu_drawn(base, ctx.r3.u32);  // {MARK}\n#endif\n', 1)
    hits[0].write_text(s)
    print('fps_menu:', hits[0].name)

# The overlay's vertex shader: its pipeline (overlay_drawer.cpp) numbers the inputs 0, 1, 2; the Cg text said 0, 8, 12, so the vertex program was
# refused (0x805B0003) and neither the hint nor the menu was ever drawn.
p = tree / 'app/thirdparty/plume/plume_gxm.cpp'
s = p.read_text()
a = 'void main(float4 a0, float4 a8, float4 a12, uniform float4 u_st,'
if a in s:
    i = s.index(a); j = s.index('"}\\n"},', i)
    s = s[:i] + s[i:j].replace('a8', 'a1').replace('a12', 'a2') + s[j:]
    p.write_text(s)
    print('fps_menu: overlay_vs inputs')
elif 'void main(float4 a0, float4 a1, float4 a2, uniform float4 u_st,' not in s:
    sys.exit('fps_menu: overlay_vs not found in plume_gxm.cpp')
