#!/usr/bin/env python3
"""The Quest screen's update, 100 times a second, took 28 % of the main thread whenever the screen was up, also behind a board that is won or being opened
(c38p_a, 2026-12-20, NATIVE_REWRITE_PLAN.md). In sub_8296F5F0:
1. Five times a step the id of "IMAGE_QUEST_..%d" was looked up by its text (format, two string copies, a search through all names): the ids never change, so they
   are kept.
2. The eight relic buttons at the top are set up again from scratch each step (text searches, sizes, positions). Now once for each picture while the page moves
   and every fifth step while it stands still; a change of page or state sets them up at once.
Off: ux0:data/bejeweled3/noquestupd.txt. After apply_vita_quest.py and apply_vita_mode_test.py. Idempotent (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_quest_update.py'
hits = [p for p in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_8296F5F0)' in p.read_text()]
if len(hits) != 1:
    sys.exit('quest_update: sub_8296F5F0 not found once')
p = hits[0]
s = p.read_text()
if MARK not in s:
    i = s.index('DEFINE_REX_FUNC(sub_8296F5F0)')
    e = s.find('DEFINE_REX_FUNC(', i + 10)
    e = e if e > 0 else len(s)
    b = s[i:e]

    def once(old, new, what):
        global b
        if b.count(old) != 1:
            sys.exit(f'quest_update: {what}: {b.count(old)} places')
        b = b.replace(old, new)

    once('\t// addi r4,r18,21728\n', f'''	if (const int kept = Bj3QuestPicId(r27.s32); kept != -2) {{  // {MARK}
		r29.s64 = kept;
		r30.u64 = kept != -1;
		goto loc_bj3_pic_known;
	}}
	// addi r4,r18,21728
''', 'names')
    once('\t// clrlwi r11,r30,24\n\tctx.r11.u64 = r30.u32 & 0xFF;\n\t// stw r14,1492(r31)\n',
         f'\tBj3QuestPicIdKeep(r27.s32, r29.s32);  // {MARK}\nloc_bj3_pic_known:\n\t// clrlwi r11,r30,24\n\tctx.r11.u64 = r30.u32 & 0xFF;\n\t// stw r14,1492(r31)\n', 'names done')
    once('\t// b 0x8297005c\n\tgoto loc_8297005C;\n', f'''	if (Bj3QuestButtonsWait(ctx, base, r24.u32)) {{  // {MARK}
		r25.u64 = REX_LOAD_D_U32(r31.u32, 144);
		r26.s64 = 1200;
		goto loc_bj3_buttons_done;
	}}
	ctx.r11.s64 = r31.s64 + 848;
	// b 0x8297005c
	goto loc_8297005C;
''', 'buttons')
    once('\tif (cr6.lt) goto loc_82970058;\n', '\tif (cr6.lt) goto loc_82970058;\nloc_bj3_buttons_done:\n', 'buttons done')
    s = s[:i] + f'''int Bj3QuestPicId(int n);  // {MARK}
void Bj3QuestPicIdKeep(int n, int id);
bool Bj3QuestButtonsWait(PPCContext& ctx, uint8_t* base, uint32_t screen);
''' + b + s[e:]
    p.write_text(s)
    print('quest_update:', p.name)
h = root / 'src/bejeweled3_frame_hooks.cpp'
s = h.read_text()
BLOCK = f'''
// quest update begin
// {MARK}
extern "C" REX_FUNC(sub_82420BD8);
static const bool g_bj3_no_quest_update = [] {{ std::FILE* f = std::fopen("ux0:data/bejeweled3/noquestupd.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }}();
static int g_bj3_quest_pic[8] = {{-2, -2, -2, -2, -2, -2, -2, -2}};
int Bj3QuestPicId(int n) {{ return g_bj3_no_quest_update || n < 0 || n > 7 ? -2 : g_bj3_quest_pic[n]; }}
void Bj3QuestPicIdKeep(int n, int id) {{ if (n >= 0 && n <= 7) g_bj3_quest_pic[n] = id; }}
bool Bj3QuestButtonsWait(PPCContext& ctx, uint8_t* base, uint32_t screen) {{
  if (g_bj3_no_quest_update) return false;
  struct Key {{ uint32_t screen, page, w1456, b1964, w360, at[2], solved; double rise, fade; }};
  static Key was{{}};
  static uint32_t waited = 0;
  Key now{{}};
  now.screen = screen;
  now.page = BgLoad32(base, screen + 316), now.w1456 = BgLoad32(base, screen + 1456), now.b1964 = *::rex::memory::GuestPtr(base, screen + 1964), now.w360 = BgLoad32(base, screen + 360);
  const uint32_t app = BgLoad32(base, 0x82FB23DC);
  const uint32_t profile = app ? BgLoad32(base, app + 2428) : 0;
  if (profile) {{  // the solved bytes of this page's eight quests (+212)
    const uint32_t at = profile + 212 + 8 * (now.page & 7);
    now.solved = BgLoad32(base, at) * 31 + BgLoad32(base, at + 4);
  }}
  now.at[0] = BgLoad32(base, screen + 304), now.at[1] = BgLoad32(base, screen + 308);
  const PPCContext saved = ctx;
  ctx.r3.u64 = screen + 1712;
  sub_82420BD8(ctx, base);
  now.rise = ctx.f1.f64;
  ctx.r3.u64 = screen + 1088;
  sub_82420BD8(ctx, base);
  now.fade = ctx.f1.f64;
  ctx = saved;
  const bool jump = now.screen != was.screen || now.page != was.page || now.w1456 != was.w1456 || now.b1964 != was.b1964 || now.w360 != was.w360 || now.solved != was.solved;
  const bool moving = now.at[0] != was.at[0] || now.at[1] != was.at[1] || now.rise != was.rise || now.fade != was.fade;
  static uint64_t frame = 0;
  const uint64_t drawn = g_bejeweled3_game_frames.load(std::memory_order_relaxed);
  const bool same_frame = frame == drawn;  // moving: once for each picture
  ++waited;
  if (!jump && (moving ? same_frame : waited < 5u)) return true;
  frame = drawn;
  was = now;
  waited = 0;
  return false;
}}
// quest update end
'''
if '// quest update begin\n' in s:
    i, j = s.index('\n// quest update begin\n'), s.index('// quest update end\n') + len('// quest update end\n')
    n = s[:i] + BLOCK + s[j:]
else:
    n = s.rstrip('\n') + '\n' + BLOCK
if n != s:
    h.write_text(n)
    print('quest_update:', h.name)
