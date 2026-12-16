/**
 * Local leaderboards (bejeweled3-vita, 2026-12-16; port/patches/apply_vita_live.py copies this file).
 *
 * With xam_live_signin the profile reports "signed in to Xbox Live", so the game opens its own leaderboard screens and
 * writes its scores. This store answers them in the Xbox structures, from a file in the user data folder
 * (<user data>/leaderboards/<title id>.txt): every finished game the title writes (XSessionWriteStats) is a row, the
 * best kMaxRows of each view are kept, and reads (XUserReadStats, XamUserCreateStatsEnumerator + XamEnumerate) see
 * them ranked by the view's rating. All rows are the local player (one profile: on the Vita its system username).
 *
 * Which written property is which read column comes from the title's own XDBF (XVC2 stats views): per view, column
 * records of 0x20 bytes {u16 0x20, u32 property id, u32 flags, u16 column id, u16 name string, ...}; column 0xFFFE
 * is the rating the view is ranked by.
 *
 * Big-endian guest layouts (natural alignment):
 *   XUSER_STATS_READ_RESULTS {u32 numViews; u32 pViews}                                   8
 *   XUSER_STATS_VIEW {u32 viewId; u32 totalViewRows; u32 numRows; u32 pRows}               16
 *   XUSER_STATS_ROW {u64 xuid; u32 rank; pad; i64 rating; char gamertag[16]; u32 numColumns; u32 pColumns}  48
 *   XUSER_STATS_COLUMN {u16 columnId; pad; XUSER_DATA value}                                24
 *   XUSER_DATA {u8 type; pad[7]; value (8)}                                                 16
 *   XUSER_STATS_SPEC {u32 viewId; u32 numColumnIds; u16 columnIds[64]}                      136
 *   XSESSION_VIEW_PROPERTIES {u32 viewId; u32 numProperties; u32 pProperties}               12
 *   XUSER_PROPERTY {u32 propertyId; pad; XUSER_DATA value}                                  24
 */
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/memory.h>
#include <rex/memory/utils.h>
#include <rex/system/xmemory.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/system/util/xdbf_utils.h>
#include <rex/system/xam/user_profile.h>
#include <rex/system/xenumerator.h>
#include <rex/system/xtypes.h>

#if defined(__vita__)
#include <psp2/apputil.h>
#include <psp2/system_param.h>
#endif

namespace rex::kernel::xam::leaderboards {
using namespace rex::system;

namespace {

constexpr size_t kMaxRows = 10;
constexpr uint16_t kRatingColumn = 0xFFFE;

struct Value {
  uint8_t type = 0;  // XUSER_DATA_TYPE (1 int32, 2 int64, 3 double, 5 float, 7 datetime)
  uint64_t raw = 0;  // the 8 value bytes, host order (int32/float in the low 32 bits)
};

struct Row {
  int64_t rating = 0;
  uint64_t filetime = 0;
  std::map<uint32_t, Value> props;  // property id -> value
};

std::mutex g_mutex;
bool g_loaded = false;
std::map<uint32_t, std::vector<Row>> g_views;                // view id -> rows, best first
std::map<uint32_t, std::map<uint16_t, uint32_t>> g_columns;  // view id -> column id -> property id

uint64_t now_filetime() {
  using namespace std::chrono;
  return uint64_t(duration_cast<microseconds>(system_clock::now().time_since_epoch()).count()) * 10 +
         116444736000000000ull;
}

std::filesystem::path store_path() {
  auto* ks = REX_KERNEL_STATE();
  auto root = ks->emulator() ? ks->emulator()->user_data_root() : std::filesystem::path();
  return root / "leaderboards" / fmt::format("{:08X}.txt", ks->title_id());
}

uint16_t be16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

// XVC2: the view table at the end {u32 view id, u32 0, u16 block index, u16 name string, ...} 0x10 bytes each, and
// the column blocks in order, separated by their XPBM (property bitmask) records.
void parse_views() {
  auto db = REX_KERNEL_STATE()->title_xdbf();
  if (!db.is_valid()) return;
  auto blk = db.GetEntry(util::XdbfSection::kMetadata, 0x58564332);  // 'XVC2'
  if (!blk || blk.size < 16) return;
  const uint8_t* b = blk.buffer;
  const size_t n = blk.size;
  const uint16_t view_count = be16(b + 12);
  // Column blocks: split at each 'XPBM'.
  std::vector<std::pair<size_t, size_t>> blocks;
  size_t start = 14;
  for (size_t o = 14; o + 4 <= n; o++) {
    if (memcmp(b + o, "XPBM", 4) == 0) {
      blocks.push_back({start, o});
      start = o + 4;
    }
  }
  // View table: view_count records of 0x10 bytes {u32 view id, u32, u16 block index, u16 name string, u32} whose
  // block indexes run 0, 1, 2...: found by that sequence (the last record of the section may be cut short).
  size_t table = 0;
  for (size_t o = n >= 0x10u * view_count ? n - 0x10u * view_count : 0; o >= 14 && !table; o -= 2) {
    bool ok = true;
    for (uint16_t v = 0; v < view_count && ok; v++) ok = o + v * 0x10 + 10 <= n && be16(b + o + v * 0x10 + 8) == v;
    if (ok) table = o;
    if (o < 16) break;
  }
  if (!table) {
    REXKRNL_WARN("[live] XVC2: no view table found");
    return;
  }
  for (uint16_t v = 0; v < view_count; v++) {
    const size_t r = table + v * 0x10;
    if (r + 10 > n) break;
    const uint32_t view_id = be32(b + r);
    const uint16_t index = be16(b + r + 8);
    if (index >= blocks.size()) continue;
    auto& cols = g_columns[view_id];
    for (size_t q = blocks[index].first + 2; q + 12 <= blocks[index].second; q += 2) {
      if (be16(b + q - 2) != 0x20) continue;
      const uint32_t prop = be32(b + q);
      const uint32_t kind = prop >> 28;
      if (kind < 1 || kind > 7 || (prop & 0x0FFF0000)) continue;
      cols.emplace(be16(b + q + 8), prop);
    }
  }
  for (const auto& [view, cols] : g_columns) {
    std::string s;
    for (const auto& [c, p] : cols) s += fmt::format(" {:04X}={:08X}", c, p);
    REXKRNL_INFO("[live] view {:08X} columns:{}", view, s);
  }
}

void load() {
  if (g_loaded) return;
  g_loaded = true;
  parse_views();
  std::ifstream f(store_path());
  std::string line;
  while (std::getline(f, line)) {
    // view rating filetime n {prop type raw}*n   (hex)
    std::istringstream in(line);
    uint32_t view = 0, count = 0;
    Row row;
    if (!(in >> std::hex >> view >> std::dec >> row.rating >> row.filetime >> count)) continue;
    for (uint32_t i = 0; i < count; i++) {
      uint32_t prop = 0, type = 0;
      uint64_t raw = 0;
      if (!(in >> std::hex >> prop >> type >> raw)) break;
      row.props[prop] = {uint8_t(type), raw};
    }
    g_views[view].push_back(row);
  }
  for (auto& [v, rows] : g_views)
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.rating > b.rating; });
}

void save() {
  auto path = store_path();
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  auto tmp = path;
  tmp += ".tmp";
  {
    std::ofstream f(tmp, std::ios::trunc);
    for (const auto& [view, rows] : g_views)
      for (const auto& r : rows) {
        f << fmt::format("{:x} {} {} {}", view, r.rating, r.filetime, r.props.size());
        for (const auto& [p, v] : r.props) f << fmt::format(" {:x} {:x} {:x}", p, v.type, v.raw);
        f << "\n";
      }
  }
  std::filesystem::rename(tmp, path, ec);
  if (ec) REXKRNL_WARN("[live] could not save {}: {}", path.string(), ec.message());
}

// The name on every row: on the Vita the system username (read here, late: in the profile's constructor at start-up
// the AppUtil calls hung the game's first frame in Vita3K), else the profile's name.
std::string player_name() {
  static std::string name;
  if (!name.empty()) return name;
#if defined(__vita__)
  char user[SCE_SYSTEM_PARAM_USERNAME_MAXSIZE] = {};
  if (sceAppUtilSystemParamGetString(SCE_SYSTEM_PARAM_ID_USERNAME, reinterpret_cast<SceChar8*>(user), sizeof(user)) >=
          0 &&
      user[0])
    name = std::string(user).substr(0, 15);
#endif
  if (name.empty()) {
    auto* profile = REX_KERNEL_STATE()->user_profile();
    name = profile ? profile->name() : "Player";
  }
  REXKRNL_INFO("[live] player name: {}", name);
  return name;
}

uint32_t rating_prop(uint32_t view) {
  auto v = g_columns.find(view);
  if (v == g_columns.end()) return 0;
  auto c = v->second.find(kRatingColumn);
  return c == v->second.end() ? 0 : c->second;
}

int64_t as_int(const Value& v) {
  return v.type == 1 ? int64_t(int32_t(uint32_t(v.raw))) : int64_t(v.raw);
}

// Writes one XUSER_STATS_READ_RESULTS with one view per spec at guest address base (host pointer host).
// rows_for(spec index) gives the rows (and their ranks) of that view. Returns the bytes used, 0 if cap is too small.
struct OutRow {
  uint32_t rank;
  const Row* row;  // nullptr: an empty row for the player (rank 0)
};

size_t results_size(const std::vector<std::pair<uint32_t, std::vector<uint16_t>>>& specs, size_t rows_per_view) {
  size_t s = 8 + 16 * specs.size();
  for (const auto& sp : specs) s += rows_per_view * (48 + 24 * sp.second.size());
  return s;
}

size_t write_results(uint32_t base, uint8_t* host, size_t cap,
                     const std::vector<std::pair<uint32_t, std::vector<uint16_t>>>& specs,
                     const std::vector<std::vector<OutRow>>& rows, const std::vector<uint32_t>& totals) {
  size_t need = 8 + 16 * specs.size();
  for (size_t i = 0; i < specs.size(); i++) need += rows[i].size() * (48 + 24 * specs[i].second.size());
  if (need > cap) return 0;
  std::memset(host, 0, need);
  auto* profile = REX_KERNEL_STATE()->user_profile();
  const uint64_t xuid = profile ? profile->xuid() : 0;
  const std::string name = player_name();

  memory::store_and_swap<uint32_t>(host + 0, uint32_t(specs.size()));
  memory::store_and_swap<uint32_t>(host + 4, base + 8);
  size_t off = 8 + 16 * specs.size();
  for (size_t i = 0; i < specs.size(); i++) {
    uint8_t* view = host + 8 + 16 * i;
    memory::store_and_swap<uint32_t>(view + 0, specs[i].first);
    memory::store_and_swap<uint32_t>(view + 4, totals[i]);
    memory::store_and_swap<uint32_t>(view + 8, uint32_t(rows[i].size()));
    memory::store_and_swap<uint32_t>(view + 12, rows[i].empty() ? 0 : uint32_t(base + off));
    const size_t rows_at = off;
    off += rows[i].size() * 48;
    for (size_t r = 0; r < rows[i].size(); r++) {
      uint8_t* row = host + rows_at + 48 * r;
      const Row* src = rows[i][r].row;
      memory::store_and_swap<uint64_t>(row + 0, xuid);
      memory::store_and_swap<uint32_t>(row + 8, rows[i][r].rank);
      memory::store_and_swap<uint64_t>(row + 16, uint64_t(src ? src->rating : 0));
      std::strncpy(reinterpret_cast<char*>(row + 24), name.c_str(), 15);
      const auto& cols = specs[i].second;
      memory::store_and_swap<uint32_t>(row + 40, uint32_t(cols.size()));
      memory::store_and_swap<uint32_t>(row + 44, cols.empty() ? 0 : uint32_t(base + off));
      for (size_t c = 0; c < cols.size(); c++) {
        uint8_t* col = host + off + 24 * c;
        memory::store_and_swap<uint16_t>(col + 0, cols[c]);
        Value v{1, 0};
        auto vm = g_columns.find(specs[i].first);
        if (src && vm != g_columns.end()) {
          auto pc = vm->second.find(cols[c]);
          if (pc != vm->second.end()) {
            auto pv = src->props.find(pc->second);
            if (pv != src->props.end()) v = pv->second;
          }
        }
        col[8] = v.type;
        if (v.type == 1 || v.type == 5)
          memory::store_and_swap<uint32_t>(col + 16, uint32_t(v.raw));
        else
          memory::store_and_swap<uint64_t>(col + 16, v.raw);
      }
      off += 24 * cols.size();
    }
  }
  return need;
}

std::vector<std::pair<uint32_t, std::vector<uint16_t>>> read_specs(memory::Memory* mem, uint32_t count, uint32_t ptr) {
  std::vector<std::pair<uint32_t, std::vector<uint16_t>>> specs;
  for (uint32_t i = 0; i < count && ptr; i++) {
    auto* sp = mem->TranslateVirtual<uint8_t*>(ptr + i * 136);
    uint32_t view = memory::load_and_swap<uint32_t>(sp);
    uint32_t ncol = std::min<uint32_t>(memory::load_and_swap<uint32_t>(sp + 4), 64);
    std::vector<uint16_t> cols;
    for (uint32_t c = 0; c < ncol; c++) cols.push_back(memory::load_and_swap<uint16_t>(sp + 8 + c * 2));
    specs.push_back({view, cols});
  }
  return specs;
}

// One XamEnumerate answer: the whole XUSER_STATS_READ_RESULTS, written once with guest pointers into the buffer.
class StatsEnumerator : public XEnumerator {
 public:
  StatsEnumerator(KernelState* ks, size_t size, std::vector<std::pair<uint32_t, std::vector<uint16_t>>> specs,
                  uint32_t type, uint64_t pivot, uint32_t num_rows)
      : XEnumerator(ks, 1, size), specs_(std::move(specs)), type_(type), pivot_(pivot), num_rows_(num_rows) {}

  uint32_t WriteItems(uint32_t buffer_ptr, uint8_t* buffer_data, uint32_t* written_count) override {
    if (done_) return X_ERROR_NO_MORE_FILES;
    done_ = true;
    std::lock_guard lock(g_mutex);
    load();
    std::vector<std::vector<OutRow>> rows;
    std::vector<uint32_t> totals;
    for (const auto& sp : specs_) {
      const auto& all = g_views[sp.first];
      // type 1: by rank (pivot = first rank); 0: around the player (pivot = xuid) and 2: by rating - every row is
      // the player's, so both list from the top.
      size_t first = type_ == 1 && pivot_ > 0 ? size_t(pivot_ - 1) : 0;
      std::vector<OutRow> out;
      for (size_t r = first; r < all.size() && out.size() < num_rows_; r++) out.push_back({uint32_t(r + 1), &all[r]});
      rows.push_back(std::move(out));
      totals.push_back(uint32_t(all.size()));
    }
    size_t used = write_results(buffer_ptr, buffer_data, item_size(), specs_, rows, totals);
    if (!used) return X_ERROR_INSUFFICIENT_BUFFER;
    if (written_count) *written_count = 1;
    return X_ERROR_SUCCESS;
  }

 private:
  std::vector<std::pair<uint32_t, std::vector<uint16_t>>> specs_;
  uint32_t type_;
  uint64_t pivot_;
  uint32_t num_rows_;
  bool done_ = false;
};

}  // namespace

bool Enabled() { return REXCVAR_GET(xam_live_signin); }

uint32_t ReadStats(memory::Memory* mem, uint32_t xuids_count, uint32_t specs_count, uint32_t specs_ptr,
                   uint32_t results_size_value, uint32_t results_ptr) {
  std::lock_guard lock(g_mutex);
  load();
  auto specs = read_specs(mem, specs_count, specs_ptr);
  // One row per requested user: the player's best (every row of this store is the player's), rank 0 if none.
  std::vector<std::vector<OutRow>> rows;
  std::vector<uint32_t> totals;
  for (const auto& sp : specs) {
    const auto& all = g_views[sp.first];
    std::vector<OutRow> out;
    for (uint32_t u = 0; u < std::max<uint32_t>(xuids_count, 1); u++)
      out.push_back(all.empty() ? OutRow{0, nullptr} : OutRow{1, &all[0]});
    rows.push_back(std::move(out));
    totals.push_back(uint32_t(all.size()));
  }
  if (!results_ptr) return X_ERROR_INVALID_PARAMETER;
  size_t used = write_results(results_ptr, mem->TranslateVirtual<uint8_t*>(results_ptr), results_size_value, specs,
                              rows, totals);
  if (!used) {
    REXKRNL_WARN("[live] XUserReadStats: {} B is too small", results_size_value);
    return X_ERROR_INSUFFICIENT_BUFFER;
  }
  return X_ERROR_SUCCESS;
}

void WriteStats(memory::Memory* mem, uint32_t num_views, uint32_t views_ptr) {
  std::lock_guard lock(g_mutex);
  load();
  if (num_views > 16) {
    REXKRNL_WARN("[live] XSessionWriteStats: {} views? ignored", num_views);
    return;
  }
  for (uint32_t i = 0; i < num_views && views_ptr; i++) {
    auto* v = mem->TranslateVirtual<uint8_t*>(views_ptr + i * 12);
    const uint32_t view = memory::load_and_swap<uint32_t>(v);
    const uint32_t n = memory::load_and_swap<uint32_t>(v + 4);
    const uint32_t props = memory::load_and_swap<uint32_t>(v + 8);
    Row row;
    row.filetime = now_filetime();
    for (uint32_t k = 0; k < n && k < 64 && props; k++) {
      auto* p = mem->TranslateVirtual<uint8_t*>(props + k * 24);
      Value val;
      val.type = p[8];
      if (val.type == 1 || val.type == 5)
        val.raw = memory::load_and_swap<uint32_t>(p + 16);
      else if (val.type == 2 || val.type == 3 || val.type == 7)
        val.raw = memory::load_and_swap<uint64_t>(p + 16);
      else
        continue;  // strings, binary, context: not kept
      row.props[memory::load_and_swap<uint32_t>(p)] = val;
    }
    auto rp = row.props.find(rating_prop(view));
    if (rp == row.props.end()) {
      REXKRNL_INFO("[live] view {:08X}: no rating property written; row not kept", view);
      continue;
    }
    row.rating = as_int(rp->second);
    auto& rows = g_views[view];
    auto at = std::upper_bound(rows.begin(), rows.end(), row.rating,
                               [](int64_t r, const Row& x) { return r > x.rating; });
    rows.insert(at, row);
    if (rows.size() > kMaxRows) rows.resize(kMaxRows);
  }
  save();
}

uint32_t CreateEnumerator(memory::Memory* mem, uint32_t type, uint64_t pivot, uint32_t num_rows, uint32_t num_specs,
                          uint32_t specs_ptr, uint32_t* buffer_size_out, uint32_t* handle_out) {
  auto specs = read_specs(mem, num_specs, specs_ptr);
  if (specs.empty() || !num_rows) return X_ERROR_INVALID_PARAMETER;
  const size_t size = results_size(specs, num_rows);
  auto e = object_ref<StatsEnumerator>(
      new StatsEnumerator(REX_KERNEL_STATE(), size, std::move(specs), type, pivot, num_rows));
  auto result = e->Initialize(0, 0xFB, 0xB0021, 0, 0);
  if (XFAILED(result)) return result;
  if (buffer_size_out) *buffer_size_out = uint32_t(size);
  if (handle_out) *handle_out = e->handle();
  return X_ERROR_SUCCESS;
}

}  // namespace rex::kernel::xam::leaderboards
