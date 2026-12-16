#!/usr/bin/env python3
"""Vita: XMA decoders sized for what the Xbox 360 XMA contexts carry (one stream, at most 2 channels), and freed when
the game releases the context.

FFmpeg's XMA decoder context (XMADecodeCtx, wmaprodec.c) embeds XMA_MAX_STREAMS = 8 WMA Pro decoders, each with
WMAPRO_MAX_CHANNELS = 8 channel contexts holding a 48 KB output buffer, plus float samples[16][32768] (2 MB): about
5.7 MB per context. rexglue opens every context with 1 or 2 channels (XmaContext::PrepareDecoder), which is one
stream. Bot run 2026-12-16: the host heap went 66 -> 77.4 of 80 MB as the game started more voices (two more
contexts = 11 MB), then "XmaContext 10: Couldn't allocate context" and std::bad_alloc (abort). With 1 stream and
2 channels a context is ~0.4 MB. Streams or channels above the limits are refused by FFmpeg's own checks (never
seen: the contexts are mono or stereo). The FFmpeg state of a released context is freed (lazily remade by
PrepareDecoder, apply_vita_xma_lazy.py), so memory follows the voices in use, not every context ever used.
Other platforms keep the original code. Idempotent; unchanged files are not rewritten.
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')


def edit(rel, pairs):
    p = root / rel
    s = orig = p.read_text()
    for old, new in pairs:
        if new in s:
            continue
        if s.count(old) != 1:
            sys.exit(f'{rel}: anchor found {s.count(old)} times: {old[:90]!r}')
        s = s.replace(old, new)
    if s != orig:
        p.write_text(s)
        print('patched', rel)


edit('sdk/thirdparty/FFmpeg/libavcodec/wmaprodec.c', [
    ('#define WMAPRO_MAX_CHANNELS    8                             ///< max number of handled channels\n',
     '#if defined(__vita__)  /* bejeweled3-vita: XMA streams carry 1 or 2 channels (port/patches/apply_vita_xma_small.py) */\n'
     '#define WMAPRO_MAX_CHANNELS    2\n'
     '#else\n'
     '#define WMAPRO_MAX_CHANNELS    8                             ///< max number of handled channels\n'
     '#endif\n'),
    ('#define XMA_MAX_STREAMS         8\n',
     '#if defined(__vita__)  /* bejeweled3-vita: rexglue opens XMA contexts with 1 or 2 channels: one stream */\n'
     '#define XMA_MAX_STREAMS         1\n'
     '#else\n'
     '#define XMA_MAX_STREAMS         8\n'
     '#endif\n'),
])

edit('sdk/src/audio/xma_context.cpp', [
    ('  set_is_allocated(false);\n  ResetDecoderState();\n',
     '  set_is_allocated(false);\n  ResetDecoderState();\n'
     '#if defined(__vita__)\n'
     '  // bejeweled3-vita: give the FFmpeg state back (PrepareDecoder remakes it on the next decode);\n'
     '  // port/patches/apply_vita_xma_small.py.\n'
     '  if (av_context_) avcodec_free_context(&av_context_);\n'
     '  if (av_frame_) av_frame_free(&av_frame_);\n'
     '  if (av_packet_) av_packet_free(&av_packet_);\n'
     '#endif\n'),
])
