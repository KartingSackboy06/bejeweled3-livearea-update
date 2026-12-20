#!/usr/bin/env python3
"""Going into a quest without long frames (2026-12-20, NATIVE_REWRITE_PLAN.md). Idempotent; re-run after every codegen (restore.sh), after
apply_vita_dialog_cache.py and apply_vita_pictures.py.
1. The animated background. The game loads a level's still with the board and its animation at the background's first update (sub_82A63150 -> 82A62B58,
   0.4 to 0.9 s on the main thread). A quest opens with a pop-up and nothing behind a pop-up is updated, so that long frame came when the player closed it,
   or under QUEST COMPLETED. Now it is loaded once the pop-up stands still, with the game's own "load it now" (sub_82A630D0). Off: nobgearly.txt
2. Avalanche's new gems (sub_829CFAD0): for each gem a list of columns is filled, column c pow(free places in c, 4) times, up to 32768 entries, one push and one pow() for
   each entry, and the whole board is tried again until it has a move: 3 s for the first board of Avalanche II. The same list is now written in one go;
   the random numbers and what is picked with them are the game's. Off: nofillfast.txt"""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_quest_start.py'


def source(name):
    hits = [p for p in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if f'DEFINE_REX_FUNC({name})' in p.read_text()]
    if len(hits) != 1:
        sys.exit(f'quest_start: {name} found in {len(hits)} files')
    return hits[0]


def put(name, anchor, new, decl):
    p = source(name)
    s = p.read_text()
    if decl in s:
        return
    head = f'DEFINE_REX_FUNC({name})'
    i = s.index(head)
    end = s.find('DEFINE_REX_FUNC(', i + 10)
    body = s[i:end if end > 0 else len(s)]
    if body.count(anchor) != 1:
        sys.exit(f'quest_start: anchor found {body.count(anchor)} times in {name}')
    body = body.replace(anchor, new)
    s = s[:i] + decl + f'  // {MARK}\n' + body + s[i + len(s[i:end if end > 0 else len(s)]):]
    p.write_text(s)
    print('quest_start:', name, 'in', p.name)


a = '\tREX_STORE_D_U32(r28.u32, 260, ctx.r11.u32);\n'
put('sub_82A618D8', a, a + f'\tBj3BackgroundWaits(r28.u32);  // {MARK}\n', 'void Bj3BackgroundWaits(uint32_t bg);')
a = 'loc_829D0068:\n'
put('sub_829CFAD0', a, f'\tif (Bj3FillColumns(ctx, base, r31.u32, r30.u32, r26.s32, f31.f64, f30.f64)) {{ r25.u64 = REX_LOAD_D_U32(r31.u32, 128); goto loc_829D0118; }}  // {MARK}\n' + a,
    'bool Bj3FillColumns(PPCContext& ctx, uint8_t* base, uint32_t frame, uint32_t columns, int32_t n, double power, double zero);')

BLOCK = r'''// quest start begin
// apply_vita_quest_start.py
extern "C" REX_FUNC(sub_82A630D0);  // Background: its animation, loaded now if it is not yet (r4 = 1)
static struct { uint32_t bg = 0, manager = 0; } g_bg_waits;
void Bj3BackgroundWaits(uint32_t bg) { g_bg_waits = {bg, 0}; }  // its still is there (+260 = 1), its animation not yet
// the frames after a quest is won, half a second each: "[won] 30/17 28/40 ..." = pictures / the longest of them in ms
static std::chrono::steady_clock::time_point g_won_at;
static bool g_won = false;
void Bj3QuestWon(bool won) {
  if (won && !g_won) g_won_at = std::chrono::steady_clock::now();
  g_won = won;
}
static void Bj3WonFrame() {
  static std::chrono::steady_clock::time_point last;
  static int n[20] = {}, worst[20] = {};
  static bool on = false;
  const auto now = std::chrono::steady_clock::now();
  const int ms = int(std::chrono::duration_cast<std::chrono::milliseconds>(now - last).count());
  last = now;
  if (g_won_at.time_since_epoch().count() == 0) return;
  const int64_t at = std::chrono::duration_cast<std::chrono::milliseconds>(now - g_won_at).count() / 500;
  if (at < 20) { on = true; ++n[at]; worst[at] = std::max(worst[at], ms); return; }
  if (!on) return;
  char line[200];
  int k = 0;
  for (int i = 0; i < 20; ++i) k += std::snprintf(line + k, sizeof line - k, " %d/%d", n[i], worst[i]), n[i] = worst[i] = 0;
  REXLOG_INFO("[won]{}", line);
  on = false;
}
// before a frame: a pop-up stands still over a board whose animation is still to be loaded
static void Bj3BackgroundEarly(PPCContext& ctx, uint8_t* base) {
  Bj3WonFrame();
  const uint32_t bg = g_bg_waits.bg;
  if (!bg) return;
  static const bool off = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/nobgearly.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
  const uint32_t manager = BgLoad32(base, bg + 16);
  if (off || BgLoad32(base, bg + 260) != 1 || (g_bg_waits.manager && manager != g_bg_waits.manager)) { g_bg_waits.bg = 0; return; }
  if (!manager) return;
  g_bg_waits.manager = manager;
  // Its update would have loaded it: so something holds the updates back, a pop-up (a quest's first one has no picture behind it: g_dialog does not know it).
  // Loaded once no widget has moved for 250 ms.
  static std::chrono::steady_clock::time_point since, still;
  static uint32_t pending = 0, places = 0;
  const auto now = std::chrono::steady_clock::now();
  if (pending != bg) { pending = bg; since = still = now; }
  uint32_t scene = 2166136261u;
  DialogScene(base, manager, 0xFFFFFFFFu, 2, &scene);
  if (scene != places) { places = scene; still = now; }
  static uint32_t told = 0;
  if (told != bg && now - since > std::chrono::milliseconds(1500)) {
    told = bg;
    REXLOG_INFO("[background] {:08X} waits 1.5 s: still {} ms, on {} has {} shown {} parent {:08X}", bg, std::chrono::duration_cast<std::chrono::milliseconds>(now - still).count(),
                *::rex::memory::GuestPtr(base, 0x82B1A578u), *::rex::memory::GuestPtr(base, bg + 229), *::rex::memory::GuestPtr(base, bg + 80), BgLoad32(base, bg + 20));
  }
  if (now - since < std::chrono::milliseconds(600) || now - still < std::chrono::milliseconds(250)) return;
  // what sub_82A63150 asks for: animations allowed, this background has one, it is shown
  // (+229 is taken back by the board's update, 82A20698, as long as a pop-up is open: app +904)
  if (!*::rex::memory::GuestPtr(base, 0x82B1A578u) || (!*::rex::memory::GuestPtr(base, bg + 229) && !BgLoad32(base, BgLoad32(base, 0x82FB23DCu) + 904)) || !*::rex::memory::GuestPtr(base, bg + 80)) return;
  g_bg_waits.bg = 0, pending = 0;
  const PPCContext saved = ctx;
  const uint32_t sp = ctx.r1.u32, frame = sp - 256;
  BgStore32(base, frame, sp);
  ctx.r1.u32 = frame;
  ctx.r3.u64 = bg, ctx.r4.u64 = 1;
  sub_82A630D0(ctx, base);
  ctx = saved;
  REXLOG_INFO("[background] animation loaded behind the pop-up in {} ms", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - now).count());
}
// 829CFAD0, the loop at 829D0068: for each of the n columns still in the list, its number pow(free[column], 4) times. frame: the game's, +128 the vector
// {first, last, end}, +416 the free places of the eight columns. The game compares floats: "while (k < pow)" after the first one, none if pow is not above 0
bool Bj3FillColumns(PPCContext& ctx, uint8_t* base, uint32_t frame, uint32_t columns, int32_t n, double power, double zero) {
  static const bool off = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/nofillfast.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
  if (off || n < 1 || n > 8 || power != 4.0 || zero != 0.0 || BgLoad32(base, frame + 128)) return false;
  uint32_t times[8], total = 0;
  for (int32_t i = 0; i < n; ++i) {
    const uint32_t c = BgLoad32(base, columns + 4 * i);
    const int32_t room = c < 8 ? int32_t(BgLoad32(base, frame + 416 + 4 * c)) : -1;
    if (room < 0 || room > 8) return false;
    total += times[i] = uint32_t(room * room * room * room);
  }
  if (!total) return true;  // an empty vector, as after the game's loop
  const PPCContext saved = ctx;
  const uint32_t sp = ctx.r1.u32, own = sp - 256;
  BgStore32(base, own, sp);
  ctx.r1.u32 = own;
  const uint32_t first = FxCall(ctx, base, sub_82316958, 4 * total);
  ctx = saved;
  if (!first) return false;
  uint32_t at = first;
  for (int32_t i = 0; i < n; ++i) {
    const uint32_t c = BgLoad32(base, columns + 4 * i);
    for (uint32_t k = 0; k < times[i]; ++k, at += 4) BgStore32(base, at, c);
  }
  BgStore32(base, frame + 128, first), BgStore32(base, frame + 132, at), BgStore32(base, frame + 136, at);
  return true;
}
// quest start end
'''
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if '// quest start begin\n' in s:
    i, j = s.index('// quest start begin\n'), s.index('// quest start end\n') + len('// quest start end\n')
    new = s[:i] + BLOCK + s[j:]
else:
    a = '  Bj3LayersAhead(ctx, base);\n}\n// pictures end\n'
    if s.count(a) != 1:
        sys.exit('quest_start: Bj3FrameStart')
    s = s.replace(a, f'  Bj3BackgroundEarly(ctx, base);  // {MARK}\n' + a)
    d = 'void Bj3LayersAhead(PPCContext& ctx, uint8_t* base);\n// WidgetManager::DrawScreen'
    if s.count(d) != 1:
        sys.exit('quest_start: declaration')
    s = s.replace(d, f'static void Bj3BackgroundEarly(PPCContext& ctx, uint8_t* base);  // {MARK}\n' + d)
    new = s.rstrip('\n') + '\n\n' + BLOCK
if new != g.read_text():
    g.write_text(new)
    print('quest_start:', g.name)
