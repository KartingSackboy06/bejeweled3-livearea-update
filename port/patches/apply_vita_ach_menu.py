#!/usr/bin/env python3
"""The Achievements box (2026-12-22, ach_menu_block.h): the game's Achievements button opens a box with the title's achievements, drawn by the game
like the frame rate box. The SDK side (XamShowAchievementsUI calls bj3_achievements_open) is in sdk/src/kernel/xam/xam_ui.cpp (bj3vita.patch).
After apply_vita_select_menu.py. The block is replaced when it changed. Idempotent.
usage: apply_vita_ach_menu.py <tree>"""
import pathlib
import shutil
import sys

tree = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
MARK = 'apply_vita_ach_menu.py'
B, E = '// achievements box begin\n', '// achievements box end\n'


def save(p, o, s):
    if o != s:
        p.write_text(s)
        print('ach_menu:', p.name)


p = tree / 'app/src/bejeweled3_frame_hooks.cpp'
o = s = p.read_text()
block = B + '// ' + MARK + pathlib.Path(__file__).with_name('ach_menu_block.h').read_text() + E
if B in s:
    s = s[:s.index(B)] + block + s[s.index(E) + len(E):]
else:
    a = '// select menu end\n'
    if s.count(a) != 1:
        sys.exit('ach_menu: apply_vita_select_menu.py first')
    s = s.replace(a, a + block)
save(p, o, s)

p = tree / 'app/generated/hot/n_823FBC48.h'
o = s = p.read_text()
if MARK not in s:
    a = 'void Bj3SelectMenuDraw(PPCContext& ctx, uint8_t* base, uint32_t g);  // apply_vita_select_menu.py\n'
    c = 'Bj3SelectMenuDraw(ctx, base, r31.u32 + 112); ctx = was; }  // apply_vita_select_menu.py\n'
    if s.count(a) != 1 or s.count(c) != 1:
        sys.exit('ach_menu: apply_vita_select_menu.py first')
    s = s.replace(a, a + f'void Bj3AchMenuDraw(PPCContext& ctx, uint8_t* base, uint32_t g);  // {MARK}\n')
    s = s.replace(c, c + '\t{ const PPCContext was = ctx; ctx.r1 = l_r1; Bj3AchMenuDraw(ctx, base, r31.u32 + 112); ctx = was; }  // ' + MARK + '\n')
save(p, o, s)

# ---- the icons and trophy cups on ImGui's layer ----
dst = tree / 'app/src/bejeweled3_ach_icons.cpp'
src = pathlib.Path(__file__).with_name('ach_icons_block.cpp')
if not dst.exists() or dst.read_text() != src.read_text():
    shutil.copyfile(src, dst)
    print('ach_menu:', dst.name)
# the SELECT glyph of the main menu's hint (our own art, tools/vita_controls_art.py --select-header), included by it
for name in ('select_glyph_png.h',):
    gsrc, gdst = pathlib.Path(__file__).with_name(name), tree / 'app/src' / name
    if not gdst.exists() or gdst.read_text() != gsrc.read_text():
        shutil.copyfile(gsrc, gdst)
        print('ach_menu:', gdst.name)
p = tree / 'app/src/bejeweled3_app.h'
o = s = p.read_text()
if MARK not in s:
    a = '  std::unique_ptr<blur::GameMenuDialog> game_menu_;  // blur-nx (2026-11-18)\n'
    b = ('    game_menu_ = std::make_unique<blur::GameMenuDialog>(drawer, config_path(), [this] { return runtime(); },\n'
         '                                                        [this] { return immediate_drawer(); });\n')
    if s.count(a) != 1 or s.count(b) != 1:
        sys.exit('ach_menu: bejeweled3_app.h: the game menu lines not found')
    s = s.replace(b, b + f'    ach_icons_ = bejeweled3::MakeAchIcons(drawer, [this] {{ return immediate_drawer(); }}, [this] {{ return runtime(); }});  // {MARK}\n')
    s = s.replace(a, a + f'  std::unique_ptr<rex::ui::ImGuiDialog> ach_icons_;  // {MARK}\n')
    k = s.index('class Bejeweled3App')
    k = s.rindex('\n', 0, k) + 1
    s = s[:k] + (f'namespace bejeweled3 {{  // {MARK}: the Achievements box\'s icons (bejeweled3_ach_icons.cpp)\n'
                 'std::unique_ptr<rex::ui::ImGuiDialog> MakeAchIcons(rex::ui::ImGuiDrawer* drawer, std::function<rex::ui::ImmediateDrawer*()> immediate,\n'
                 '                                                   std::function<rex::Runtime*()> runtime);\n}\n') + s[k:]
save(p, o, s)

p = tree / 'app/CMakeLists.txt'
o = s = p.read_text()
if 'src/bejeweled3_ach_icons.cpp' not in s:
    a = '    src/game_menu.cpp\n'
    if s.count(a) != 1:
        sys.exit('ach_menu: CMakeLists.txt: src/game_menu.cpp not found')
    s = s.replace(a, a + '    src/bejeweled3_ach_icons.cpp  # apply_vita_ach_menu.py\n')
save(p, o, s)

# ---- the frame rate menu: only on the main menu alone, and the game's sounds (game_menu.cpp, after apply_vita_select_menu.py) ----
p = tree / 'app/src/game_menu.cpp'
o = s = p.read_text()
# each edit on its own: apply_vita_select_menu.py run again puts its frame rate box back without the two sounds in it
def one(a, b, what):
    global s
    if s.count(b) == 1:
        return
    if s.count(a) != 1:
        sys.exit(f'ach_menu: game_menu.cpp: {what}: {s.count(a)} places')
    s = s.replace(a, b)
if True:
    one('extern "C" int bj3_menu_take_request(void);\n',
        'extern "C" int bj3_menu_take_request(void);\n'
        f'extern "C" void bj3_box_sound(int which);    // {MARK}: 0 press, 1 another choice (played on the game\'s thread)\n'
        f'extern "C" int bj3_fps_menu_allowed(void);  // {MARK}: the main menu alone (no Achievements box, no game dialog)\n', 'declarations')
    one('''  if (bj3_menu_take_request()) {
    Toggle();
    tab_ = kSettings;
  }
''', f'''  if (bj3_menu_take_request() && (state_ != State::kClosed || bj3_fps_menu_allowed())) {{  // {MARK}: opens only on the main menu alone
    bj3_box_sound(0);
    Toggle();
    tab_ = kSettings;
  }}
''', 'the request')
    one('''  if (chosen != cap->value && chosen >= 0) {
''', f'''  if (chosen != cap->value && chosen >= 0) {{
    bj3_box_sound(1);  // {MARK}
''', 'a new choice')
    one('''  if (close) BeginClose();
}
// frame rate box end''', f'''  if (close) {{
    bj3_box_sound(0);  // {MARK}
    BeginClose();
  }}
}}
// frame rate box end''', 'OK')
save(p, o, s)

# ---- the game's grey blur behind either box (the app's update, n_82A4FE50.h) ----
# The app keeps one "under dialog" widget (+2856, fade +2860). Each update it is put behind the top dialog and faded in while a dialog is up,
# faded out and hidden otherwise. While one of our boxes is up it goes to the front of the widget manager (its vtable +44, BringToFront; +52 is
# the PutBehind the game uses) and takes the fade-in path (with no dialog the game skips the PutBehind there).
p = tree / 'app/generated/hot/n_82A4FE50.h'
o = s = p.read_text()
if MARK not in s:
    a = '''	l_r11.u64 = REX_LOAD_D_U32(r31.u32, 892);
	cr6.compare<uint32_t>(l_r11.u32, 0, xer);
	if (!cr6.gt) goto loc_82A50084;
'''
    if s.count(a) != 1 or s.count('#pragma once\n') != 1:
        sys.exit(f'ach_menu: n_82A4FE50.h: the dialog count test: {s.count(a)} places')
    s = s.replace(a, f'''	if (bj3_any_box_open()) {{  // {MARK}: our boxes take the dialogs' grey blur
		l_r4.u64 = REX_LOAD_D_U32(r31.u32, 2856);
		if (l_r4.u32) {{
			l_r3.u64 = REX_LOAD_D_U32(r31.u32, 880);
			l_r11.u64 = REX_LOAD_D_U32(l_r3.u32, 0);
			l_r10.u64 = REX_LOAD_D_U32(l_r11.u32, 44);
			ctr.u64 = l_r10.u64;
			ctx.lr = 0x82A4FF10;
			{{ do {{ ctx.r3 = l_r3; ctx.r4 = l_r4; ctx.r10 = l_r10; ctx.r11 = l_r11; }} while (0); REX_CALL_INDIRECT_FUNC(ctr.u32); BEJEWELED3_SYNC_IN(); }}
		}}
		goto loc_82A4FFD8;
	}}
''' + a)
    s = s.replace('#pragma once\n', f'#pragma once\nextern "C" int bj3_any_box_open(void);  // {MARK}\n', 1)
save(p, o, s)
