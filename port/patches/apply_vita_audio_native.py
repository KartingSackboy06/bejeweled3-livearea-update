#!/usr/bin/env python3
"""Native audio hot spots (c19b). The game's XAudio2 mixer runs as recompiled guest code on the audio worker threads
(X82848FC8, about one core on the Vita); its two leading functions are rewritten natively here:

  sub_82864330  peak meter: per buffer, the largest |sample| per channel (1..15 channels, big-endian floats), then per
                channel a 5-bit dB level packed into dest+90..99 (cleared first), the channel count into dest+100.
                Native: the scan with NEON (compare + select, as the original's fsel: NaN samples never win), the
                per-channel level exactly as the original (same constants read from guest memory, the game's own
                log function sub_825E0960, same truncation, clamps and packing).

  sub_828BED70  voice resampler (64-bit fixed-point position, linear interpolation; one path per channel count r6
                format r6, channels r9). The game uses only format 2 (16-bit big-endian PCM), mono and stereo
                (Vita3K census, c19b): those are native; others run the original. Not bit-exact (no fused
                multiply-add on the Cortex-A9; ~1e-7 of full scale).

bejeweled3_audio_native = 0 runs the original; = 2 runs both and logs any difference in the 11 output bytes
('[audio] peak meter mismatch' / 'resampler mismatch', first 20 each) plus counts every 200000 calls. Rules §1.6: audio must sound the same,
need not be bit-exact; this one is meant to be exact.
Idempotent."""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_audio_native.py'

p = root / 'src/cpu/bejeweled3_hot_prelude.h'
s = p.read_text()
if MARK not in s:
    s += f'''
// {MARK}: native peak meter (sub_82864330); true = done, the recompiled body is skipped
bool Bj3PeakMeter(PPCContext& ctx, uint8_t* base);
bool Bj3Resample(PPCContext& ctx, uint8_t* base);
'''
    p.write_text(s); print('audio_native: prelude')

h = root / 'generated/hot/n_82864330.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1: sys.exit('audio_native: n_82864330 Native() not found once')
    s = s.replace(a, a + f'  if (Bj3PeakMeter(ctx, base)) return;  // {MARK}\n')
    h.write_text(s); print('audio_native: n_82864330')

h = root / 'generated/hot/n_828BED70.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1: sys.exit('audio_native: n_828BED70 Native() not found once')
    s = s.replace(a, a + f'  if (Bj3Resample(ctx, base)) return;  // {MARK}\n')
    h.write_text(s); print('audio_native: n_828BED70')

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s += '\n' + (pathlib.Path(__file__).with_name('audio_native_block.cpp')).read_text()
    g.write_text(s); print('audio_native: frame_hooks')
