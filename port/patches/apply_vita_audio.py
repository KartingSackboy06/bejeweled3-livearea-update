#!/usr/bin/env python3
"""Vita audio: stereo output, and the SDL audio diagnostics write where the Vita can write.

Stereo: the game mixes 6 channels. SDL3's Vita backend keeps a 6-channel device spec (it never clamps channels) but
opens a STEREO sceAudioOut port, which then reads each 6-channel buffer as 2-channel: channel pairs shuffled, two
thirds of every buffer dropped and the rest stretched over the whole period ("glitchy, as in slow motion, but
recognisable"). The driver now treats the Vita device as stereo (it folds 6 -> 2 itself, as for any stereo
endpoint), and the backend clamps to 2 channels so nothing else can open it that way.

audio_dump_output_s saves audio_output.wav next to the executable; on the Vita that is app0:, which is read-only, so
the dump is written to ux0:data/bejeweled3/ instead. Other platforms keep the original path.
Idempotent: an edit already present is skipped.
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
    if s != orig:  # unchanged files keep their time stamps (no rebuild)
        p.write_text(s)
        print('patched', rel)


edit('sdk/src/audio/sdl/sdl_audio_driver.cpp', [
    ('  const auto path = rex::filesystem::GetExecutableFolder() / "audio_output.wav";\n',
     '#if defined(__vita__)\n'
     '  const std::filesystem::path path = "ux0:data/bejeweled3/audio_output.wav";  // app0: is read-only\n'
     '#else\n'
     '  const auto path = rex::filesystem::GetExecutableFolder() / "audio_output.wav";\n'
     '#endif\n'),
    ('  // A 1-channel device gets the stereo fold too, then SDL collapses to mono.\n',
     '#if defined(__vita__)\n'
     '  // The Vita port is mono or stereo; SDL reports the 6 channels that were asked for (see\n'
     '  // port/patches/apply_vita_audio.py): fold to stereo here.\n'
     '  obtained_spec.channels = 2;\n'
     '#endif\n'
     '  // A 1-channel device gets the stereo fold too, then SDL collapses to mono.\n'),
    # One allocation of the whole dump (the host heap has ~10 MB to spare: a vector doubling to 15 MB does not fit).
    ('  dump_output.samples.insert(dump_output.samples.end(), data, data + samples);\n',
     '  if (dump_output.samples.empty()) dump_output.samples.reserve(size_t(seconds) * 48000 * channels + samples);\n'
     '  dump_output.samples.insert(dump_output.samples.end(), data, data + samples);\n'),
])

edit('sdk/thirdparty/sdl3/src/audio/vita/SDL_vitaaudio.c', [
    ('    // The sample count must be a multiple of 64.\n',
     '    // bejeweled3-vita: the port is mono or stereo (sceAudioOutOpenPort below); a 6-channel spec would make the\n'
     '    // buffers 6-channel while the port reads them as 2-channel. SDL converts to the clamped spec.\n'
     '    if (device->spec.channels > 2) {\n'
     '        device->spec.channels = 2;\n'
     '    }\n\n'
     '    // The sample count must be a multiple of 64.\n'),
])
