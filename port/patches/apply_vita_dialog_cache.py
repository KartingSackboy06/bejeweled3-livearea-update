#!/usr/bin/env python3
"""The picture behind a dialog is kept (2026-12-19, NATIVE_REWRITE_PLAN.md). Off: nodialogcache.txt.
While a dialog is open the game draws the whole screen below it, blurs it and covers it with the blurred picture, every frame.
Once the dialog has faded in, the blurred picture (the under-dialog widget's second one, +164) covers the screen completely, so it
is drawn again from the live screen ten times a second in the first second and after something below it moved, then it stands
still; in between, the widgets below it are not drawn (they are
still updated) and the picture is shown as it is. The dialogs themselves are drawn every frame. Needs apply_vita_menus.py.
 - 823FBC48 (WidgetManager::DrawScreen) decides once a frame and leaves out the children below the one that holds the
   under-dialog widget; 82407E30 (WidgetContainer::DrawAll) does the same inside that one;
 - 82951BA8 (that widget's Draw): shows the kept picture. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
MARK = 'apply_vita_dialog_cache.py'
todo = {}


def text(p):
    return todo[p] if p in todo else p.read_text()


def once(p, old, new):
    s = text(p)
    if s.count(old) != 1:
        sys.exit(f'dialog_cache: {p.name}: anchor found {s.count(old)} times: {old[:70]!r}')
    todo[p] = s.replace(old, new)


p = root / 'app/generated/hot/n_82407E30.h'
if MARK not in text(p):
    once(p, 'loc_82407F80:\n', f'loc_82407F80:\n\tbj3_under = Bejeweled3DialogInner(base, r29.u32);  // {MARK}: 0 = draw everything\n')
    once(p, 'loc_82407FC4:\n', f'''loc_82407FC4:
	if (bj3_under) {{  // {MARK}
		if (r28.u32 != bj3_under) goto loc_82408008;
		bj3_under = 0;
	}}
''')
    once(p, 'inline void Native(PPCContext& ctx, uint8_t* base) {\n', f'inline void Native(PPCContext& ctx, uint8_t* base) {{\n\tuint32_t bj3_under = 0;  // {MARK}\n')
    s = text(p)
    i = s.index('namespace bejeweled3::hot')
    todo[p] = s[:i] + f'uint32_t Bejeweled3DialogInner(uint8_t* base, uint32_t container);  // {MARK}\n' + s[i:]

p = root / 'app/generated/hot/n_823FBC48.h'
if MARK not in text(p):
    s = text(p)
    i = s.index('loc_823FBD30:\n')
    j = s.index('\tif (cr0.eq) goto loc_823FBDA0;\n', i) + len('\tif (cr0.eq) goto loc_823FBDA0;\n')
    s = s[:j] + f'''\tif (bj3_under) {{  // {MARK}
\t\tif (r29.u32 != bj3_under) goto loc_823FBDA0;
\t\tbj3_under = 0;
\t}}
''' + s[j:]
    i = s.index('#pragma once\n') + len('#pragma once\n')  # at file level, before every namespace
    todo[p] = s[:i] + f'uint32_t Bejeweled3DialogTop(uint8_t* base, uint32_t manager);  // {MARK}\n' + s[i:]
    once(p, 'inline void Native(PPCContext& ctx, uint8_t* base) {\n',
         f'inline void Native(PPCContext& ctx, uint8_t* base) {{\n\tuint32_t bj3_under = Bejeweled3DialogTop(base, ctx.r3.u32);  // {MARK}: 0 = draw everything\n')
files = sorted((root / 'app/generated/default').glob('bejeweled3_recomp.*.cpp'))
hits = [q for q in files if '\nDEFINE_REX_FUNC(sub_82951BA8) {\n' in text(q)]
if len(hits) != 1:
    sys.exit('dialog_cache: sub_82951BA8 not found once')
p = hits[0]
if MARK not in text(p):
    once(p, 'loc_82951C44:\n', f'''loc_82951C44:
	if (Bejeweled3DialogShowKept(base, r30.u32)) {{  // {MARK}: the kept picture, as the end of this function draws it (829523F8..)
		ctx.r4.s64 = 1;
		ctx.r3.u64 = r21.u64;
		REX_INL(sub_82409BC0)(ctx, base);
		ctx.r4.s64 = 255;
		ctx.r5.s64 = 255;
		ctx.r6.s64 = 255;
		ctx.r7.s64 = 255;
		ctx.r3.s64 = r31.s64 + 80;
		REX_INL(sub_8240F890)(ctx, base);
		ctx.r4.u64 = ctx.r3.u64;
		ctx.r3.u64 = r21.u64;
		ctx.lr = 0x82952440;
		__imp__sub_8240BB58(ctx, base);
		const uint32_t app = REX_LOAD_D_U32(r22.u32, 9180);
		ctx.r4.u64 = REX_LOAD_D_U32(r30.u32, 164);
		REX_STORE_D_U32(r31.u32, 304, 0);
		REX_STORE_D_U32(r31.u32, 308, 0);
		REX_STORE_D_U32(r31.u32, 312, REX_LOAD_D_U32(ctx.r4.u32, 44));
		REX_STORE_D_U32(r31.u32, 316, REX_LOAD_D_U32(ctx.r4.u32, 48));
		ctx.r5.s64 = int64_t(app) + 1620;
		ctx.r6.s64 = r31.s64 + 304;
		ctx.r3.u64 = r21.u64;
		ctx.lr = 0x829524A0;
		sub_8240C0A0(ctx, base);
		goto loc_8295250C;
	}}
''')
    first, rest = text(p).split('\n', 1)
    todo[p] = first + f'\nbool Bejeweled3DialogShowKept(uint8_t* base, uint32_t widget);  // {MARK}\n' + rest

p = root / 'app/src/bejeweled3_frame_hooks.cpp'
if MARK not in text(p):
    todo[p] = text(p).rstrip('\n') + f'''

// {MARK}: the kept picture behind a dialog.
namespace {{
constexpr uint32_t kUnderDialogVtable = 0x82284538u;
struct {{
  uint32_t widget = 0, picture = 0, made_frame = 0, show_frame = ~0u, scene = 0, remade = 0, shown = 0;
  std::chrono::steady_clock::time_point made, changed, told;
}} g_dialog;
// What lies below the dialog: which widgets are visible and where they are.
bool DialogScene(uint8_t* base, uint32_t container, uint32_t under, int depth, uint32_t* hash) {{  // true: reached `under`
  const uint32_t head = BgLoad32(base, container + 4);
  int guard = 0;
  for (uint32_t n = head ? BgLoad32(base, head) : 0; n && n != head && guard < 64; n = BgLoad32(base, n), ++guard) {{
    const uint32_t w = BgLoad32(base, n + 8);
    if (w == under) return true;
    if (!w || !*::rex::memory::GuestPtr(base, w + 80)) continue;
    for (const uint32_t v : {{w, BgLoad32(base, w + 44), BgLoad32(base, w + 48)}}) *hash = (*hash ^ v) * 16777619u;
    if (depth && BgLoad32(base, w + 8) && DialogScene(base, w, under, depth - 1, hash)) return true;
  }}
  return false;
}}
bool DialogSteady(uint8_t* base, uint32_t w) {{  // faded in completely: it covers the screen
  const uint32_t app = BgLoad32(base, 0x82FB23DCu);
  return app && BgLoad32(base, app + 2860) == 0x3F800000u && BgLoad32(base, app + 16) && BgLoad32(base, w + 160) && BgLoad32(base, w + 164);
}}
}}  // namespace
// The topmost visible child of a container that is, or holds, the under-dialog widget (0: none); *under = that widget.
static uint32_t DialogChild(uint8_t* base, uint32_t container, uint32_t* under, int depth) {{
  const uint32_t head = BgLoad32(base, container + 4);
  uint32_t child = 0;
  int guard = 0;
  for (uint32_t n = head ? BgLoad32(base, head) : 0; n && n != head && guard < 64; n = BgLoad32(base, n), ++guard) {{
    const uint32_t w = BgLoad32(base, n + 8);
    if (!w || !*::rex::memory::GuestPtr(base, w + 80)) continue;
    if (BgLoad32(base, w) == kUnderDialogVtable) child = w, *under = w;
    else if (depth && BgLoad32(base, w + 8) && DialogChild(base, w, under, depth - 1)) child = w;
  }}
  return child;
}}
// Once a frame, before the screen is drawn: the manager's child to start from, 0 = draw everything.
uint32_t Bejeweled3DialogTop(uint8_t* base, uint32_t manager) {{
  static const bool off = [] {{ std::FILE* f = std::fopen("ux0:data/bejeweled3/nodialogcache.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }}();
  if (off || Bejeweled3DialogSharp()) return 0;
  uint32_t under = 0;
  const uint32_t child = DialogChild(base, manager, &under, 2);
  if (!child || !DialogSteady(base, under)) {{ g_dialog.widget = 0; return 0; }}
  const auto now = std::chrono::steady_clock::now();
  const uint32_t age = g_bj3_drawn_frames - g_dialog.made_frame;
  uint32_t scene = 2166136261u;
  DialogScene(base, manager, under, 2, &scene);
  const bool same = g_dialog.widget == under && g_dialog.picture == BgLoad32(base, under + 164);
  if (!same || scene != g_dialog.scene) {{ g_dialog.scene = scene; g_dialog.changed = now; }}
  // Ten times a second for a second after the dialog opened or something below it moved, then it stands still (a check every 5 s).
  const auto hold = now - g_dialog.changed < std::chrono::milliseconds(1000) ? std::chrono::milliseconds(100) : std::chrono::milliseconds(5000);
  const bool keep = same && age != 0 && (now - g_dialog.made < hold || age < 3);
  ++(keep ? g_dialog.shown : g_dialog.remade);
  if (now - g_dialog.told > std::chrono::seconds(10)) {{
    REXLOG_INFO("[dialog] behind the dialog: drawn {{}} times, kept picture {{}} times", g_dialog.remade, g_dialog.shown);
    g_dialog.told = now; g_dialog.remade = g_dialog.shown = 0;
  }}
  if (!keep) {{  // this frame draws everything and makes the picture again
    g_dialog.widget = under;
    g_dialog.picture = BgLoad32(base, under + 164);
    g_dialog.made_frame = g_bj3_drawn_frames;
    g_dialog.made = now;
    return 0;
  }}
  g_dialog.show_frame = g_bj3_drawn_frames;
  static bool told = false;
  if (!told) {{ told = true; REXLOG_INFO("[dialog] the picture behind dialogs is kept (widget {{:08X}}, child {{:08X}})", under, child); }}
  return child;
}}
// Inside a container, in a frame that shows the kept picture.
uint32_t Bejeweled3DialogInner(uint8_t* base, uint32_t container) {{
  if (g_dialog.show_frame != g_bj3_drawn_frames) return 0;
  uint32_t under = 0;
  return DialogChild(base, container, &under, 1);
}}
bool Bejeweled3DialogShowKept(uint8_t*, uint32_t widget) {{
  return widget == g_dialog.widget && g_dialog.show_frame == g_bj3_drawn_frames;
}}
'''
for p, s in todo.items():
    if p.read_text() != s:
        p.write_text(s)
        print('dialog_cache:', p.name)
