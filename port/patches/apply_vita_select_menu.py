#!/usr/bin/env python3
"""The frame rate menu and its hint drawn by the game itself (2026-12-20), in the style of Bejeweled 3's own settings menu, and
only on the main menu, not on the Loading screen. The game's own drawing functions, its own pictures (dialog frame, dialog buttons, prompt button) and its own fonts, as they lie in
memory: nothing is copied out of the game. ImGui only reads the buttons and taps now and draws nothing. Drawn at the end of the game's frame (n_823FBC48).
After apply_vita_fps_box.py. The blocks are replaced when they changed.
usage: apply_vita_select_menu.py <tree>"""
import pathlib
import re
import sys

tree = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
MARK = 'apply_vita_select_menu.py'


def put(s, begin, end, block, where, what):
    if begin in s:
        return s[:s.index(begin)] + block + s[s.index(end) + len(end):]
    if s.count(where) != 1:
        sys.exit(f'select_menu: {what}: {s.count(where)} places')
    return s.replace(where, block + where)


def save(p, o, s):
    if o != s:
        p.write_text(s)
        print('select_menu:', p.name)


# ---- the drawing ----
B, E = '// select menu begin\n', '// select menu end\n'
p = tree / 'app/src/bejeweled3_frame_hooks.cpp'
o = s = p.read_text()
block = B + '// ' + MARK + (pathlib.Path(__file__).with_name('select_menu_block.h')).read_text() + E
if B in s:
    s = s[:s.index(B)] + block + s[s.index(E) + len(E):]
else:
    s = s.rstrip('\n') + '\n\n' + block
if 'g_bj3_title_menu' not in s[:s.index(B)]:
    a = 'extern "C" void bj3_title_menu_drawn(uint8_t* base, uint32_t menu) {\n'
    if s.count(a) != 1:
        sys.exit('select_menu: apply_vita_fps_menu.py first')
    s = s.replace(a, 'static uint32_t g_bj3_title_menu = 0;  // ' + MARK + '\n' + a + '  g_bj3_title_menu = menu;\n')
save(p, o, s)

# ---- its place: the end of the game's frame, the frame's Graphics at r31+112 ----
p = tree / 'app/generated/hot/n_823FBC48.h'
o = s = p.read_text()
if MARK not in s:
    a = 'void Bj3FrameStart(PPCContext& ctx, uint8_t* base, uint32_t image);'
    if s.count(a) != 1:
        sys.exit('select_menu: apply_vita_pictures.py\'s line in n_823FBC48.h not found (run it first)')
    s = s.replace(a, f'void Bj3SelectMenuDraw(PPCContext& ctx, uint8_t* base, uint32_t g);  // {MARK}\n' + a)
    i = s.index('ctx.lr = 0x823FBDB8;')
    # the destructor of the Graphics follows: `l_r3 = r31 + 112` just before it
    j = s.rindex('\n', 0, s.rindex('l_r3', 0, i)) + 1
    s = s[:j] + '\t{ const PPCContext was = ctx; ctx.r1 = l_r1; Bj3SelectMenuDraw(ctx, base, r31.u32 + 112); ctx = was; }  // ' + MARK + '\n' + s[j:]
save(p, o, s)

# ---- ImGui's part: buttons and taps only ----
p = tree / 'app/src/game_menu.cpp'
o = s = p.read_text()
B2, E2 = '// frame rate box begin\n', '// frame rate box end\n'
if B2 not in s:
    sys.exit('select_menu: apply_vita_fps_box.py first')
logic = B2 + '// apply_vita_fps_box.py, ' + MARK + ''': the buttons and taps of the frame rate menu; the game draws it (bejeweled3_frame_hooks.cpp)
extern "C" int bj3_menu_take_tap(float* x, float* y);  // bejeweled3_touch.cpp: a tap while the menu is open, 0..1 of the screen
extern "C" int bj3_select_menu_hit(float x, float y);  // 0 / 1: the two buttons, 2: OK or outside, -1: nothing
extern "C" void bj3_select_menu_state(int open, int fps);
void GameMenuDialog::Bj3Box(ImGuiIO& io) {
  (void)io;
  Setting* cap = nullptr;
  for (Setting& s : settings_)
    if (s.key == "frame_cap") cap = &s;
  if (!cap || cap->choices.size() < 2) return;
  int index[2] = {-1, -1};
  for (size_t c = 0; c < cap->choices.size(); ++c) {
    const int fps = std::atoi(cap->choices[c].raw.c_str());
    if (fps == 30) index[0] = int(c);
    if (fps == 60) index[1] = int(c);
  }
  int chosen = cap->value;
  bool close = false;
  float tx = 0, ty = 0;
  const bool tap = bj3_menu_take_tap(&tx, &ty) != 0;
  if (state_ == State::kOpen) {
    if (Pressed(ImGuiKey_GamepadDpadLeft) || Pressed(ImGuiKey_GamepadDpadUp)) chosen = index[0];
    if (Pressed(ImGuiKey_GamepadDpadRight) || Pressed(ImGuiKey_GamepadDpadDown)) chosen = index[1];
    if (tap) {
      const int hit = bj3_select_menu_hit(tx, ty);
      if (hit == 0 || hit == 1) chosen = index[hit];
      close = hit == 2;
    }
    close = close || Pressed(ImGuiKey_GamepadFaceRight, ImGuiKey_GamepadFaceDown, ImGuiKey_GamepadStart, false);
  }
  if (chosen != cap->value && chosen >= 0) {
    cap->value = chosen;
    cap->dirty = true;
    Apply(*cap);
    REXLOG_INFO("[fpsmenu] {} fps", cap->choices[size_t(chosen)].raw);
  }
  bj3_select_menu_state(close ? 0 : 1, cap->value == index[1] ? 60 : 30);
  if (close) BeginClose();
}
''' + E2
s = s[:s.index(B2)] + logic + s[s.index(E2) + len(E2):]
a = 'bool GameMenuDialog::WantsFrameVita() { return bj3_menu_request_pending() || bj3_main_menu_shown() || g_pad_was != 0; }'
if a in s:
    s = s.replace(a, f'bool GameMenuDialog::WantsFrameVita() {{ return bj3_menu_request_pending() || g_pad_was != 0; }}  // {MARK}: the hint is the game\'s')
i = s.find('// The main menu\'s page: how to reach this menu, small, at the bottom.\n')
if i >= 0:
    s = s[:i] + s[s.index(B2):]
s = s.replace('  if (state_ == State::kClosed) {\n    Bj3Hint(io);\n    return;\n  }\n', '')
a = '  // The heavy live settings (the resolutions, MSAA) take their last choice now, once.\n'
if 'bj3_select_menu_state(0' not in s:
    if s.count(a) != 1:
        sys.exit('select_menu: BeginClose')
    s = s.replace(a, '#if defined(__vita__)\n  bj3_select_menu_state(0, 0);  // ' + MARK + '\n#endif\n' + a)
save(p, o, s)
p = tree / 'app/src/game_menu.h'
o = s = p.read_text()
s = s.replace('  void Bj3Hint(ImGuiIO& io);\n', '')
save(p, o, s)
