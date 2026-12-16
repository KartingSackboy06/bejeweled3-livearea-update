#!/usr/bin/env python3
"""Vita, step 7 (port/OPTIMIZATIONS.md, Vita build): Renut's renderer on a 32-bit host without a window system.

* backend/native_window.cpp: a PS Vita branch. GXM shows frames with sceDisplaySetFrameBuf (port/vita/plume), so
  there is no window to hand plume (RenderWindow is void*, nullptr); the screen is always 960x544.
* render/pipeline.cpp: the pipeline list stores each shader's 64-bit cache hash in the key's pointer fields, which are
  4 bytes on a 32-bit host (a static_assert said so). There the hashes are written before the key (pointer fields
  zeroed) and read back from there. 64-bit hosts keep the original code, so their list files do not change.
Idempotent: an edit already present is skipped.
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')


def edit(rel, pairs):
    p = root / rel
    s = p.read_text()
    for old, new in pairs:
        if new in s:
            continue
        if s.count(old) != 1:
            sys.exit(f'{rel}: anchor found {s.count(old)} times: {old[:90]!r}')
        s = s.replace(old, new)
    p.write_text(s)
    print('patched', rel)


G = 'app/src/renut_engine/gpu/'
edit(G + 'backend/native_window.cpp', [
    ('#elif defined(__SWITCH__)\n#include <switch.h>\n#else\n',
     '#elif defined(__SWITCH__)\n#include <switch.h>\n#elif defined(__vita__)\n'
     '// bejeweled3-vita: no window system (port/patches/apply_vita_renut32.py)\n#else\n'),
    ('#elif defined(__SWITCH__)\n\n// banjo-nx: the Switch has one window',
     '#elif defined(__vita__)\n\n'
     '// bejeweled3-vita: GXM shows frames with sceDisplaySetFrameBuf (port/vita/plume); plume takes no window.\n'
     'bool GetNativeRenderWindow(plume::RenderWindow &out) {\n  out = nullptr;\n  return true;\n}\n\n'
     '// The Vita\'s only screen mode.\n'
     'bool GetRenderWindowPixelSize(uint32_t &width, uint32_t &height) {\n  width = 960;\n  height = 544;\n  return true;\n}\n\n'
     '#elif defined(__SWITCH__)\n\n// banjo-nx: the Switch has one window'),
])

P32 = '#if UINTPTR_MAX == 0xFFFFFFFFu  // bejeweled3-vita: 32-bit host (port/patches/apply_vita_renut32.py)\n'
edit(G + 'render/pipeline.cpp', [
    # StoredKey: on 32 bits the pointer fields are zeroed (the hashes go before the key).
    ('  const uint64_t vs_hash = vs ? vs->hash : 0, ps_hash = ps ? ps->hash : 0;\n'
     '  static_assert(sizeof(stored.vertex_shader) == sizeof(uint64_t));\n'
     '  std::memcpy(&stored.vertex_shader, &vs_hash, sizeof(vs_hash));\n'
     '  std::memcpy(&stored.pixel_shader, &ps_hash, sizeof(ps_hash));\n',
     P32 +
     '  (void)vs;\n  (void)ps;\n  stored.vertex_shader = nullptr;  // the hashes are written before the key (EncodeRecord)\n'
     '  stored.pixel_shader = nullptr;\n'
     '#else\n'
     '  const uint64_t vs_hash = vs ? vs->hash : 0, ps_hash = ps ? ps->hash : 0;\n'
     '  static_assert(sizeof(stored.vertex_shader) == sizeof(uint64_t));\n'
     '  std::memcpy(&stored.vertex_shader, &vs_hash, sizeof(vs_hash));\n'
     '  std::memcpy(&stored.pixel_shader, &ps_hash, sizeof(ps_hash));\n'
     '#endif\n'),
    ('  ByteWriter w;\n  w.Put(StoredKey(key));\n',
     '  ByteWriter w;\n' + P32 +
     '  {\n'
     '    const auto *vs = static_cast<const ShaderCacheEntry *>(key.vertex_shader);\n'
     '    const auto *ps = static_cast<const ShaderCacheEntry *>(key.pixel_shader);\n'
     '    w.Put(uint64_t(vs ? vs->hash : 0));\n'
     '    w.Put(uint64_t(ps ? ps->hash : 0));\n'
     '  }\n'
     '#endif\n'
     '  w.Put(StoredKey(key));\n'),
    ('  ByteReader r(data, size);\n  PipelineKey stored;\n  if (!r.Get(stored))\n    return false;\n'
     '  uint64_t vs_hash, ps_hash;\n'
     '  std::memcpy(&vs_hash, &stored.vertex_shader, sizeof(vs_hash));\n'
     '  std::memcpy(&ps_hash, &stored.pixel_shader, sizeof(ps_hash));\n',
     '  ByteReader r(data, size);\n  PipelineKey stored;\n  uint64_t vs_hash, ps_hash;\n' + P32 +
     '  if (!r.Get(vs_hash) || !r.Get(ps_hash) || !r.Get(stored))\n    return false;\n'
     '#else\n'
     '  if (!r.Get(stored))\n    return false;\n'
     '  std::memcpy(&vs_hash, &stored.vertex_shader, sizeof(vs_hash));\n'
     '  std::memcpy(&ps_hash, &stored.pixel_shader, sizeof(ps_hash));\n'
     '#endif\n'),
])
print('done')
