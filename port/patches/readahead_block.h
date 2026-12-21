// bejeweled3-vita (apply_vita_menus.py): read-ahead for the game's big data file. Off: ux0:data/bejeweled3/noreadahead.txt.
// The game loads main.rsb in calls of up to 256 KB; each costs ~20-30 ms on the Vita's card plus ~12 MB/s. Two calls in a row
// make the next one fetch 512 KB ahead, and while the calls stay in order each fetch doubles, up to 2 MB; the calls inside it are
// answered from memory. (2026-12-21: always 2 MB cost ~133 ms where the game asked for 24-262 KB, at mode starts and level changes.)
// One buffer for the whole process, for files of 8 MB or more only (never the save files), thrown away on any write.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>

namespace bj3_readahead {
constexpr size_t kSize = size_t(2) << 20, kMaxCall = size_t(512) << 10, kMinFile = size_t(8) << 20, kFirst = size_t(512) << 10;
struct State {
  std::mutex lock;
  std::unique_ptr<uint8_t[]> data;
  const void* owner = nullptr;
  uint64_t at = 0;
  size_t len = 0;
};
inline State& S() {
  static State s;
  return s;
}
inline bool On() {
  static const bool on = [] {
    std::FILE* f = std::fopen("ux0:data/bejeweled3/noreadahead.txt", "rb");
    if (f) std::fclose(f);
    return f == nullptr;
  }();
  return on;
}
inline void Forget(const void* owner) {
  State& s = S();
  std::lock_guard<std::mutex> hold(s.lock);
  if (s.owner == owner) {
    s.owner = nullptr;
    s.len = 0;
  }
}
// One file handle's part. load(offset, buffer, bytes) reads the file: bytes read, or < 0 for an error.
// True: the whole call was answered. False: the caller reads as before.
struct Handle {
  std::mutex lock;
  uint64_t next = ~uint64_t(0);  // where the last call ended
  size_t want = kFirst;  // the next fetch; grows while the calls stay in order
  template <class Load>
  bool Read(uint64_t file_size, uint64_t offset, void* out, size_t bytes, Load&& load) {
    if (file_size < kMinFile || !bytes || !On()) return false;
    bool follows;
    {
      std::lock_guard<std::mutex> hold(lock);
      follows = offset == next;
      next = offset + bytes;
      if (!follows) want = kFirst;
    }
    if (bytes > kMaxCall || offset + bytes > file_size) return false;
    State& s = S();
    std::lock_guard<std::mutex> hold(s.lock);
    if (s.owner != this || offset < s.at || offset + bytes > s.at + s.len) {
      if (!follows) return false;
      if (!s.data) s.data.reset(new (std::nothrow) uint8_t[kSize]);
      if (!s.data) return false;
      s.owner = nullptr;
      size_t fetch;
      {
        std::lock_guard<std::mutex> hold_want(lock);
        fetch = std::min(kSize, std::max(want, bytes));
        want = std::min(kSize, want * 2);
      }
      const long long got = load(offset, s.data.get(), size_t(std::min<uint64_t>(fetch, file_size - offset)));
      if (got < (long long)(bytes)) return false;
      s.owner = this;
      s.at = offset;
      s.len = size_t(got);
    }
    std::memcpy(out, s.data.get() + (offset - s.at), bytes);
    return true;
  }
  void Forget() { bj3_readahead::Forget(this); }
};
}  // namespace bj3_readahead
