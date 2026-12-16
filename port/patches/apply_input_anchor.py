#!/usr/bin/env python3
"""Lockstep gate: input anchored to a game event (port/OPTIMIZATION_RULES.md 4.1).

Why: the game's loading runs on threads paced by the wall clock, so the frame on which the board appears moves by
~10-180 frames from run to run (measured 2026-12-15: seed 211 at frame 2687 in one run, 2674 in the other), and an
input script keyed to absolute frames then plays a different game. Seeding order is identical, so the N-th
MTRand::SRand is a stable anchor. A script event written "@<frames>:<input>" starts <frames> frames after the
frame of the N-th SRand (cvar bejeweled3_input_anchor_seed, 1-based; 0 = off). Unanchored events are unchanged.

Applies to the work tree ~/bj3vita (idempotent):  python3 apply_input_anchor.py [~/bj3vita]
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')


def patch(rel, pairs):
    p = root / rel
    s = p.read_text()
    for old, new in pairs:
        if new in s:
            continue
        if s.count(old) != 1:
            sys.exit(f'{rel}: anchor text found {s.count(old)} times: {old[:60]!r}')
        s = s.replace(old, new)
    p.write_text(s)
    print('patched', rel)


patch('app/src/bejeweled3_input_script.h', [
    ('#pragma once\n',
     '#pragma once\n\n#include <atomic>\n#include <cstdint>\n\n'
     '// Lockstep gate: the game frame of the N-th MTRand::SRand (bejeweled3_input_anchor_seed), UINT64_MAX until it\n'
     '// happens. Script events written "@<frames>:<input>" count from it. Set by bejeweled3_debug_hooks.cpp.\n'
     'extern std::atomic<uint64_t> g_bejeweled3_input_anchor_frame;\n'),
])

patch('app/src/bejeweled3_input_script.cpp', [
    ('struct Event {\n  uint64_t frame = 0;\n',
     'struct Event {\n  uint64_t frame = 0;\n  bool anchored = false;  // "@<frames>": counted from g_bejeweled3_input_anchor_frame\n'),
    ('  std::string when = fields[0];\n',
     '  std::string when = fields[0];\n'
     '  if (!when.empty() && when.front() == \'@\') {\n'
     '    ev.anchored = true;\n'
     '    when.erase(0, 1);\n'
     '  }\n'),
    ('      if (frame < ev.frame || frame >= ev.frame + ev.hold) {\n        continue;\n      }\n'
     '      active = active * 31 + i + 1;\n',
     '      uint64_t start = ev.frame;\n'
     '      if (ev.anchored) {\n'
     '        const uint64_t anchor = g_bejeweled3_input_anchor_frame.load(std::memory_order_relaxed);\n'
     '        if (anchor == UINT64_MAX) {\n'
     '          continue;\n'
     '        }\n'
     '        start += anchor;\n'
     '      }\n'
     '      if (frame < start || frame >= start + ev.hold) {\n        continue;\n      }\n'
     '      active = active * 31 + i + 1;\n'),
    ('namespace bejeweled3::input_script {\nnamespace {\n',
     'std::atomic<uint64_t> g_bejeweled3_input_anchor_frame{UINT64_MAX};\n\n'
     'namespace bejeweled3::input_script {\nnamespace {\n'),
])

patch('app/src/bejeweled3_debug_hooks.cpp', [
    ('#include "bejeweled3_capture.h"\n',
     '#include "bejeweled3_capture.h"\n#include "bejeweled3_input_script.h"\n'),
    ('extern "C" REX_FUNC(__imp__sub_825286E0);\n',
     'REXCVAR_DEFINE_UINT32(bejeweled3_input_anchor_seed, 0, "Bejeweled3",\n'
     '                      "Lockstep gate: input script events \\"@<frames>:...\\" count from the frame of this MTRand "\n'
     '                      "seed (1-based; 0 = off)");\n\n'
     'extern "C" REX_FUNC(__imp__sub_825286E0);\n'),
    ('  RngRecord(ctx.r3.u32, ctx.r4.u32, 0xFFFFFFFFu);\n',
     '  RngRecord(ctx.r3.u32, ctx.r4.u32, 0xFFFFFFFFu);\n'
     '  if (const uint32_t n = REXCVAR_GET(bejeweled3_input_anchor_seed)) {\n'
     '    static std::atomic<uint32_t> seeds{0};\n'
     '    if (seeds.fetch_add(1, std::memory_order_relaxed) + 1 == n) {\n'
     '      const uint64_t f = g_bejeweled3_game_frames.load(std::memory_order_relaxed);\n'
     '      g_bejeweled3_input_anchor_frame.store(f, std::memory_order_relaxed);\n'
     '      REXLOG_INFO("[test] input anchor: seed {} at game frame {}", n, f);\n'
     '    }\n'
     '  }\n'),
])

# random_play_script.py: --anchored writes the generated moves as "@<frame - start>" (the prefix stays absolute).
p = root / 'tools/random_play_script.py'
s = p.read_text()
if '--anchored' not in s:
    s = s.replace("    ap.add_argument('--seed', type=int, default=1)\n",
                  "    ap.add_argument('--seed', type=int, default=1)\n"
                  "    ap.add_argument('--anchored', action='store_true',\n"
                  "                    help='moves as \"@<frames after --start>\" (counted from bejeweled3_input_anchor_seed)')\n")
    s = s.replace("    print(','.join(events))\n",
                  "    if a.anchored:\n"
                  "        n_prefix = len([e for e in a.prefix.split(',') if e]) if a.prefix else 0\n"
                  "        events = events[:n_prefix] + [f'@{int(e.split(\":\", 1)[0]) - a.start}:{e.split(\":\", 1)[1]}'\n"
                  "                                      for e in events[n_prefix:]]\n"
                  "    print(','.join(events))\n")
    p.write_text(s)
    print('patched tools/random_play_script.py')
