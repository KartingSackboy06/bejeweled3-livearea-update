#!/usr/bin/env python3
"""Effects (2026-12-18, NATIVE_REWRITE_PLAN.md, level entry):
1) native parameter lookup by name, sub_8256A718 (effect_native_block.h);
2) compiled effects are kept on the console. sub_82582D20(source r3, size r4, out r5) compiles an effect's source with the
   game's own HLSL compiler at every load, seconds on the Vita at level entry. The compiled effect is saved to
   ux0:data/bejeweled3/cache/fx_<hash of the source>.bin and given straight to D3DXCreateEffect (sub_825FC758) next time.
   Made and kept on the user's console only, never in a package or a repo.
   Off: nofxc.txt. Check: fxccheck.txt compiles anyway and compares with the file. Vita only.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_effect_native.py'
here = pathlib.Path(__file__).parent

# 1) the lookup
dst = root / 'generated/hot/bj3_effect_native.h'
if not dst.exists() or dst.read_text() != (here / 'effect_native_block.h').read_text():
    shutil.copyfile(here / 'effect_native_block.h', dst)
h = root / 'generated/hot/n_8256A718.h'
s = h.read_text()
if MARK not in s:
    i = s.index('inline void Native(PPCContext& ctx, uint8_t* base) {\n')
    a = '\tREX_FUNC_PROLOGUE();\n'
    j = s.index(a, i) + len(a)
    s = s[:j] + f'\tif (::bejeweled3::effect::HookFind(ctx, base)) return;  // {MARK}\n' + s[j:]
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_effect_native.h"  // {MARK}\n', 1)
    h.write_text(s)
    print('effect_native:', h.name)

# 2) the compiled effects
for p in sorted((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')):
    s = p.read_text()
    if 'DEFINE_REX_FUNC(sub_82582D20) {' not in s:
        continue
    if MARK in s:
        break
    i = s.index('DEFINE_REX_FUNC(sub_82582D20) {')
    e = s.index('\n}\n', i)
    f = s[i:e]

    def sub(old, new):
        global f
        if f.count(old) != 1:
            sys.exit(f'effect_native: anchor found {f.count(old)} times: {old[:70]!r}')
        f = f.replace(old, new)

    sub('\t// addi r9,r31,168\n\tctx.r9.s64 = r31.s64 + 168;\n',
        f'\t// {MARK}: a compiled copy of this source?\n'
        '\tuint32_t fxc_ptr = 0;\n\tuint64_t fxc_key = 0;\n'
        '\tconst uint32_t fxc_size = ::Bj3FxcFind(REX_RAW_ADDR(r30.u32), r29.u32, &fxc_key);\n'
        '\tif (fxc_size) {\n\t\tctx.r3.u64 = fxc_size;\n\t\tctx.lr = 0x82582D78;\n\t\tsub_82316958(ctx, base);\n'
        '\t\tfxc_ptr = ctx.r3.u32;\n\t\tif (fxc_ptr) {\n\t\t\t::Bj3FxcTake(REX_RAW_ADDR(fxc_ptr));\n'
        '\t\t\tgoto loc_82582DA0;\n\t\t}\n\t}\n'
        '\t// addi r9,r31,168\n\tctx.r9.s64 = r31.s64 + 168;\n')
    sub('loc_82582DA0:\n\t// li r21,0\n\tr21.s64 = 0;\n',
        'loc_82582DA0:\n\t// li r21,0\n\tr21.s64 = 0;\n'
        '\tif (fxc_ptr) {  // no compiler, result buffer or error buffer to use or release\n'
        '\t\tREX_STORE_D_U32(r31.u32, 96, 0);\n\t\tREX_STORE_D_U32(r31.u32, 100, 0);\n'
        '\t\tREX_STORE_D_U32(r31.u32, 104, 0);\n\t\tgoto loc_82582E08;\n\t}\n')
    sub('\t// mr r10,r3\n\tctx.r10.u64 = ctx.r3.u64;\n\t// mr r3,r11\n\tctx.r3.u64 = ctx.r11.u64;\n\t// lwz r9,0(r11)\n',
        '\t// mr r10,r3\n\tctx.r10.u64 = ctx.r3.u64;\n'
        '\tif (fxc_ptr) {\n\t\tr30.u64 = REX_LOAD_D_U32(ctx.r10.u32, 140);\n\t\tr29.u64 = fxc_size;\n'
        '\t\tctx.r3.u64 = fxc_ptr;\n\t\tgoto fxc_have;\n\t}\n'
        '\t// mr r3,r11\n\tctx.r3.u64 = ctx.r11.u64;\n\t// lwz r9,0(r11)\n')
    sub('\t// mr r4,r3\n\tctx.r4.u64 = ctx.r3.u64;\n\t// addi r11,r31,168\n',
        '\t::Bj3FxcSave(fxc_key, REX_RAW_ADDR(ctx.r3.u32), r29.u32);\n'
        'fxc_have:\n\t// mr r4,r3\n\tctx.r4.u64 = ctx.r3.u64;\n\t// addi r11,r31,168\n')
    sub('loc_8258336C:\n',
        'loc_8258336C:\n\tif (fxc_ptr) {\n\t\tctx.r3.u64 = fxc_ptr;\n\t\tctx.lr = 0x8258336C;\n\t\tsub_825DD3B8(ctx, base);\n\t}\n'
        '\t::Bj3FxcDone();\n')
    s = (s[:i] + f'// {MARK} (bejeweled3_frame_hooks.cpp)\n'
         'uint32_t Bj3FxcFind(const uint8_t* source, uint32_t size, uint64_t* key);\n'
         'void Bj3FxcTake(uint8_t* to);\nvoid Bj3FxcSave(uint64_t key, const uint8_t* data, uint32_t size);\n'
         'void Bj3FxcDone();\nREX_EXTERN(sub_82316958);\nREX_EXTERN(sub_825DD3B8);\n' + f + s[e:])
    p.write_text(s)
    print('effect_native:', p.name)
    break
else:
    sys.exit('effect_native: sub_82582D20 not found')

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s += '''
// ''' + MARK + ''': check mode report (namecheck.txt) and the compiled effects kept on the console
void Bj3NameCheckReport(uint64_t calls, uint64_t bad, uint32_t want, uint32_t got) {
  if (want || got)
    REXLOG_INFO("[namecheck] MISMATCH #{} at call {}: want {:08X} got {:08X}", bad, calls, want, got);
  else
    REXLOG_INFO("[namecheck] {} lookups checked, {} mismatches", calls, bad);
}
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>
namespace {
thread_local std::vector<uint8_t> t_fxc;
thread_local std::chrono::steady_clock::time_point t_fxc_start;
thread_local bool t_fxc_hit = false;
constexpr uint32_t kFxcMagic = 0x31435846;  // "FXC1"
struct FxcHeader { uint32_t magic, size; uint64_t key, sum; };
uint64_t FxcHash(const uint8_t* p, uint32_t n, uint64_t h) {
  for (uint32_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ull;
  return h;
}
constexpr uint64_t kFxcSeed = 14695981039346656037ull;
std::string FxcPath(uint64_t key) { return fmt::format("ux0:data/bejeweled3/cache/fx_{:016x}.bin", key); }
bool FxcExists(const char* path) {
  FILE* f = std::fopen(path, "rb");
  if (f) std::fclose(f);
  return f != nullptr;
}
bool FxcRead(uint64_t key, std::vector<uint8_t>& out) {
  FILE* f = std::fopen(FxcPath(key).c_str(), "rb");
  if (!f) return false;
  FxcHeader h{};
  bool ok = std::fread(&h, sizeof h, 1, f) == 1 && h.magic == kFxcMagic && h.key == key && h.size && h.size <= (4u << 20);
  if (ok) {
    out.resize(h.size);
    ok = std::fread(out.data(), 1, h.size, f) == h.size && FxcHash(out.data(), h.size, kFxcSeed) == h.sum;
  }
  std::fclose(f);
  return ok;
}
double FxcMs() {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_fxc_start).count();
}
}  // namespace
// The size of the compiled copy of this source, 0 = compile it.
uint32_t Bj3FxcFind(const uint8_t* source, uint32_t size, uint64_t* key) {
  t_fxc_start = std::chrono::steady_clock::now();
  t_fxc_hit = false;
  *key = 0;
#if defined(__vita__)
  static const bool off = FxcExists("ux0:data/bejeweled3/nofxc.txt"), check = FxcExists("ux0:data/bejeweled3/fxccheck.txt");
  if (off) return 0;
  *key = FxcHash(source, size, kFxcSeed ^ size);
  if (check || !FxcRead(*key, t_fxc)) return 0;
  t_fxc_hit = true;
  return uint32_t(t_fxc.size());
#else
  (void)source; (void)size;
  return 0;
#endif
}
void Bj3FxcTake(uint8_t* to) {
  std::memcpy(to, t_fxc.data(), t_fxc.size());
  std::vector<uint8_t>().swap(t_fxc);
}
// After a compile: keep it (or, with a copy already there, compare: check mode).
void Bj3FxcSave(uint64_t key, const uint8_t* data, uint32_t size) {
  const double ms = FxcMs();
  if (!key) {
    REXLOG_INFO("[fxc] compiled in {:.0f} ms ({} bytes), not kept", ms, size);
    return;
  }
  std::vector<uint8_t> have;
  if (FxcRead(key, have)) {
    const bool same = have.size() == size && std::memcmp(have.data(), data, size) == 0;
    REXLOG_INFO("[fxc] check {:016x}: compiled in {:.0f} ms, {} bytes, {}", key, ms, size, same ? "same as the file" : "DIFFERENT from the file");
    return;
  }
  FxcHeader h{kFxcMagic, size, key, FxcHash(data, size, kFxcSeed)};
  const std::string path = FxcPath(key), tmp = path + ".tmp";
  bool ok = false;
  if (FILE* f = std::fopen(tmp.c_str(), "wb")) {
    ok = std::fwrite(&h, sizeof h, 1, f) == 1 && std::fwrite(data, 1, size, f) == size;
    ok = std::fclose(f) == 0 && ok;
  }
  if (ok) {
    std::remove(path.c_str());
    ok = std::rename(tmp.c_str(), path.c_str()) == 0;
  }
  REXLOG_INFO("[fxc] {:016x}: compiled in {:.0f} ms, {} bytes, {}", key, ms, size, ok ? "kept" : "could NOT be kept");
}
void Bj3FxcDone() { REXLOG_INFO("[fxc] effect ready in {:.0f} ms{}", FxcMs(), t_fxc_hit ? " from the kept copy" : ""); }
'''
    g.write_text(s)
    print('effect_native: frame_hooks')
