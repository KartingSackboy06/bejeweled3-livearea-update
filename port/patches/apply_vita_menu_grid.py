#!/usr/bin/env python3
"""Menu grid hoist (C17, 2026-12-18). sub_829FEE20 (the menu's Draw, 15.9 % self of the main thread on the Vita menu)
fills a 10 x 30 vertex grid every frame (loc_829FF6F8 / loc_829FF704). Per cell the generated code redoes work whose
result is the same for every cell: up to 10 software divides (divw: the Cortex-A9 has no divide instruction) of the
screen size, a CurvedVal evaluation (sub_82420BD8 on r16, a full register sync each way), five screen getters
(sub_8244D5E8) and int->float conversions through the guest stack. Only six loads change per cell:
[r28-244] (row), [r27-40], [r27+0], [r27+40] (column), [r28-120], [r28+4] (row).

This patch computes the per-cell-invariant values once per call (the first cell takes the full original path) and
caches what the rest of the cell reads from it: f25, f26, f27, f30, f31. Later cells compute f29 = [r28-244]*[r27-40]
and f28 = [r28-244]*[r27+0] (same operations, same rounding) and jump to the vertex half of the original code. The
vertex output is bit-identical; registers and guest stack temps left behind are the same as after the original loop
(the invariant ones were written with the same values by the first cell).

Why it is safe: nothing in the cell writes guest memory outside the frame (r31 stack temps, the vertex array at
r31+2848, the colour at r31+160); the getter is a pure load; CurvedVal (sub_82420BD8 tree, 154 functions statically,
no MTRand) only caches its result in the object (+64), the same value on every call within the frame.

Check mode: if ux0:data/bejeweled3/gridcheck.txt exists, every cell takes the full original path and the five values
are compared with the first cell's; mismatches are logged ('[grid] mismatch ...'), a summary every 600 calls.
"""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.') / 'app'
MARK = 'apply_vita_menu_grid.py'

h = root / 'generated/hot/n_829FEE20.h'
s = h.read_text()
if MARK not in s:
    def once(a, b):
        global s
        if s.count(a) != 1: sys.exit(f'menu_grid: anchor found {s.count(a)} times: {a[:70]!r}')
        s = s.replace(a, b)
    once('#pragma once\n', '#pragma once\nnamespace bejeweled3::menugrid { bool CheckMode(); void Report(uint32_t calls, uint32_t bad, int which); }  // ' + MARK + '\n')
    # locals at the top of Native (before any label: no goto crosses their initialisation)
    once('''	PPCRegister fb13{};
	uint32_t ea{};
	REX_DEAD_DEF(r12, l_r12.u64 = ctx.lr);
	ctx.lr = 0x829FEE28;''', '''	PPCRegister fb13{};
	uint32_t ea{};
	bool bj3g_inv = false;  // ''' + MARK + ''': the per-cell-invariant values below are known
	const bool bj3g_check = ::bejeweled3::menugrid::CheckMode();
	uint64_t bj3g_f25 = 0, bj3g_f26 = 0, bj3g_f27 = 0, bj3g_f30 = 0, bj3g_f31 = 0;
	REX_DEAD_DEF(r12, l_r12.u64 = ctx.lr);
	ctx.lr = 0x829FEE28;''')
    once('''loc_829FF704:
	BEJEWELED3_LOOP_BARRIER();
	REX_LOOP_BARRIER();
	l_r11.u64 = REX_LOAD_D_U32(r18.u32, 9180);
''', '''loc_829FF704:
	BEJEWELED3_LOOP_BARRIER();
	REX_LOOP_BARRIER();
	if (bj3g_inv && !bj3g_check) [[likely]] {  // ''' + MARK + '''
		REX_FLUSH_KNOWN_OFF();
		l_f0.f64 = double(REX_LOAD_D_F32(r28.u32, -244));
		l_f13.f64 = double(REX_LOAD_D_F32(r27.u32, -40));
		f29.f64 = REX_FMULS(l_f0.f64, l_f13.f64);
		l_f4.f64 = double(REX_LOAD_D_F32(r27.u32, 0));
		f28.f64 = REX_FMULS(l_f0.f64, l_f4.f64);
		f25.u64 = bj3g_f25; f26.u64 = bj3g_f26; f27.u64 = bj3g_f27; f30.u64 = bj3g_f30; f31.u64 = bj3g_f31;
		l_f0.f64 = double(REX_LOAD_D_F32(r30.u32, 0));
		goto bj3g_vertex;
	}
	l_r11.u64 = REX_LOAD_D_U32(r18.u32, 9180);
''')
    once('''	f30.f64 = REX_FMULS(l_f11.f64, l_f13.f64);
	l_f13.f64 = double(REX_LOAD_D_F32(r27.u32, 40));
''', '''	f30.f64 = REX_FMULS(l_f11.f64, l_f13.f64);
	if (!bj3g_inv) {  // ''' + MARK + '''
		bj3g_f25 = f25.u64; bj3g_f26 = f26.u64; bj3g_f27 = f27.u64; bj3g_f30 = f30.u64; bj3g_f31 = f31.u64;
		bj3g_inv = true;
	} else if (bj3g_check) {
		static uint32_t s_calls = 0, s_bad = 0;
		++s_calls;
		int which = bj3g_f25 != f25.u64 ? 25 : bj3g_f26 != f26.u64 ? 26 : bj3g_f27 != f27.u64 ? 27 : bj3g_f30 != f30.u64 ? 30 : bj3g_f31 != f31.u64 ? 31 : 0;
		if (which) ++s_bad;
		if (which || s_calls % (600 * 299) == 0) ::bejeweled3::menugrid::Report(s_calls, s_bad, which);
	}
bj3g_vertex:
	l_f13.f64 = double(REX_LOAD_D_F32(r27.u32, 40));
''')
    h.write_text(s); print('menu_grid: n_829FEE20.h')

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s += r'''
// bejeweled3-vita (apply_vita_menu_grid.py, C17): check mode of the menu grid hoist (ux0:data/bejeweled3/gridcheck.txt).
namespace bejeweled3::menugrid {
bool CheckMode() {
#if defined(__vita__)
  static const bool on = [] {
    FILE* f = std::fopen("ux0:data/bejeweled3/gridcheck.txt", "rb");
    if (f) std::fclose(f);
    if (f) REXLOG_INFO("[grid] check mode: every cell takes the full path and is compared");
    return f != nullptr;
  }();
  return on;
#else
  return false;
#endif
}
void Report(uint32_t calls, uint32_t bad, int which) {
  static uint32_t logged = 0;
  if (which && ++logged > 40) return;
  REXLOG_INFO("[grid] {} cells checked, {} mismatches{}", calls, bad,
              which ? fmt::format(" (this one: f{})", which) : std::string());
}
}  // namespace bejeweled3::menugrid
'''
    g.write_text(s); print('menu_grid: frame hooks')
