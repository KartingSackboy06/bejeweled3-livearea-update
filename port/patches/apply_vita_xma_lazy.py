#!/usr/bin/env python3
"""Vita, step 9 (port/OPTIMIZATIONS.md, Vita build): XMA contexts take their FFmpeg state on first use.

XmaDecoder::Setup sets up all 320 contexts at start, each with an FFmpeg XMA decoder context (8 WMA Pro stream states,
~3 MB), a frame and a 128 KB packet buffer. On the Vita's 96 MB host heap that ran out at context 29 (first Vita3K run,
2026-12-15: "XmaContext 29..319: Couldn't allocate context", then a write to address 0). The context made at Setup is
never used to decode: PrepareDecoder frees and remakes it at the first frame (Setup leaves rate and channels at 0).
On the Vita, Setup allocates nothing, and PrepareDecoder makes packet, buffer and frame the first time a context
decodes through FFmpeg (a context with no decoder counts as "rate/channels changed": the same reinit path).
Decoded samples are the same; only when host memory is taken changes. Other platforms keep the original code.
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


edit('sdk/src/audio/xma_context.cpp', [
    ('  // Allocate ffmpeg stuff:\n  av_packet_ = av_packet_alloc();\n',
     '#if !defined(__vita__)\n  // Allocate ffmpeg stuff:\n  av_packet_ = av_packet_alloc();\n'),
    ('  av_packet_->buf = av_buffer_alloc(128 * 1024);\n\n  // find the XMA2 audio decoder\n',
     '  av_packet_->buf = av_buffer_alloc(128 * 1024);\n#endif\n\n  // find the XMA2 audio decoder\n'),
    ('    REXAPU_ERROR("XmaContext {}: Codec not found", id);\n    return 1;\n  }\n\n  av_context_ = avcodec_alloc_context3(av_codec_);\n',
     '    REXAPU_ERROR("XmaContext {}: Codec not found", id);\n    return 1;\n  }\n\n'
     '#if defined(__vita__)\n'
     '  // bejeweled3-vita: packet, frame and decoder are made at the first FFmpeg decode (PrepareDecoder;\n'
     '  // port/patches/apply_vita_xma_lazy.py): 320 contexts of ~3 MB each do not fit the host heap.\n'
     '  return 0;\n'
     '#endif\n'
     '  av_context_ = avcodec_alloc_context3(av_codec_);\n'),
    ('  uint32_t channels = is_two_channel ? 2 : 1;\n  if (av_context_->sample_rate != sample_rate ||\n',
     '  uint32_t channels = is_two_channel ? 2 : 1;\n'
     '#if defined(__vita__)\n'
     '  // bejeweled3-vita: the context\'s FFmpeg state, made on first use (apply_vita_xma_lazy.py).\n'
     '  if (!av_packet_) {\n'
     '    av_packet_ = av_packet_alloc();\n'
     '    if (av_packet_) av_packet_->buf = av_buffer_alloc(128 * 1024);\n'
     '    av_frame_ = av_frame_alloc();\n'
     '    if (!av_packet_ || !av_packet_->buf || !av_frame_) {\n'
     '      REXAPU_ERROR("XmaContext {}: Couldn\'t allocate packet or frame", id());\n'
     '      return -1;\n'
     '    }\n'
     '  }\n'
     '  if (!av_context_ || av_context_->sample_rate != sample_rate ||\n'
     '#else\n'
     '  if (av_context_->sample_rate != sample_rate ||\n'
     '#endif\n'),
    ('    REXAPU_NOISY_DEBUG("XmaContext {}: Codec reinit: rate {} -> {}, channels {} -> {}", id(),\n'
     '                       av_context_->sample_rate, sample_rate, av_context_->channels, channels);\n'
     '    avcodec_free_context(&av_context_);\n'
     '    av_context_ = avcodec_alloc_context3(av_codec_);\n',
     '    if (av_context_) {\n'
     '      REXAPU_NOISY_DEBUG("XmaContext {}: Codec reinit: rate {} -> {}, channels {} -> {}", id(),\n'
     '                         av_context_->sample_rate, sample_rate, av_context_->channels, channels);\n'
     '      avcodec_free_context(&av_context_);\n'
     '    }\n'
     '    av_context_ = avcodec_alloc_context3(av_codec_);\n'
     '    if (!av_context_) {  // bejeweled3-vita: out of host memory; was a null dereference below\n'
     '      REXAPU_ERROR("XmaContext {}: Couldn\'t allocate context", id());\n'
     '      return -1;\n'
     '    }\n'),
])
print('done')
