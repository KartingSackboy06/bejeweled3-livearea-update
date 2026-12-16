#!/usr/bin/env python3
"""Cold-page probe (measurement for the Vita memory plan): copies src_overlay/bejeweled3_cold_pages.cpp into the
work tree, adds it to the app's sources, and makes posix file reads/writes survive a guest buffer the probe has
protected (a syscall on a PROT_NONE page fails with EFAULT instead of faulting: touch each page from user space,
which the probe's handler restores, and retry once). Idempotent.
    python3 apply_cold_pages.py <port dir> [~/bj3vita]
"""
import pathlib, shutil, sys

port = pathlib.Path(sys.argv[1])
root = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else pathlib.Path.home() / 'bj3vita')

src = (port / 'src_overlay/bejeweled3_cold_pages.cpp').read_text().replace('\r\n', '\n')
(root / 'app/src/bejeweled3_cold_pages.cpp').write_text(src)

cm = root / 'app/CMakeLists.txt'
s = cm.read_text()
if 'bejeweled3_cold_pages.cpp' not in s:
    old = '    src/bejeweled3_debug_hooks.cpp\n'
    assert s.count(old) == 1, 'CMakeLists anchor'
    s = s.replace(old, old + '    src/bejeweled3_cold_pages.cpp\n')
    cm.write_text(s)

fp = root / 'sdk/src/core/filesystem_posix.cpp'
s = fp.read_text()
helper = '''
// A guest buffer can be protected by a measurement probe (app/src/bejeweled3_cold_pages.cpp): a syscall then fails
// with EFAULT instead of faulting. Touching each page from user space lets the probe's handler restore it.
static void TouchPagesForSyscall(const void* buffer, size_t length) {
  const volatile uint8_t* p = static_cast<const volatile uint8_t*>(buffer);
  for (size_t i = 0; i < length; i += 4096) (void)p[i];
  if (length) (void)p[length - 1];
}
'''
if 'TouchPagesForSyscall' not in s:
    old_r = '''    ssize_t out = pread(handle_, buffer, buffer_length, file_offset);
    if (out < 0) {
      *out_bytes_read = 0;'''
    new_r = '''    ssize_t out = pread(handle_, buffer, buffer_length, file_offset);
    if (out < 0 && errno == EFAULT) {
      TouchPagesForSyscall(buffer, buffer_length);
      out = pread(handle_, buffer, buffer_length, file_offset);
    }
    if (out < 0) {
      *out_bytes_read = 0;'''
    old_w = '''    ssize_t out = pwrite(handle_, buffer, buffer_length, file_offset);
    if (out < 0) {
      *out_bytes_written = 0;'''
    new_w = '''    ssize_t out = pwrite(handle_, buffer, buffer_length, file_offset);
    if (out < 0 && errno == EFAULT) {
      TouchPagesForSyscall(buffer, buffer_length);
      out = pwrite(handle_, buffer, buffer_length, file_offset);
    }
    if (out < 0) {
      *out_bytes_written = 0;'''
    for old, new in ((old_r, new_r), (old_w, new_w)):
        assert s.count(old) == 1, f'filesystem_posix anchor: {old[:50]!r}'
        s = s.replace(old, new)
    # helper before the first class/namespace body that uses it: after the includes
    last_inc = s.rfind('#include')
    eol = s.find('\n', last_inc) + 1
    s = s[:eol] + '#include <cerrno>\n#include <cstdint>\n' + helper + s[eol:]
    fp.write_text(s)
print('cold-page probe applied')
