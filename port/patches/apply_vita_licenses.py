#!/usr/bin/env python3
"""The license texts of everything in the program (vita/licenses/LICENSES.txt) go into the VPK, as the LGPL and the other licenses ask. Idempotent.
Usage: apply_vita_licenses.py <tree>"""
import pathlib, shutil, sys
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '~/bj3vita').expanduser()
text = pathlib.Path(__file__).resolve().parent.parent / 'vita/licenses/LICENSES.txt'
to = root / 'tools/vita/licenses/LICENSES.txt'
to.parent.mkdir(parents=True, exist_ok=True)
shutil.copyfile(text, to)
p = root / 'sdk/cmake/rexglue_vita.cmake'
s = p.read_text()
if 'LICENSES.txt' not in s:
    old = '    # vita_create_vpk passes VITA_MKSFOEX_FLAGS'
    if s.count(old) != 1:
        sys.exit('licenses: the VPK\'s file list not found')
    s = s.replace(old, '    if(EXISTS "${ARG_SCE_SYS}/../licenses/LICENSES.txt")  # apply_vita_licenses.py\n'
                  '        list(APPEND _files FILE "${ARG_SCE_SYS}/../licenses/LICENSES.txt" "LICENSES.txt")\n    endif()\n' + old)
    p.write_text(s)
print('licenses: in the VPK')
