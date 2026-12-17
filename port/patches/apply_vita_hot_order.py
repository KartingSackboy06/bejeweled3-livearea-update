#!/usr/bin/env python3
"""C9: link the profiled hot functions next to each other (fewer I-cache/TLB misses).

If <build dir>/hot_order.ld exists (made by port/tools/vita_hot_order.py from [prof] logs),
the Vita link passes it to GNU ld as --section-ordering-file. Without the file nothing changes.
"""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.')
f = root / 'app/CMakeLists.txt'
s = f.read_text()
old = '    target_link_options(bejeweled3 PRIVATE "LINKER:-Map=${CMAKE_BINARY_DIR}/bejeweled3.map")\n    set(BEJEWELED3_VITA_SCE_SYS'
new = ('    target_link_options(bejeweled3 PRIVATE "LINKER:-Map=${CMAKE_BINARY_DIR}/bejeweled3.map")\n'
       '    # apply_vita_hot_order.py (C9): hot functions first, in profile order.\n'
       '    if(EXISTS "${CMAKE_BINARY_DIR}/hot_order.ld")\n'
       '        target_link_options(bejeweled3 PRIVATE "LINKER:--section-ordering-file=${CMAKE_BINARY_DIR}/hot_order.ld")\n'
       '        set_property(TARGET bejeweled3 APPEND PROPERTY LINK_DEPENDS "${CMAKE_BINARY_DIR}/hot_order.ld")\n'
       '    endif()\n'
       '    set(BEJEWELED3_VITA_SCE_SYS')
if 'apply_vita_hot_order.py' in s:
    print('hot_order: already applied')
elif old in s:
    f.write_text(s.replace(old, new, 1)); print('hot_order: applied')
else:
    sys.exit('hot_order: anchor not found')
