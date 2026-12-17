#!/usr/bin/env python3
"""bejeweled3-vita: the intro movie without decoding it (cvar bejeweled3_intro_skip, on by default).

Measured on the console (2026-12-16): FFmpeg's WMV3 decoder takes one 333 MHz core whole for intro.wmv (1280x720,
30 fps) and still runs far behind; the game quits if the file is missing. With the skip, each frame's bytes are taken
from the stream and answered as a frame without a picture (the decoder's answer to NiGHTS's one-byte skipped frames),
so the player runs out the movie on its own clock and the game goes on as after a normal intro.

Usage: apply_vita_intro_skip.py <bj3vita tree>   (idempotent)
"""
import pathlib
import sys

MARK = 'bejeweled3_intro_skip'


def main():
    root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.')
    p = root / 'app/src/bejeweled3_wmv_ffmpeg.cpp'
    s = p.read_text(encoding='utf-8')
    if MARK in s:
        print('apply_vita_intro_skip: already patched')
        return
    anchor = 'REXCVAR_DEFINE_INT32(bejeweled3_wmv_ffmpeg,'
    assert s.count(anchor) == 1, 'cvar anchor'
    s = s.replace(anchor, '''// bejeweled3-vita: the intro's frames taken without decoding (FFmpeg's WMV3 at 720p is far too slow for the Vita).
REXCVAR_DEFINE_BOOL(bejeweled3_intro_skip, true, "Bejeweled3",
                    "Vita: run the intro movie out without decoding its pictures (WMV3 720p in software is too slow)");
''' + anchor, 1)
    anchor = '''  if (mode == 2) {
    m.captured.clear();'''
    assert s.count(anchor) == 1, 'decode anchor'
    s = s.replace(anchor, '''  if (REXCVAR_GET(bejeweled3_intro_skip)) {
    // bejeweled3-vita: the frame's bytes taken, no picture (as a skipped frame); the end of the stream as usual.
    static std::atomic<bool> told{false};
    if (!told.exchange(true)) REXLOG_INFO("[wmv] intro pictures skipped (bejeweled3_intro_skip)");
    TakeFrame(ctx, base, c, m.bytes);
    if (m.bytes.empty()) {
      ctx.r3.u64 = c;
      ctx.r4.u64 = pcb;
      __imp__sub_82354278(ctx, base);
      return;
    }
    m.have = false;
    St32(base, pcb, 0);
    ctx.r3.u64 = kStatusOk;
    __imp__sub_82353DD0(ctx, base);
    return;
  }
''' + anchor, 1)
    p.write_text(s, encoding='utf-8')
    print('apply_vita_intro_skip: patched', p)


if __name__ == '__main__':
    main()
