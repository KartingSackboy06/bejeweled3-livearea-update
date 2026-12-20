#!/usr/bin/env python3
"""FMOD output ring length (2026-12-18, C15). The game's FMOD Ex system (constructor sub_8283F5D8) keeps the default
DSP buffer: blocks of 256 samples (+1232), 1024 samples in all (+1236: 4 blocks, 21 ms). FMOD mixes only a block or
two ahead of the playback position it reads from XAudio2; on the Vita that position lags the real one enough that
some blocks are written after XAudio2 already read their ring slot, and the slot plays its copy from 1024 samples
earlier (2026-12-18 menu: ~33 % of output blocks, heard as stretched, crackling music; more CPU did not change it).

Here the total length can be raised (ux0:data/bejeweled3/fmodbuf.txt: samples, a multiple of 256; default
kDefaultRing below), so FMOD writes further ahead. Latency only: FMOD mixes the same audio.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_fmod_buffer.py'
p = root / 'generated/default/bejeweled3_recomp.13.cpp'
s = p.read_text()
if MARK not in s:
    a = '\t// stw r7,1236(r31)\n\tREX_STORE_D_U32(r31.u32, 1236, ctx.r7.u32);\n'
    if s.count(a) != 1:
        sys.exit('fmod_buffer: anchor not found once')
    s = s.replace(a, a + '\t// ' + MARK + ': a longer output ring\n'
                  '\t{ const uint32_t ring = ::bejeweled3::fmodpace::RingSamples(); if (ring) REX_STORE_D_U32(r31.u32, 1236, ring); }\n')
    p.write_text(s)
p = root / 'generated/default/bejeweled3_pch.h'
s = p.read_text()
if MARK not in s:
    s += '\n// ' + MARK + '\nnamespace bejeweled3::fmodpace {\nuint32_t RingSamples();  // bejeweled3_frame_hooks.cpp\n}\n'
    p.write_text(s)
fh = root / 'src/bejeweled3_frame_hooks.cpp'
s = fh.read_text()
if MARK not in s:
    s += ('\n// ' + MARK + ': FMOD\'s output ring length in samples (0 = the game\'s 1024).\n'
          'namespace bejeweled3::fmodpace {\n'
          'constexpr uint32_t kDefaultRing = 0;\n'
          'uint32_t RingSamples() {\n'
          '  uint32_t v = kDefaultRing;\n'
          '#if defined(__vita__)\n'
          '  if (FILE* f = std::fopen("ux0:data/bejeweled3/fmodbuf.txt", "r")) {\n'
          '    unsigned u = 0;\n'
          '    if (std::fscanf(f, "%u", &u) == 1 && u >= 512 && u <= 16384 && u % 256 == 0) v = u;\n'
          '    std::fclose(f);\n'
          '  }\n'
          '#endif\n'
          '  REXLOG_INFO("[fmod] output ring: {} samples", v ? v : 1024u);\n'
          '  return v;\n'
          '}\n'
          '}  // namespace bejeweled3::fmodpace\n')
    fh.write_text(s)
print('fmod_buffer: ok')
