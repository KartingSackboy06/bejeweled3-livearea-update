#!/usr/bin/env python3
"""Function table entries the size of a host pointer (Vita memory: 8 MB). The indirect-call table after the xex
image has an 8-byte slot per 4-byte guest instruction ((target - code_base) * 2); on a 32-bit host a slot needs 4
bytes, so the table is (code + thunk reserve) * sizeof(void*) / 4: 16 MB -> 8 MB on the Vita, unchanged on 64-bit
hosts. Changes the codegen template and the generated pch (REX_LOOKUP_FUNC), Memory::InitializeFunctionTable /
DestroyFunctionTable / SetFunction and FunctionDispatcher's overlap check. Idempotent.
    python3 apply_functable_ptrsize.py <port dir> [~/bj3vita]
"""
import pathlib, sys

root = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else pathlib.Path.home() / 'bj3vita')
TAG = 'apply_functable_ptrsize.py'


def edit(path, pairs, marker):
    p = root / path
    s = p.read_text()
    if marker in s:
        return
    for old, new, count in pairs:
        assert s.count(old) == count, f'{path}: {old[:60]!r} found {s.count(old)}x, expected {count}'
        s = s.replace(old, new)
    p.write_text(s)


lookup = ('(u64(u32(y) - REX_CODE_BASE) * 2)', '(u64(u32(y) - REX_CODE_BASE) * (sizeof(void*) / 4))', 2)
for path in ('sdk/resources/templates/codegen/_indirect_call.inja', 'app/generated/default/bejeweled3_pch.h'):
    edit(path, [lookup], 'REX_CODE_BASE) * (sizeof(void*) / 4)')

edit('sdk/src/system/xmemory.cpp', [
    ('  uint32_t table_size = (code_size + kThunkReserveSize) * 2;\n',
     f'  uint32_t table_size = (code_size + kThunkReserveSize) * uint32_t(sizeof(void*) / 4);  // {TAG}\n', 1),
    ('    table_size = (it->code_size + it->thunk_reserve) * 2;\n',
     '    table_size = (it->code_size + it->thunk_reserve) * uint32_t(sizeof(void*) / 4);\n', 1),
    ('        uint64_t offset = (uint64_t(guest_address) - entry.code_base) * 2;\n',
     '        uint64_t offset = (uint64_t(guest_address) - entry.code_base) * (sizeof(void*) / 4);\n', 1),
], TAG)

edit('sdk/src/system/function_dispatcher.cpp', [
    ('(code_size + kThunkReserveSize) * 2;', f'(code_size + kThunkReserveSize) * uint32_t(sizeof(void*) / 4);  // {TAG}', 1),
    ('(existing.code_size + kThunkReserveSize) * 2;', '(existing.code_size + kThunkReserveSize) * uint32_t(sizeof(void*) / 4);', 1),
], TAG)
print('function table ptrsize applied')
