#!/usr/bin/env python3
"""Test tool: live input from a file (bejeweled3_input_live_file), for a bot that plays from screenshots.

A fixed input script cannot react to the board, so unattended runs rarely reach special gems or a level-up. With
bejeweled3_input_live_file set (empty = off, the default), a thread polls that file every 50 ms; when it exists it is
read, deleted, and its presses ("A", "UP", "A+RIGHT", "B:8" = held 8 frames; separated by commas, spaces or lines)
are queued in order through the touch controls' press queue (input_script::Press), each followed by its release.
The writer makes the file whole (write elsewhere, then rename) and waits for it to disappear before the next one.
Idempotent: an edit already present is skipped; unchanged files are not rewritten.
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


edit('app/src/bejeweled3_input_script.cpp', [
    ('#include <atomic>\n#include <cctype>\n',
     '#include <atomic>\n#include <cctype>\n#include <chrono>\n#include <cstdio>\n#include <thread>\n'),
    ('std::atomic<uint64_t> g_bejeweled3_input_anchor_frame{UINT64_MAX};\n',
     'REXCVAR_DEFINE_STRING(bejeweled3_input_live_file, "", "Bejeweled3",\n'
     '                      "Test tool: a file polled every 50 ms; its presses (\\"A\\", \\"UP\\", \\"A+RIGHT\\", \\"B:8\\") are "\n'
     '                      "queued in order and the file is deleted (port/patches/apply_live_input.py). Empty = off");\n\n'
     'std::atomic<uint64_t> g_bejeweled3_input_anchor_frame{UINT64_MAX};\n'),
    ('    static_cast<rex::input::InputSystem*>(system.get())->SetStateObserver(ObservePad);\n',
     '    static_cast<rex::input::InputSystem*>(system.get())->SetStateObserver(ObservePad);\n'
     '    if (const std::string live = REXCVAR_GET(bejeweled3_input_live_file); !live.empty()) {\n'
     '      REXLOG_INFO("[input-live] polling {}", live);\n'
     '      std::thread([live]() {\n'
     '        for (;;) {\n'
     '          std::this_thread::sleep_for(std::chrono::milliseconds(50));\n'
     '          FILE* f = std::fopen(live.c_str(), "rb");\n'
     '          if (!f) continue;\n'
     '          std::string text;\n'
     '          char buf[512];\n'
     '          for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) text.append(buf, n);\n'
     '          std::fclose(f);\n'
     '          std::remove(live.c_str());\n'
     '          for (char& c : text) if (c == \'\\n\' || c == \'\\r\' || c == \' \' || c == \'\\t\') c = \',\';\n'
     '          int queued = 0;\n'
     '          for (const auto& token : Split(text, \',\')) {\n'
     '            Event ev;\n'
     '            if (!ParseEvent("0:" + token, ev) || !ev.buttons) {\n'
     '              REXLOG_WARN("[input-live] cannot read \'{}\'", token);\n'
     '              continue;\n'
     '            }\n'
     '            Press(ev.buttons, uint32_t(ev.hold));\n'
     '            ++queued;\n'
     '          }\n'
     '          REXLOG_INFO("[input-live] frame {}: {} presses queued", g_bejeweled3_game_frames.load(), queued);\n'
     '        }\n'
     '      }).detach();\n'
     '    }\n'),
])
