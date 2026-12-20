#!/usr/bin/env python3
"""Draw census (c19d, diagnostics): which game code issues the D3D DrawPrimitiveUP calls (sub_8255EB80, reached
only through a vtable, so the static call graph has no callers). At entry the return address (ctx.lr) names the
caller; calls are counted per (caller, primitive type, primitive count) and the top 12 logged every 300 drawn frames
as '[draws] callers ...'. Motivation: c19c hw31 Lightning frames had 270 draws of 18 vertices each (6 triangles,
additive, one 32x32 texture), in runs of 70-120 with identical state; the render thread's ~0.25 ms per draw made the
main thread wait 42% of the time (hw32 profile). Cost: one hash-map update per draw. cvar bejeweled3_draw_census.
Idempotent."""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_draw_census.py'
p = root / 'src/cpu/bejeweled3_hot_prelude.h'
s = p.read_text()
if MARK not in s:
    s += f'\n// {MARK}\nvoid Bj3DrawCensus(uint32_t caller, uint32_t type, uint32_t count);\nvoid Bj3FlushCensus(uint32_t caller, uint32_t verts);\nvoid Bj3TexPairCensus(uint8_t* base, uint32_t caller, uint32_t bound, uint32_t wanted);\nvoid Bj3Slot18Census(uint32_t caller, uint32_t image);\nbool Bj3ImageDrawCensus(uint32_t caller, uint32_t image);\n'
    p.write_text(s); print('draw_census: prelude')
h = root / 'generated/hot/n_8255EB80.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1: sys.exit('draw_census: Native() not found once')
    s = s.replace(a, a + f'  Bj3DrawCensus(uint32_t(ctx.lr), ctx.r4.u32, ctx.r5.u32);  // {MARK}\n')
    h.write_text(s); print('draw_census: n_8255EB80')
# The batch flush sub_8255F470 (draws batch+84, +88 vertices; recompiled code, called directly by the hot natives):
# who flushes a non-empty batch.
import glob
for f in sorted(glob.glob(str(root / 'generated/default/bejeweled3_recomp.*.cpp'))):
    t = pathlib.Path(f).read_text()
    a = 'DEFINE_REX_FUNC(sub_8255F470) {\n\tREX_FUNC_PROLOGUE();\n'
    if a in t and MARK not in t:
        t = t.replace(a, a + f'\tBj3FlushCensus(uint32_t(ctx.lr), REX_LOAD_D_U32(ctx.r3.u32, 88));  // {MARK}\n')
        t = t.replace('DEFINE_REX_FUNC(sub_8255F470) {', f'void Bj3FlushCensus(uint32_t caller, uint32_t verts);  // {MARK}\nDEFINE_REX_FUNC(sub_8255F470) {{', 1)
        pathlib.Path(f).write_text(t); print('draw_census:', pathlib.Path(f).name)
# The texture test in image slot 18 (sub_82566510): bound texture (GetTexture(0) = sub_82532640) vs the wanted one
# (r28); a difference flushes the batch. Census of (caller of slot 18, bound, wanted).
h = root / 'generated/hot/n_82566510.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    b = '\tctx.lr = 0x8256657C;\n'
    if s.count(a) != 1 or s.count(b) != 1: sys.exit('draw_census: n_82566510 anchors')
    s = s.replace(a, a + f'  const uint32_t bj3_entry_lr = uint32_t(ctx.lr);  // {MARK}\n')
    i = s.index(b); j = s.index('\n', s.index('\n', i) + 1) + 1  # after the GetTexture call line
    s = s[:j] + f'\tBj3TexPairCensus(base, bj3_entry_lr, l_r3.u32, r28.u32);  // {MARK}\n' + s[j:]
    h.write_text(s); print('draw_census: n_82566510')
# Image slot 18 itself (sub_82566EA8, reached through the image vtables 0x82070D68 / 0x820711D8): who calls it.
h = root / 'generated/hot/n_82566EA8.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1: sys.exit('draw_census: n_82566EA8 Native() not found once')
    s = s.replace(a, a + f'  Bj3Slot18Census(uint32_t(ctx.lr), ctx.r4.u32);  // {MARK}\n')
    h.write_text(s); print('draw_census: n_82566EA8')
# The image draw sub_8240C508 itself (callers + image): the slot-18 draws come from inside it.
h = root / 'generated/hot/n_8240C508.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1: sys.exit('draw_census: n_8240C508 Native() not found once')
    s = s.replace(a, a + f'  if (Bj3ImageDrawCensus(uint32_t(ctx.lr), ctx.r4.u32)) return;  // {MARK}\n')
    h.write_text(s); print('draw_census: n_8240C508')
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s += r'''
// bejeweled3-vita (apply_vita_draw_census.py): DrawPrimitiveUP callers.
REXCVAR_DEFINE_BOOL(bejeweled3_draw_census, false, "Bejeweled3", "Log which game code issues the DrawPrimitiveUP calls");
namespace {
std::unordered_map<uint64_t, uint32_t> g_draw_census;
uint32_t g_draw_census_frames = 0;
}  // namespace
void Bj3DrawCensus(uint32_t caller, uint32_t type, uint32_t count) {
  if (!REXCVAR_GET(bejeweled3_draw_census)) return;
  ++g_draw_census[uint64_t(caller) << 32 | (type & 0xFF) << 24 | (count & 0xFFFFFF)];
}
namespace {
std::unordered_map<uint32_t, uint64_t> g_flush_census;  // caller -> flushes of a non-empty batch << 32 | vertices
}  // namespace
void Bj3FlushCensus(uint32_t caller, uint32_t verts) {
  if (!verts || !REXCVAR_GET(bejeweled3_draw_census)) return;
  g_flush_census[caller] += (uint64_t(1) << 32) + verts;
}
namespace {
struct TexPair { uint32_t caller, bound, wanted; bool operator==(const TexPair& o) const { return caller == o.caller && bound == o.bound && wanted == o.wanted; } };
struct TexPairHash { size_t operator()(const TexPair& p) const { return p.caller * 31u ^ p.bound * 17u ^ p.wanted; } };
std::unordered_map<TexPair, uint32_t, TexPairHash> g_tex_census;
uint8_t* g_tex_base = nullptr;
}  // namespace
void Bj3TexPairCensus(uint8_t* base, uint32_t caller, uint32_t bound, uint32_t wanted) {
  if (bound == wanted || !REXCVAR_GET(bejeweled3_draw_census)) return;
  g_tex_base = base;
  ++g_tex_census[TexPair{caller, bound, wanted}];
}
namespace {
std::unordered_map<uint64_t, uint32_t> g_slot18;  // caller << 32 | image
}  // namespace
void Bj3Slot18Census(uint32_t caller, uint32_t image) {
  if (REXCVAR_GET(bejeweled3_draw_census)) ++g_slot18[uint64_t(caller) << 32 | image];
}
namespace {
std::unordered_map<uint64_t, uint32_t> g_imgdraw;  // caller << 32 | image (main thread only)
}  // namespace
REXCVAR_DEFINE_STRING(bejeweled3_diag_skip_image_caller, "", "Bejeweled3",
                      "Diagnostics: skip image draws (sub_8240C508) whose return address is this hex value (see what vanishes)");
bool Bj3ImageDrawCensus(uint32_t caller, uint32_t image) {
  if (REXCVAR_GET(bejeweled3_draw_census)) ++g_imgdraw[uint64_t(caller) << 32 | image];
  static std::string last;
  static uint32_t skip = 0;
  const std::string& want = REXCVAR_GET(bejeweled3_diag_skip_image_caller);
  if (want != last) { last = want; skip = want.empty() ? 0 : uint32_t(std::strtoul(want.c_str(), nullptr, 16)); }
  return skip && caller == skip;
}
void Bejeweled3DrawCensusFrame() {
  if (!REXCVAR_GET(bejeweled3_draw_census) || ++g_draw_census_frames % 300) return;
  std::vector<std::pair<uint32_t, uint64_t>> v;
  uint64_t total = 0;
  for (auto& [k, n] : g_draw_census) { v.emplace_back(n, k); total += n; }
  std::sort(v.rbegin(), v.rend());
  std::string t;
  for (size_t i = 0; i < v.size() && i < 12; ++i)
    t += fmt::format(" {:08X} type {} x{}: {:.1f}/frame;", uint32_t(v[i].second >> 32), uint32_t(v[i].second >> 24 & 0xFF),
                     uint32_t(v[i].second & 0xFFFFFF), v[i].first / 300.0);
  REXLOG_INFO("[draws] callers over 300 frames ({:.1f} DrawPrimitiveUP per frame):{}", total / 300.0, t);
  g_draw_census.clear();
  std::vector<std::pair<uint64_t, uint32_t>> f;
  for (auto& [k, n] : g_flush_census) f.emplace_back(n, k);
  std::sort(f.rbegin(), f.rend());
  std::string u;
  for (size_t i = 0; i < f.size() && i < 10; ++i)
    u += fmt::format(" {:08X}: {:.1f}/frame ({:.1f} vertices each);", f[i].second, (f[i].first >> 32) / 300.0,
                     double(f[i].first & 0xFFFFFFFFu) / double(std::max<uint64_t>(1, f[i].first >> 32)));
  REXLOG_INFO("[draws] batch flushes by caller:{}", u);
  std::vector<std::pair<uint32_t, TexPair>> tp;
  for (auto& [k, n] : g_tex_census) tp.emplace_back(n, k);
  std::sort(tp.begin(), tp.end(), [](auto& a, auto& b) { return a.first > b.first; });
  for (size_t i = 0; i < tp.size() && i < 6 && g_tex_base; ++i) {
    std::string w;
    for (uint32_t t : {tp[i].second.bound, tp[i].second.wanted}) {
      w += fmt::format(" {:08X}[", t);
      for (uint32_t o = 0x1C; t && o < 0x34; o += 4) {
        uint32_t v; std::memcpy(&v, ::rex::memory::GuestPtr(g_tex_base, t + o), 4); w += fmt::format(" {:08X}", __builtin_bswap32(v));
      }
      w += " ]";
    }
    REXLOG_INFO("[draws] slot-18 texture switch from {:08X}: {:.1f}/frame:{}", tp[i].second.caller, tp[i].first / 300.0, w);
  }
  g_tex_census.clear();
  std::vector<std::pair<uint32_t, uint64_t>> sv;
  for (auto& [k, n] : g_slot18) sv.emplace_back(n, k);
  std::sort(sv.rbegin(), sv.rend());
  std::string q;
  for (size_t i = 0; i < sv.size() && i < 10; ++i)
    q += fmt::format(" {:08X} image {:08X}: {:.1f}/frame;", uint32_t(sv[i].second >> 32), uint32_t(sv[i].second), sv[i].first / 300.0);
  REXLOG_INFO("[draws] image slot 18 callers:{}", q);
  g_slot18.clear();
  std::vector<std::pair<uint32_t, uint64_t>> iv;
  for (auto& [k, n] : g_imgdraw) iv.emplace_back(n, k);
  std::sort(iv.rbegin(), iv.rend());
  std::string w;
  for (size_t i = 0; i < iv.size() && i < 12; ++i)
    w += fmt::format(" {:08X} image {:08X}: {:.1f}/frame;", uint32_t(iv[i].second >> 32), uint32_t(iv[i].second), iv[i].first / 300.0);
  REXLOG_INFO("[draws] image draw (8240C508) callers:{}", w);
  g_imgdraw.clear();
  g_flush_census.clear();
}
'''
    if '#include <unordered_map>' not in s: s = s.replace('#include <vector>\n', '#include <vector>\n#include <unordered_map>\n', 1)
    a = 'Bejeweled3FxBakeFrame(ctx, base);'
    if s.count(a) != 1: sys.exit('draw_census: frame hook anchor not found once')
    s = s.replace(a, a + ' Bejeweled3DrawCensusFrame();')
    s = s.replace('#include <rex/chrono/clock.h>\n', '#include <rex/chrono/clock.h>\nvoid Bejeweled3DrawCensusFrame();  // apply_vita_draw_census.py\n', 1)
    g.write_text(s); print('draw_census: frame_hooks')
