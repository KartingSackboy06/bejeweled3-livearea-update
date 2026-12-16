#!/usr/bin/env python3
"""io_diag_crc logs every NtReadFile (not only those of 4 KB or more), with the status and the bytes asked for.

Diagnostic for the Vita's main.rsb parser (port/OPTIMIZATIONS.md, "PC reproduction"): the Vita reads a 2048-byte
header and then walks 50+ MB of memory nobody allocated, while the PC goes on to a 31 MB read. Comparing the CRC of
each read on both machines shows the first one that differs. Off by default (--io_diag_crc=true turns it on).
Idempotent. Usage: apply_io_diag.py <tree>
"""
import pathlib
import sys

tree = pathlib.Path(sys.argv[1])
p = tree / 'sdk/src/kernel/xboxkrnl/xboxkrnl_io.cpp'
s = p.read_text()
old = '''      if (bytes_read >= 4096 && XSUCCEEDED(result) && REXCVAR_GET(io_diag_crc)) {
        static std::atomic<uint32_t> diag_reads{0};
        const uint32_t guest = buffer.guest_address();
        REXKRNL_INFO("[io] crc {}: {} bytes of '{}' at {} into {:08X}: crc32 {:08X}",
                     diag_reads.fetch_add(1, std::memory_order_relaxed) + 1, bytes_read, file->path(),
                     displacement, guest,
                     DiagCrc32(REX_KERNEL_MEMORY()->TranslateVirtual<const uint8_t*>(guest), bytes_read));
      }'''
new = '''      if (REXCVAR_GET(io_diag_crc)) {  // every read (bejeweled3-vita apply_io_diag.py)
        static std::atomic<uint32_t> diag_reads{0};
        const uint32_t guest = buffer.guest_address();
        REXKRNL_INFO("[io] crc {}: {} of {} bytes of '{}' at {} into {:08X}: status {:08X}, crc32 {:08X}",
                     diag_reads.fetch_add(1, std::memory_order_relaxed) + 1, bytes_read, uint32_t(buffer_length),
                     file->path(), displacement, guest, uint32_t(result),
                     bytes_read ? DiagCrc32(REX_KERNEL_MEMORY()->TranslateVirtual<const uint8_t*>(guest), bytes_read)
                                : 0u);
      }'''
if new in s:
    print('apply_io_diag: already applied')
elif old in s:
    p.write_text(s.replace(old, new))
    print('apply_io_diag: applied')
else:
    sys.exit('apply_io_diag: anchor not found in ' + str(p))
