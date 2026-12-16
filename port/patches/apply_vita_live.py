#!/usr/bin/env python3
"""Leaderboards, step 1: report "signed in to Xbox Live" on request, and log every stats call the game makes.

xam_live_signin (cvar, default off): the profile's sign-in state is 2 (signed in to Live) instead of 1 (local), so
the game opens its own leaderboard screen instead of "You need to be signed into Xbox LIVE". The log lines
([live] ..., INFO) decode what the game then asks for: XUserReadStats (XGI 0xB0021) specs, XSessionWriteStats
(0xB0025) views and properties, XamUserCreateStatsEnumerator arguments and specs. These are what the local store
(step 2) must answer, in the same layout. Idempotent; unchanged files are not rewritten.
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')


def edit(rel, pairs):
    p = root / rel
    s = orig = p.read_text()
    for o, n in pairs:
        if n in s:
            continue
        if s.count(o) != 1:
            sys.exit(f'{rel}: anchor found {s.count(o)} times: {o[:70]!r}')
        s = s.replace(o, n)
    if s != orig:
        p.write_text(s)
        print('patched', rel)


edit('sdk/include/rex/system/xam/user_profile.h', [
    ('#include <rex/memory.h>\n',
     '#include <rex/cvar.h>\n#include <rex/memory.h>\n'),
    ('#include <rex/system/xtypes.h>\n',
     '#include <rex/system/xtypes.h>\n\n'
     '// bejeweled3-vita (apply_vita_live.py): 2 = signed in to Xbox Live (local leaderboards answer the stats calls).\n'
     'REXCVAR_DECLARE(bool, xam_live_signin);\n'),
    ('  uint32_t signin_state() const { return 1; }\n',
     '  uint32_t signin_state() const { return REXCVAR_GET(xam_live_signin) ? 2 : 1; }\n'),
])

edit('sdk/src/kernel/xam/xam_user.cpp', [
    ('REXCVAR_DEFINE_UINT32(user_language, 1, "Kernel", "User\'s language ID");\n',
     'REXCVAR_DEFINE_UINT32(user_language, 1, "Kernel", "User\'s language ID");\n'
     'REXCVAR_DEFINE_BOOL(xam_live_signin, false, "Kernel",\n'
     '                    "The profile reports signed in to Xbox Live (state 2) instead of signed in locally (1): '
     'the game\'s leaderboard screens open, answered by the local leaderboard store");\n'),
    ('                                       mapped_u32 buffer_size_ptr, mapped_u32 handle_ptr) {\n'
     '  (void)title_id;\n',
     '                                       mapped_u32 buffer_size_ptr, mapped_u32 handle_ptr) {\n'
     '  {\n'
     '    // bejeweled3-vita (apply_vita_live.py): what the leaderboard screen asks for.\n'
     '    std::string specs;\n'
     '    for (uint32_t i = 0; i < num_specs && i < 8 && specs_ptr; i++) {\n'
     '      auto* sp = REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(specs_ptr + i * 136);\n'
     '      uint32_t view = memory::load_and_swap<uint32_t>(sp), ncol = memory::load_and_swap<uint32_t>(sp + 4);\n'
     '      specs += fmt::format(" view {:08X} cols", view);\n'
     '      for (uint32_t c = 0; c < ncol && c < 64; c++)\n'
     '        specs += fmt::format(" {}", memory::load_and_swap<uint16_t>(sp + 8 + c * 2));\n'
     '    }\n'
     '    REXKRNL_INFO("[live] XamUserCreateStatsEnumerator(title {:08X}, type {}, pivot {:016X}, rows {}, specs {}:{})",\n'
     '                 title_id, type, pivot, num_rows, num_specs, specs);\n'
     '  }\n'
     '  (void)title_id;\n'),
])

edit('sdk/src/kernel/xam/apps/xgi_app.cpp', [
    ('#include <atomic>\n',
     '#include <atomic>\n#include <string>\n'),
    ('      REXKRNL_DEBUG("XUserReadStats({}, {}, {:08X}, {}, {:08X}, {}, {:08X})", title_id, xuids_count,\n'
     '                    xuids_ptr, specs_count, specs_ptr, results_size, results_ptr);\n',
     '      REXKRNL_DEBUG("XUserReadStats({}, {}, {:08X}, {}, {:08X}, {}, {:08X})", title_id, xuids_count,\n'
     '                    xuids_ptr, specs_count, specs_ptr, results_size, results_ptr);\n'
     '      {\n'
     '        // bejeweled3-vita (apply_vita_live.py)\n'
     '        std::string specs;\n'
     '        for (uint32_t i = 0; i < specs_count && i < 8 && specs_ptr; i++) {\n'
     '          auto* sp = memory_->TranslateVirtual(specs_ptr + i * 136);\n'
     '          uint32_t view = memory::load_and_swap<uint32_t>(sp), ncol = memory::load_and_swap<uint32_t>(sp + 4);\n'
     '          specs += fmt::format(" view {:08X} cols", view);\n'
     '          for (uint32_t c = 0; c < ncol && c < 64; c++)\n'
     '            specs += fmt::format(" {}", memory::load_and_swap<uint16_t>(sp + 8 + c * 2));\n'
     '        }\n'
     '        REXKRNL_INFO("[live] XUserReadStats(title {:08X}, xuids {}, specs {}:{}, results {} B)", title_id,\n'
     '                     xuids_count, specs_count, specs, results_size);\n'
     '      }\n'),
    ('      REXKRNL_DEBUG("XSessionWriteStats({:08X}, {:016X}, {:08X}, {:08X})", obj_ptr, xuid, num_views,\n'
     '                    views_ptr);\n',
     '      REXKRNL_DEBUG("XSessionWriteStats({:08X}, {:016X}, {:08X}, {:08X})", obj_ptr, xuid, num_views,\n'
     '                    views_ptr);\n'
     '      {\n'
     '        // bejeweled3-vita (apply_vita_live.py): XSESSION_VIEW_PROPERTIES {view, count, XUSER_PROPERTY*};\n'
     '        // XUSER_PROPERTY {id; XUSER_DATA at +8 (type byte, value at +8)}, 24 bytes.\n'
     '        std::string views;\n'
     '        for (uint32_t i = 0; i < num_views && i < 8 && views_ptr; i++) {\n'
     '          auto* v = memory_->TranslateVirtual(views_ptr + i * 12);\n'
     '          uint32_t view = memory::load_and_swap<uint32_t>(v), n = memory::load_and_swap<uint32_t>(v + 4);\n'
     '          uint32_t props = memory::load_and_swap<uint32_t>(v + 8);\n'
     '          views += fmt::format(" view {:08X}:", view);\n'
     '          for (uint32_t k = 0; k < n && k < 32 && props; k++) {\n'
     '            auto* p = memory_->TranslateVirtual(props + k * 24);\n'
     '            uint32_t id = memory::load_and_swap<uint32_t>(p);\n'
     '            uint8_t t = p[8];\n'
     '            uint64_t val = t == 2 ? memory::load_and_swap<uint64_t>(p + 16)\n'
     '                                  : memory::load_and_swap<uint32_t>(p + 16);\n'
     '            views += fmt::format(" {:08X}=t{}:{}", id, t, int64_t(val));\n'
     '          }\n'
     '        }\n'
     '        REXKRNL_INFO("[live] XSessionWriteStats(xuid {:016X}, {} views:{})", xuid, num_views, views);\n'
     '      }\n'),
])

# ---- step 2: the local store (port/sdk_extra/xam_leaderboards.cpp) answers the stats calls ----
import shutil
src = pathlib.Path(__file__).resolve().parent.parent / 'sdk_extra' / 'xam_leaderboards.cpp'
dst = root / 'sdk/src/kernel/xam/xam_leaderboards.cpp'
if not dst.exists() or dst.read_bytes() != src.read_bytes():
    shutil.copyfile(src, dst)
    print('copied', dst)

edit('sdk/src/kernel/CMakeLists.txt', [
    ('    xam/xam_user.cpp\n', '    xam/xam_user.cpp\n    xam/xam_leaderboards.cpp       # bejeweled3-vita: local leaderboards\n'),
])

DECL = ('// bejeweled3-vita (apply_vita_live.py): the local leaderboard store, xam_leaderboards.cpp.\n'
        'namespace rex::memory { class Memory; }\n'
        'namespace rex::kernel::xam::leaderboards {\n'
        'bool Enabled();\n'
        'uint32_t ReadStats(rex::memory::Memory* mem, uint32_t xuids_count, uint32_t specs_count, uint32_t specs_ptr,\n'
        '                   uint32_t results_size, uint32_t results_ptr);\n'
        'void WriteStats(rex::memory::Memory* mem, uint32_t num_views, uint32_t views_ptr);\n'
        'uint32_t CreateEnumerator(rex::memory::Memory* mem, uint32_t type, uint64_t pivot, uint32_t num_rows,\n'
        '                          uint32_t num_specs, uint32_t specs_ptr, uint32_t* buffer_size_out,\n'
        '                          uint32_t* handle_out);\n'
        '}  // namespace rex::kernel::xam::leaderboards\n\n')

edit('sdk/src/kernel/xam/apps/xgi_app.cpp', [
    ('#include <rex/thread.h>\n\nnamespace rex {\n', '#include <rex/thread.h>\n\n' + DECL + 'namespace rex {\n'),
    ('        REXKRNL_INFO("[live] XUserReadStats(title {:08X}, xuids {}, specs {}:{}, results {} B)", title_id,\n'
     '                     xuids_count, specs_count, specs, results_size);\n'
     '      }\n',
     '        REXKRNL_INFO("[live] XUserReadStats(title {:08X}, xuids {}, specs {}:{}, results {} B)", title_id,\n'
     '                     xuids_count, specs_count, specs, results_size);\n'
     '      }\n'
     '      if (leaderboards::Enabled()) {\n'
     '        return leaderboards::ReadStats(memory_, xuids_count, specs_count, specs_ptr, results_size, results_ptr);\n'
     '      }\n'),
    ('        REXKRNL_INFO("[live] XSessionWriteStats(xuid {:016X}, {} views:{})", xuid, num_views, views);\n'
     '      }\n',
     '        REXKRNL_INFO("[live] XSessionWriteStats(xuid {:016X}, {} views:{})", xuid, num_views, views);\n'
     '      }\n'
     '      {\n'
     '        std::string raw;\n'
     '        for (uint32_t i = 0; i + 4 <= buffer_length && i < 32; i += 4)\n'
     '          raw += fmt::format(" {:08X}", memory::load_and_swap<uint32_t>(buffer + i));\n'
     '        REXKRNL_INFO("[live] XSessionWriteStats buffer ({} B):{}", buffer_length, raw);\n'
     '      }\n'
     '      if (leaderboards::Enabled()) {\n'
     '        // The game\'s buffer is 24 bytes {u32 session, u32 pad, u64 xuid, u32 numViews, u32 pViews}: the reads\n'
     '        // above (xuid at +4) are 4 bytes early for it.\n'
     '        const bool b24 = buffer_length >= 24;\n'
     '        leaderboards::WriteStats(memory_, b24 ? memory::load_and_swap<uint32_t>(buffer + 16) : num_views,\n'
     '                                 b24 ? memory::load_and_swap<uint32_t>(buffer + 20) : views_ptr);\n'
     '      }\n'),
])

edit('sdk/src/kernel/xam/xam_user.cpp', [
    ('namespace rex {\nnamespace kernel {\nnamespace xam {\nusing namespace rex::system;\n',
     DECL + 'namespace rex {\nnamespace kernel {\nnamespace xam {\nusing namespace rex::system;\n'),
    ('                 title_id, type, pivot, num_rows, num_specs, specs);\n'
     '  }\n'
     '  (void)title_id;\n',
     '                 title_id, type, pivot, num_rows, num_specs, specs);\n'
     '  }\n'
     '  (void)title_id;\n'
     '  if (leaderboards::Enabled()) {\n'
     '    uint32_t size = 0, handle = 0;\n'
     '    uint32_t r = leaderboards::CreateEnumerator(REX_KERNEL_MEMORY(), type, pivot, num_rows, num_specs, specs_ptr,\n'
     '                                                &size, &handle);\n'
     '    if (buffer_size_ptr) *buffer_size_ptr = size;\n'
     '    if (handle_ptr) *handle_ptr = handle;\n'
     '    return r;\n'
     '  }\n'),
])

# Message 0x0005000D (XLIVEBASE, 40-byte buffer) follows a finished game's stats read when signed in to Live; unknown,
# it failed, and the game said "There was an error writing to leaderboards". Logged and answered with success.
edit('sdk/src/kernel/xam/apps/xlivebase_app.cpp', [
    ('    case 0x00058037: {\n',
     '    case 0x0005000D: {\n'
     '      // bejeweled3-vita (apply_vita_live.py)\n'
     '      std::string words;\n'
     '      for (uint32_t i = 0; i + 4 <= buffer_length && i < 64; i += 4)\n'
     '        words += fmt::format(" {:08X}", memory::load_and_swap<uint32_t>(buffer + i));\n'
     '      REXKRNL_INFO("[live] XLIVEBASE 0005000D ({} B):{}", buffer_length, words);\n'
     '      return X_E_SUCCESS;\n'
     '    }\n'
     '    case 0x00058037: {\n'),
])
