#!/usr/bin/env python3
"""Vita: the front touch screen drives the game's touch controls (bejeweled3_touch.cpp).

The touch controls (tap the UI, tap or swipe gems; the Switch port's, through the game's own SexyAppFramework touch
handlers) read the Switch's touch screen or, on the PC, the mouse. On the Vita the front panel is polled once a frame
with sceTouchPeek, as the Switch's is: the panel is 1920x1088 for the 960x544 screen, and the game's 960x540 frame
sits at y = 2 (apply_vita_present.py), so a touch maps to the frame and the 2-line bars clamp to its edge. The window's
mouse events are not forwarded on the Vita (SDL can make mouse events of the same touches: each would count twice).
Idempotent; unchanged files are not rewritten.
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


edit('app/src/bejeweled3_touch.cpp', [
    ('#if REX_PLATFORM_SWITCH\n#include <switch.h>\n#endif\n',
     '#if REX_PLATFORM_SWITCH\n#include <switch.h>\n#endif\n'
     '#if defined(__vita__)\n#include <psp2/touch.h>\n#endif\n'),
    ('#if REX_PLATFORM_SWITCH\n// The Switch: the touch screen is polled once a frame',
     '#if defined(__vita__)\n'
     '// bejeweled3-vita: the front panel, polled once a frame (port/patches/apply_vita_touch_input.py). Panel 1920x1088\n'
     '// for the 960x544 screen; the frame is 960x540 at y = 2.\n'
     'void PollVita() {\n'
     '  static bool ready = false;\n'
     '  static bool was_down = false;\n'
     '  static float last_x = 0.0f, last_y = 0.0f;\n'
     '  if (!ready) {\n'
     '    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);\n'
     '    ready = true;\n'
     '  }\n'
     '  SceTouchData data{};\n'
     '  const bool down = sceTouchPeek(SCE_TOUCH_PORT_FRONT, &data, 1) > 0 && data.reportNum > 0;\n'
     '  if (down) {\n'
     '    last_x = std::clamp(float(data.report[0].x) / 1920.0f, 0.0f, 1.0f);\n'
     '    last_y = std::clamp((float(data.report[0].y) * 0.5f - 2.0f) / 540.0f, 0.0f, 1.0f);\n'
     '    Push(was_down ? Phase::kMoved : Phase::kBegan, last_x, last_y);\n'
     '  } else if (was_down) {\n'
     '    Push(Phase::kEnded, last_x, last_y);\n'
     '  }\n'
     '  was_down = down;\n'
     '}\n'
     '#endif\n\n'
     '#if REX_PLATFORM_SWITCH\n// The Switch: the touch screen is polled once a frame'),
    ('#if REX_PLATFORM_SWITCH\n  PollSwitch();\n#endif\n',
     '#if REX_PLATFORM_SWITCH\n  PollSwitch();\n#endif\n'
     '#if defined(__vita__)\n  PollVita();\n#endif\n'),
])

edit('app/src/bejeweled3_app.h', [
    ('  void ForwardMouse(bejeweled3::touch::MouseKind kind, const rex::ui::MouseEvent& e) {\n'
     '    const auto* w = window();\n',
     '  void ForwardMouse(bejeweled3::touch::MouseKind kind, const rex::ui::MouseEvent& e) {\n'
     '#if defined(__vita__)\n'
     '    (void)kind, (void)e;\n'
     '    return;  // the touch screen is read directly (apply_vita_touch_input.py)\n'
     '#endif\n'
     '    const auto* w = window();\n'),
])
