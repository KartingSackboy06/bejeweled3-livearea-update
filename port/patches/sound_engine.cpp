// The game's sound without FMOD, XAudio and the XMA decoder (2026-12-19; port/NATIVE_REWRITE_PLAN.md, "a native sound
// engine in place of FMOD"). Put into the app as src/bejeweled3_sound.cpp by port/patches/apply_vita_sound.py, which also
// makes the 36 C wrappers the game calls FMOD through (8283A4D8-8283AB48) ask Bj3SoundCall first.
//
// Sounds come from sounds.bin next to main.rsb (port/tools/rsb_vita_sounds.py: the player's own files as 4-bit ADPCM plus
// the music module), the music is played by libxmp, and one thread mixes 48 kHz stereo and hands it to the system. Without
// sounds.bin, or with nosnd.txt, FMOD runs as before. PC build: the output goes to the WAV file named by BJ3_SNDWAV.
#include <rex/system/xmemory.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/platform.h>

#include <xmp.h>

#if REX_PLATFORM_VITA
#include <psp2/audioout.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#endif

namespace {

constexpr int kRate = 48000, kGrain = 512, kVoices = 32, kBlock = 256, kBlockBytes = 4 + kBlock / 2;
constexpr uint32_t kOk = 0, kInvalidHandle = 36, kInvalidParam = 37;
constexpr uint32_t kSystemHandle = 0x0B500001, kSoundBase = 0x0B510000, kGroupBase = 0x0B520000, kMusicGroup = 0x0B530001;
constexpr uint32_t kEager = 300 * 1024;  // larger effects (ambient loops) are read when they are played, and given back

uint32_t Load32(uint8_t* base, uint32_t a) {
  uint32_t v;
  std::memcpy(&v, ::rex::memory::GuestPtr(base, a), 4);
  return __builtin_bswap32(v);
}
void Store32(uint8_t* base, uint32_t a, uint32_t v) {
  if (!a) return;
  v = __builtin_bswap32(v);
  std::memcpy(::rex::memory::GuestPtr(base, a), &v, 4);
}
void StoreF(uint8_t* base, uint32_t a, float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  Store32(base, a, u);
}
uint64_t NowUs() {
  return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

struct Entry {  // sounds.bin, 64 bytes
  uint32_t kind, channels, rate, orig_rate, frames, total, offset, bytes;
  uint64_t key;
  uint32_t flags, orig_bytes;
  uint32_t pad[4];
};
static_assert(sizeof(Entry) == 64);
enum : uint32_t { kSame = 1, kPcm = 2 };

struct Data {  // what is in memory of an entry
  uint8_t* p = nullptr;
  uint32_t sounds = 0, voices = 0;  // users
  bool queued = false, ready = false, failed = false;
};
struct Sound {
  bool used = false;
  int entry = -1;  // -1 = not found: silent
  bool music = false;
  float freq = 44100.0f, vol = 1.0f, pan = 0.0f, speed = 1.0f;
  int group = 0;
};
struct Voice {
  bool used = false, music = false, paused = true, loop = false, stopping = false, started = false;
  uint16_t gen = 1;
  int sound = -1, entry = -1, group = 0;
  float vol = 1.0f, pan = 0.0f, freq = 44100.0f;
  uint64_t pos = 0;  // frames, 32.32
  float gl = 0.0f, gr = 0.0f;  // gains at the end of the last block
  int peak = 0;                // sndlog.txt: the loudest sample so far
  uint64_t asked = 0, begun = 0;
  int block = -1;
  uint32_t age = 0;
  int16_t pcm[2][kBlock + 1];
};

std::mutex g_m;  // everything below except the module context, which only the mixer thread touches
std::condition_variable g_load_cv;
std::FILE* g_file = nullptr;
std::vector<Entry> g_entries;
std::vector<Data> g_data;
std::vector<Sound> g_sounds;
std::vector<float> g_groups{1.0f};  // 0 = no group
std::vector<int> g_load;
Voice g_voice[kVoices];
uint32_t g_age = 0;
size_t g_bytes = 0;
// the music: what the game asked for (under g_m) and where the module is
struct {
  int entry = -1, voice = -1;
  int want_order = -1, want_row = -1;
  bool start = false, loop = true;
  uint32_t seq = 0;
  int order = 0, row = 0;
} g_mus;
std::atomic<float> g_chan_vol[64];
std::atomic<uint64_t> g_chan_dirty{0};
std::atomic<float> g_speed{1.0f};
bool g_log = false;  // sndlog.txt: one line per effect when it ends

int32_t g_acc[kGrain * 2];
int16_t g_mus_buf[kGrain * 2], g_out[2][kGrain * 2];

const int16_t kStep[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88,
    97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132,
    7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
int32_t g_diff[89 * 16];   // step index * 16 + nibble -> change of the sample
uint16_t g_next[89 * 16];  // -> next step index * 16

void Tables() {
  static const int move[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
  for (int i = 0; i < 89; ++i) for (int n = 0; n < 16; ++n) {
    const int s = kStep[i], d = (s >> 3) + (n & 4 ? s : 0) + (n & 2 ? s >> 1 : 0) + (n & 1 ? s >> 2 : 0);
    g_diff[i * 16 + n] = n & 8 ? -d : d;
    g_next[i * 16 + n] = uint16_t(std::clamp(i + move[n & 7], 0, 88) * 16);
  }
}

// One block of every channel into v.pcm; the sample after the block (for the interpolation) is the next one's first.
void Decode(Voice& v, const Entry& e, const uint8_t* data, int block) {
  const int blocks = int((e.frames + kBlock - 1) / kBlock), ch = int(e.channels);
  int nb = block + 1;
  if (nb >= blocks) nb = v.loop && e.frames >= e.total ? 0 : -1;
  for (int c = 0; c < ch; ++c) {
    int16_t* o = v.pcm[c];
    if (e.flags & kPcm) {
      const int16_t* s = reinterpret_cast<const int16_t*>(data) + size_t(block) * kBlock * ch + c;
      for (int i = 0; i < kBlock; ++i) o[i] = s[i * ch];
      o[kBlock] = nb < 0 ? 0 : reinterpret_cast<const int16_t*>(data)[size_t(nb) * kBlock * ch + c];
      continue;
    }
    const uint8_t* s = data + (size_t(block) * ch + c) * kBlockBytes;
    int32_t p = int16_t(s[0] | s[1] << 8);
    uint32_t ix = uint32_t(s[2] > 88 ? 88 : s[2]) * 16;
    s += 4;
    for (int i = 0; i < kBlock; i += 2) {
      const uint32_t b = *s++;
      uint32_t k = ix + (b & 15);
      p = std::clamp(p + g_diff[k], -32768, 32767);
      o[i] = int16_t(p);
      k = g_next[k] + (b >> 4);
      p = std::clamp(p + g_diff[k], -32768, 32767);
      o[i + 1] = int16_t(p);
      ix = g_next[k];
    }
    if (nb < 0) { o[kBlock] = 0; continue; }
    const uint8_t* t = data + (size_t(nb) * ch + c) * kBlockBytes;
    o[kBlock] = int16_t(t[0] | t[1] << 8);
  }
  v.block = block;
}

// Adds kGrain frames of a voice. Returns false when the sound is over. Called with g_m held.
bool MixVoice(Voice& v, int32_t* acc) {
  const Entry& e = g_entries[v.entry];
  const uint8_t* data = g_data[v.entry].p;
  const bool off = v.paused || v.stopping;
  float tl = 0.0f, tr = 0.0f;
  if (!off) {
    const float g = v.vol * g_groups[v.group];
    if (e.channels == 2 || (e.flags & kSame)) {  // FMOD: a stereo sound's pan is a balance
      tl = v.pan > 0 ? g * (1.0f - v.pan) : g;
      tr = v.pan < 0 ? g * (1.0f + v.pan) : g;
    } else {  // and a mono sound's keeps the power
      const float a = (v.pan + 1.0f) * 0.78539816f;
      tl = g * std::cos(a);
      tr = g * std::sin(a);
    }
  }
  if (!v.started) {
    if (off) return !v.stopping;
    v.started = true;
    if (g_log) v.begun = NowUs();
    v.gl = tl, v.gr = tr;
  }
  if (off && v.gl == 0.0f && v.gr == 0.0f) return !v.stopping;
  const int32_t l1 = int32_t(tl * 65536.0f), r1 = int32_t(tr * 65536.0f);
  int32_t l = int32_t(v.gl * 65536.0f), r = int32_t(v.gr * 65536.0f);
  const int32_t dl = (l1 - l) / kGrain, dr = (r1 - r) / kGrain;
  v.gl = tl, v.gr = tr;
  const double ratio = double(v.freq) / e.orig_rate * e.rate / kRate;
  const uint64_t step = uint64_t(std::clamp(ratio, 0.0, 64.0) * 4294967296.0);
  const bool stereo = e.channels == 2;
  int n = kGrain;
  while (n > 0) {
    uint32_t at = uint32_t(v.pos >> 32);
    if (at >= e.total) {
      if (!v.loop || !e.total) return false;
      v.pos -= uint64_t(e.total) << 32;
      continue;
    }
    uint32_t end = e.total;
    const bool silent = at >= e.frames;
    if (!silent) {
      const int b = int(at / kBlock);
      if (b != v.block) Decode(v, e, data, b);
      end = std::min<uint32_t>(e.frames, uint32_t(b + 1) * kBlock);
    }
    // frames until the position leaves [at, end)
    const uint64_t room = (uint64_t(end) << 32) - v.pos;
    const int m = step ? int(std::min<uint64_t>(uint64_t(n), (room + step - 1) / step)) : n;
    if (silent) {
      v.pos += step * m;
      l += dl * m, r += dr * m;
    } else {
      uint32_t i = (at % kBlock) << 16 | uint32_t(v.pos >> 16 & 0xFFFF);
      const uint32_t s16 = uint32_t(step >> 16);
      if (g_log) v.peak = std::max(v.peak, int(std::abs(int(v.pcm[0][at % kBlock])) * std::max(tl, tr)));
      const int16_t *a = v.pcm[0], *b = v.pcm[1];
      if (stereo) {
        for (int k = 0; k < m; ++k, i += s16, l += dl, r += dr) {
          const uint32_t x = std::min<uint32_t>(i >> 16, kBlock - 1);
          const int32_t f = int32_t(i & 0xFFFF) >> 1;
          const int32_t sa = a[x] + ((a[x + 1] - a[x]) * f >> 15), sb = b[x] + ((b[x + 1] - b[x]) * f >> 15);
          acc[0] += sa * (l >> 4) >> 8;  // 4 fraction bits are kept in the sum
          acc[1] += sb * (r >> 4) >> 8;
          acc += 2;
        }
      } else {
        for (int k = 0; k < m; ++k, i += s16, l += dl, r += dr) {
          const uint32_t x = std::min<uint32_t>(i >> 16, kBlock - 1);
          const int32_t f = int32_t(i & 0xFFFF) >> 1;
          const int32_t sa = a[x] + ((a[x + 1] - a[x]) * f >> 15);
          acc[0] += sa * (l >> 4) >> 8;
          acc[1] += sa * (r >> 4) >> 8;
          acc += 2;
        }
      }
      v.pos += step * m;
      n -= m;
      continue;
    }
    acc += 2 * m;
    n -= m;
  }
  return !(v.stopping);
}

uint8_t* AllocData(size_t n) {
#if REX_PLATFORM_VITA
  // not from newlib's heap, which has a fixed size the renderer needs
  if (n >= 64 * 1024) {
    const SceUID id = sceKernelAllocMemBlock("bj3_sound", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, (n + 64 + 4095) & ~size_t(4095), nullptr);
    void* p = nullptr;
    if (id >= 0 && sceKernelGetMemBlockBase(id, &p) >= 0 && p) {
      std::memcpy(p, &id, sizeof id);
      static_cast<uint32_t*>(p)[1] = 1;
      return static_cast<uint8_t*>(p) + 64;
    }
  }
#endif
  auto* p = static_cast<uint8_t*>(std::malloc(n + 64));
  if (!p) return nullptr;
  std::memset(p, 0, 64);
  return p + 64;
}
void FreeData(uint8_t* p) {
  if (!p) return;
  p -= 64;
#if REX_PLATFORM_VITA
  if (reinterpret_cast<uint32_t*>(p)[1] == 1) {
    SceUID id;
    std::memcpy(&id, p, sizeof id);
    sceKernelFreeMemBlock(id);
    return;
  }
#endif
  std::free(p);
}

void Queue(int entry, bool first) {  // with g_m held
  Data& d = g_data[entry];
  if (d.ready || d.queued || d.failed) return;
  d.queued = true;
  if (first) g_load.insert(g_load.begin(), entry); else g_load.push_back(entry);
  g_load_cv.notify_one();
}
void MaybeDrop(int entry) {  // with g_m held
  if (entry < 0) return;
  Data& d = g_data[entry];
  if (!d.ready || d.voices || (d.sounds && g_entries[entry].bytes <= kEager)) return;
  FreeData(d.p);
  g_bytes -= g_entries[entry].bytes;
  d.p = nullptr;
  d.ready = false;
}

void EndVoice(Voice& v) {  // with g_m held
  if (!v.used) return;
  v.used = false;
  v.gen = uint16_t(v.gen + 1) ? uint16_t(v.gen + 1) : 1;
  if (g_log && !v.music)
    REXLOG_INFO("[sndlog] entry {} asked {} ms ago, began after {} ms, played {} of {} frames, volume {:.2f} group {} {:.2f} pan {:.2f} "
                "{:.0f} Hz{}, peak {}", v.entry, (NowUs() - v.asked) / 1000, v.begun ? int64_t(v.begun - v.asked) / 1000 : -1,
                uint32_t(v.pos >> 32), v.entry >= 0 ? g_entries[v.entry].total : 0, v.vol, v.group, g_groups[v.group], v.pan, v.freq,
                v.loop ? " loop" : "", v.peak);
  if (v.music) {
    if (g_mus.voice == int(&v - g_voice)) g_mus.voice = -1;
  } else if (v.entry >= 0) {
    --g_data[v.entry].voices;
    MaybeDrop(v.entry);
  }
}

// ---- reading ----
std::mutex g_file_m;
bool ReadAt(uint32_t offset, void* to, size_t n) {
  std::lock_guard<std::mutex> lock(g_file_m);
  return std::fseek(g_file, long(offset), SEEK_SET) == 0 && std::fread(to, 1, n, g_file) == n;
}

void LoaderThread() {
#if REX_PLATFORM_VITA
  sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_1 | SCE_KERNEL_CPU_MASK_USER_2);
  sceKernelChangeThreadPriority(0, 120);
#endif
  uint64_t t0 = 0;
  int count = 0;
  for (;;) {
    int entry;
    {
      std::unique_lock<std::mutex> lock(g_m);
      if (g_load.empty() && count) {
        REXLOG_INFO("[sound] {} sounds read in {} ms, {} KB in memory", count, (NowUs() - t0) / 1000, g_bytes / 1024);
        count = 0;
      }
      g_load_cv.wait(lock, [] { return !g_load.empty(); });
      entry = g_load.front();
      g_load.erase(g_load.begin());
    }
    if (!count++) t0 = NowUs();
    const Entry& e = g_entries[entry];
    uint8_t* p = AllocData(e.bytes);
    const bool ok = p && ReadAt(e.offset, p, e.bytes);
    if (!ok) {
      REXLOG_INFO("[sound] entry {} ({} KB) not loaded: {}", entry, e.bytes / 1024, p ? "read error" : "no memory");
      FreeData(p);
    }
    std::lock_guard<std::mutex> lock(g_m);
    Data& d = g_data[entry];
    d.queued = false;
    if (!ok) { d.failed = true; continue; }
    d.p = p;
    d.ready = true;
    g_bytes += e.bytes;
    MaybeDrop(entry);
  }
}

// The module through a buffer: libxmp reads it in small pieces.
struct ModuleFile {
  uint32_t offset, size, pos = 0, have_at = 0, have = 0;
  uint8_t buf[65536];
};
unsigned long ModRead(void* dst, unsigned long len, unsigned long nmemb, void* priv) {
  auto& f = *static_cast<ModuleFile*>(priv);
  auto* o = static_cast<uint8_t*>(dst);
  size_t want = std::min<size_t>(size_t(len) * nmemb, f.size - f.pos), done = 0;
  while (done < want) {
    if (f.pos < f.have_at || f.pos >= f.have_at + f.have) {
      if (want - done >= sizeof f.buf) {
        if (!ReadAt(f.offset + f.pos, o + done, want - done)) break;
        f.pos += uint32_t(want - done);
        done = want;
        break;
      }
      f.have_at = f.pos;
      f.have = std::min<uint32_t>(sizeof f.buf, f.size - f.pos);
      if (!ReadAt(f.offset + f.pos, f.buf, f.have)) { f.have = 0; break; }
    }
    const size_t n = std::min<size_t>(want - done, f.have_at + f.have - f.pos);
    std::memcpy(o + done, f.buf + (f.pos - f.have_at), n);
    done += n;
    f.pos += uint32_t(n);
  }
  return len ? done / len : 0;
}
int ModSeek(void* priv, long off, int whence) {
  auto& f = *static_cast<ModuleFile*>(priv);
  const int64_t p = off + (whence == SEEK_CUR ? int64_t(f.pos) : whence == SEEK_END ? int64_t(f.size) : 0);
  if (p < 0 || p > int64_t(f.size)) return -1;
  f.pos = uint32_t(p);
  return 0;
}
long ModTell(void* priv) { return long(static_cast<ModuleFile*>(priv)->pos); }

std::atomic<xmp_context> g_xmp{nullptr};
std::atomic<int> g_mod_entry{-1};
void ModuleThread() {
#if REX_PLATFORM_VITA
  sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_1 | SCE_KERNEL_CPU_MASK_USER_2);
  sceKernelChangeThreadPriority(0, 110);
#endif
  const Entry& e = g_entries[g_mod_entry];
  const uint64_t t0 = NowUs();
  auto f = std::make_unique<ModuleFile>();
  f->offset = e.offset;
  f->size = e.bytes;
  xmp_callbacks cb{ModRead, ModSeek, ModTell, nullptr};
  xmp_context c = xmp_create_context();
  const int rc = c ? xmp_load_module_from_callbacks(c, f.get(), cb) : -1;
  if (rc) {
    REXLOG_INFO("[sound] the music module was not loaded: {}", rc);
    if (c) xmp_free_context(c);
    return;
  }
  xmp_module_info mi;
  xmp_get_module_info(c, &mi);
  REXLOG_INFO("[sound] music: {} patterns, {} orders, {} pieces, loaded in {} ms", mi.mod->pat, mi.mod->len, mi.num_sequences,
              (NowUs() - t0) / 1000);
  g_xmp = c;
}

// ---- the mixer thread ----
// Levels: FMOD's effects reached the output times 0.586 (the 5.1 fold), its module about a third as loud as libxmp's.
// sndgain.txt ("<all> <music>") replaces them for a test.
float g_gain = 0.7f, g_mus_gain = 0.43f;
float g_mus_gl = 0.0f, g_mus_gr = 0.0f;
bool g_xmp_on = false;
int g_xmp_loop = 0;

void RenderMusic(int32_t* acc) {
  xmp_context c = g_xmp;
  if (!c) return;
  float tl = 0.0f, tr = 0.0f;
  bool run = false, start = false, loop = true, stop = false;
  int order = -1, row = -1;
  uint32_t seq;
  {
    std::lock_guard<std::mutex> lock(g_m);
    seq = g_mus.seq;
    if (g_mus.voice >= 0) {
      Voice& v = g_voice[g_mus.voice];
      stop = v.stopping;
      loop = v.loop;
      if (!v.paused && !v.stopping) {
        const float g = v.vol * g_groups[v.group] * g_mus_gain;
        tl = v.pan > 0 ? g * (1.0f - v.pan) : g;
        tr = v.pan < 0 ? g * (1.0f + v.pan) : g;
        run = true;
        start = g_mus.start;
        order = g_mus.want_order, row = g_mus.want_row;
        g_mus.start = false;
        g_mus.want_order = g_mus.want_row = -1;
      }
    }
  }
  if (start) {
    if (g_xmp_on) xmp_end_player(c);
    g_xmp_on = xmp_start_player(c, kRate, 0) == 0;
    xmp_set_player(c, XMP_PLAYER_INTERP, XMP_INTERP_LINEAR);
    xmp_set_player(c, XMP_PLAYER_MIX, 100);
    xmp_set_player(c, XMP_PLAYER_AMP, 0);
    g_chan_dirty = ~0ull;
    g_mus_gl = tl, g_mus_gr = tr;
  }
  if (g_xmp_on && (run || g_mus_gl != 0.0f || g_mus_gr != 0.0f)) {
    if (order >= 0) xmp_set_position(c, order);
    if (row >= 0) xmp_set_row(c, row);
    if (uint64_t dirty = g_chan_dirty.exchange(0)) {
      for (int i = 0; i < 64; ++i) if (dirty >> i & 1) xmp_channel_vol(c, i, int(std::lround(g_chan_vol[i] * 100.0f)));
      const float s = g_speed;
      if (s > 0.01f) xmp_set_tempo_factor(c, 1.0 / s);
    }
    std::memset(g_mus_buf, 0, sizeof g_mus_buf);
    const int rc = xmp_play_buffer(c, g_mus_buf, sizeof g_mus_buf, loop ? 0 : 1);
    const int32_t l1 = int32_t(tl * 65536.0f), r1 = int32_t(tr * 65536.0f);
    int32_t l = int32_t(g_mus_gl * 65536.0f), r = int32_t(g_mus_gr * 65536.0f);
    const int32_t dl = (l1 - l) / kGrain, dr = (r1 - r) / kGrain;
    for (int i = 0; i < kGrain; ++i, l += dl, r += dr) {
      acc[2 * i] += g_mus_buf[2 * i] * (l >> 5) >> 7;
      acc[2 * i + 1] += g_mus_buf[2 * i + 1] * (r >> 5) >> 7;
    }
    g_mus_gl = tl, g_mus_gr = tr;
    xmp_frame_info fi;
    xmp_get_frame_info(c, &fi);
    std::lock_guard<std::mutex> lock(g_m);
    if (g_mus.seq == seq && g_mus.voice >= 0) {
      g_mus.order = fi.pos, g_mus.row = fi.row;
      if (rc < 0 && run) EndVoice(g_voice[g_mus.voice]);  // a piece that plays once is over
    }
  }
  if (stop) {
    std::lock_guard<std::mutex> lock(g_m);
    if (g_mus.seq == seq && g_mus.voice >= 0 && g_voice[g_mus.voice].stopping) EndVoice(g_voice[g_mus.voice]);
  }
}

std::atomic<uint64_t> g_busy_us{0}, g_busy_max{0}, g_blocks{0}, g_late{0};

void MixBlock(int16_t* out) {
  const uint64_t t0 = NowUs();
  std::memset(g_acc, 0, sizeof g_acc);
  RenderMusic(g_acc);
  {
    std::lock_guard<std::mutex> lock(g_m);
    for (Voice& v : g_voice) {
      if (!v.used || v.music) continue;
      if (v.entry < 0 || g_data[v.entry].failed) { if (!v.paused || v.stopping) EndVoice(v); continue; }
      if (!g_data[v.entry].ready) { if (v.stopping) EndVoice(v); continue; }  // starts as soon as it is read
      if (!MixVoice(v, g_acc)) EndVoice(v);
    }
  }
  const int32_t all = int32_t(g_gain * 256.0f);
  for (int i = 0; i < kGrain * 2; ++i) out[i] = int16_t(std::clamp((g_acc[i] * all + 2048) >> 12, -32768, 32767));
  const uint64_t us = NowUs() - t0;
  g_busy_us += us;
  if (us > g_busy_max) g_busy_max = us;
  ++g_blocks;
}

void Report() {
  static uint64_t last = NowUs();
  const uint64_t now = NowUs();
  if (now - last < 10'000'000) return;
  const uint64_t n = g_blocks.exchange(0), busy = g_busy_us.exchange(0), worst = g_busy_max.exchange(0), late = g_late.exchange(0);
  int voices = 0;
  size_t kb;
  {
    std::lock_guard<std::mutex> lock(g_m);
    for (const Voice& v : g_voice) voices += v.used;
    kb = g_bytes / 1024;
  }
  REXLOG_INFO("[sound] {:.1f} s: {} blocks, {} late, mixing {:.1f} % of a core, longest {:.2f} ms; {} voices, {} KB, order {} row {}",
              (now - last) / 1e6, n, late, busy * 100.0 / (now - last), worst / 1e3, voices, kb, g_mus.order, g_mus.row);
  last = now;
}

void MixerThread() {
#if REX_PLATFORM_VITA
  sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_1 | SCE_KERNEL_CPU_MASK_USER_2);
  sceKernelChangeThreadPriority(0, 65);
  const int port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, kGrain, kRate, SCE_AUDIO_OUT_MODE_STEREO);
  if (port < 0) {
    REXLOG_INFO("[sound] sceAudioOutOpenPort failed: {:08X}", uint32_t(port));
    return;
  }
  uint64_t last = NowUs();
  for (int k = 0;; k ^= 1) {
    MixBlock(g_out[k]);
    sceAudioOutOutput(port, g_out[k]);  // waits until the block before this one has been taken
    const uint64_t now = NowUs();
    if (now - last > 2 * 1'000'000ull * kGrain / kRate) ++g_late;  // longer than the block that was queued: a gap
    last = now;
    Report();
  }
#else
  std::FILE* wav = nullptr;
  if (const char* name = std::getenv("BJ3_SNDWAV")) wav = std::fopen(name, "wb");
  uint32_t bytes = 0;
  auto header = [&] {
    uint32_t h[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746D66, 16, 0x00020001, kRate, kRate * 4, 0x00100004, 0x61746164, bytes};
    std::fseek(wav, 0, SEEK_SET);
    std::fwrite(h, 1, 44, wav);
    std::fseek(wav, 0, SEEK_END);
  };
  if (wav) header();
  auto next = std::chrono::steady_clock::now();
  for (int k = 0;; k = (k + 1) & 127) {
    MixBlock(g_out[0]);
    if (wav) {
      std::fwrite(g_out[0], 1, sizeof g_out[0], wav);
      bytes += sizeof g_out[0];
      if (!k) header(), std::fflush(wav);
    }
    Report();
    next += std::chrono::nanoseconds(1'000'000'000ll * kGrain / kRate);
    std::this_thread::sleep_until(next);
  }
#endif
}

// ---- start ----
bool Open() {
  std::string name = "ux0:data/bejeweled3/game_root/sounds.bin";
#if !REX_PLATFORM_VITA
  const char* env = std::getenv("BJ3_SOUNDS");
  if (!env) return false;
  name = env;
#endif
  if (std::FILE* off = std::fopen("ux0:data/bejeweled3/nosnd.txt", "rb")) { std::fclose(off); return false; }
  if (std::FILE* f = std::fopen("ux0:data/bejeweled3/sndlog.txt", "rb")) { std::fclose(f); g_log = true; }
  g_file = std::fopen(name.c_str(), "rb");
  if (!g_file) return false;
  uint32_t h[4] = {};
  if (std::fread(h, 1, 16, g_file) != 16 || h[0] != 0x53334A42 || h[1] != 1 || !h[2] || h[2] > 4096) {
    REXLOG_INFO("[sound] {} is not usable: the game's own sound code runs", name);
    std::fclose(g_file);
    g_file = nullptr;
    return false;
  }
  g_entries.resize(h[2]);
  if (std::fread(g_entries.data(), 64, h[2], g_file) != h[2]) { std::fclose(g_file); g_file = nullptr; return false; }
  std::setvbuf(g_file, nullptr, _IONBF, 0);  // whole sounds are read at once
  g_data.resize(h[2]);
  for (auto& v : g_chan_vol) v = 1.0f;
  Tables();
  for (size_t i = 0; i < g_entries.size(); ++i) if (g_entries[i].kind == 2) { g_mod_entry = int(i); break; }
  if (std::FILE* f = std::fopen("ux0:data/bejeweled3/sndgain.txt", "rb")) {
    float a = 0.0f, m = 0.0f;
    if (std::fscanf(f, "%f %f", &a, &m) == 2) g_gain = std::clamp(a, 0.0f, 2.0f), g_mus_gain = std::clamp(m, 0.0f, 4.0f);
    std::fclose(f);
  }
  REXLOG_INFO("[sound] native engine: {} sounds, module {}, levels {:.2f} {:.2f}", g_entries.size(), int(g_mod_entry), g_gain, g_mus_gain);
  std::thread(LoaderThread).detach();
  if (g_mod_entry >= 0) std::thread(ModuleThread).detach();
  std::thread(MixerThread).detach();
  return true;
}
bool On() {
  static const bool on = Open();
  return on;
}

int FindEntry(const uint8_t* d, uint32_t size) {
  uint32_t w[2];
  std::memcpy(w, d, 8);
  if (w[0] == 0x73334A42) return w[1] < g_entries.size() ? int(w[1]) : -1;  // "BJ3s": the marker
  uint64_t h = 0xcbf29ce484222325ull;  // an original file
  for (uint32_t i = 0; i < std::min<uint32_t>(size, 4096); ++i) h = (h ^ d[i]) * 0x100000001b3ull;
  for (size_t i = 0; i < g_entries.size(); ++i) if (g_entries[i].key == h && (!size || g_entries[i].orig_bytes == size)) return int(i);
  return -1;
}

Sound* GetSound(uint32_t h) {
  const uint32_t i = h - kSoundBase;
  return i < g_sounds.size() && g_sounds[i].used ? &g_sounds[i] : nullptr;
}
uint32_t VoiceHandle(const Voice& v) { return 0x10000000u | uint32_t(&v - g_voice) << 16 | v.gen; }
Voice* GetVoice(uint32_t h) {
  const uint32_t i = h >> 16 & 0xFFF;
  if (h >> 28 != 1 || i >= kVoices) return nullptr;
  Voice& v = g_voice[i];
  return v.used && !v.stopping && v.gen == uint16_t(h) ? &v : nullptr;
}
int GroupIndex(uint32_t h) {
  const uint32_t i = h - kGroupBase;
  return i < g_groups.size() ? int(i) : -1;
}

uint32_t CreateSound(uint8_t* base, uint32_t data, uint32_t exinfo, uint32_t out, bool music) {
  const uint32_t size = exinfo ? Load32(base, exinfo + 4) : 0;
  const int entry = data ? FindEntry(::rex::memory::GuestPtr(base, data), size) : -1;
  if (entry < 0) REXLOG_INFO("[sound] a sound of {} bytes is not in sounds.bin: silent", size);
  std::lock_guard<std::mutex> lock(g_m);
  size_t i = 0;
  while (i < g_sounds.size() && g_sounds[i].used) ++i;
  if (i == g_sounds.size()) g_sounds.emplace_back();
  Sound& s = g_sounds[i];
  s = Sound{};
  s.used = true;
  s.entry = entry;
  s.music = music;
  if (entry >= 0 && !music) {
    const Entry& e = g_entries[entry];
    s.freq = float(e.orig_rate);
    ++g_data[entry].sounds;
    if (e.bytes <= kEager) Queue(entry, false);
  }
  Store32(base, out, uint32_t(kSoundBase + i));
  return kOk;
}

uint32_t PlaySound(uint8_t* base, uint32_t sound, bool paused, uint32_t out) {
  std::lock_guard<std::mutex> lock(g_m);
  Sound* s = GetSound(sound);
  if (!s) return kInvalidHandle;
  if (s->music && g_mus.voice >= 0) EndVoice(g_voice[g_mus.voice]);
  Voice* v = nullptr;
  for (Voice& x : g_voice) if (!x.used) { v = &x; break; }
  if (!v) {  // all in use: the oldest effect ends, loops last
    for (Voice& x : g_voice) {
      if (x.music) continue;
      if (!v || (x.loop != v->loop ? v->loop : x.age < v->age)) v = &x;
    }
    if (!v) return kInvalidHandle;
    EndVoice(*v);
  }
  const uint16_t gen = v->gen;
  *v = Voice{};
  v->gen = gen;
  v->used = true;
  v->music = s->music;
  v->loop = s->music;
  v->paused = paused;
  v->sound = int(s - g_sounds.data());
  v->entry = s->entry;
  v->group = s->group;
  v->vol = s->vol, v->pan = s->pan, v->freq = s->freq;
  v->age = ++g_age;
  if (g_log) v->asked = NowUs();
  if (s->music) {
    g_mus.voice = int(v - g_voice);
    g_mus.start = true;
    g_mus.want_order = g_mus.want_row = -1;
    g_mus.order = g_mus.row = 0;
    ++g_mus.seq;
  } else if (s->entry >= 0) {
    ++g_data[s->entry].voices;
    Queue(s->entry, true);
  }
  Store32(base, out, VoiceHandle(*v));
  return kOk;
}

}  // namespace

// True = done here (the result is in r3); false = the game's own FMOD code runs.
bool Bj3SoundCall(uint32_t fn, PPCContext& __restrict ctx, uint8_t* base) {
  if (!On()) return false;
  const uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
  const float f1 = float(ctx.f1.f64);
  uint32_t rc = kOk;
  auto voice = [&](auto&& use) {
    std::lock_guard<std::mutex> lock(g_m);
    if (Voice* v = GetVoice(a)) use(*v); else rc = a ? kInvalidHandle : kInvalidParam;
  };
  switch (fn) {
    case 0x8254DEF0:  // the sound system's start: XAudio2, its mastering voice and FMOD's System are not made at all
      Store32(base, a + 8, kSystemHandle);
      rc = 1;
      break;
    case 0x8283A4D8: Store32(base, a, kSystemHandle); break;
    case 0x8283A710: rc = CreateSound(base, b, ctx.r6.u32, ctx.r7.u32, false); break;
    case 0x8283A770: rc = CreateSound(base, b, ctx.r6.u32, ctx.r7.u32, true); break;
    case 0x8283A7D0: Store32(base, ctx.r5.u32, kMusicGroup); break;
    case 0x8283A830: {
      std::lock_guard<std::mutex> lock(g_m);
      g_groups.push_back(1.0f);
      Store32(base, ctx.r5.u32, uint32_t(kGroupBase + g_groups.size() - 1));
      break;
    }
    case 0x8283A890: rc = PlaySound(base, ctx.r5.u32, (ctx.r6.u32 & 0xFF) != 0, ctx.r7.u32); break;
    case 0x8283A8F8: {  // Sound_Release
      std::lock_guard<std::mutex> lock(g_m);
      Sound* s = GetSound(a);
      if (!s) { rc = kInvalidHandle; break; }
      for (Voice& v : g_voice) if (v.used && v.sound == int(s - g_sounds.data())) EndVoice(v);
      s->used = false;
      if (s->entry >= 0 && !s->music) --g_data[s->entry].sounds, MaybeDrop(s->entry);
      break;
    }
    case 0x8283A910: {  // Sound_SetDefaults(frequency, volume, pan, priority)
      std::lock_guard<std::mutex> lock(g_m);
      Sound* s = GetSound(a);
      if (!s) { rc = kInvalidHandle; break; }
      s->freq = f1, s->vol = std::clamp(float(ctx.f2.f64), 0.0f, 1.0f), s->pan = std::clamp(float(ctx.f3.f64), -1.0f, 1.0f);
      break;
    }
    case 0x8283A928: {  // Sound_SetSoundGroup
      std::lock_guard<std::mutex> lock(g_m);
      Sound* s = GetSound(a);
      const int g = GroupIndex(b);
      if (!s || g < 0) { rc = kInvalidHandle; break; }
      s->group = g;
      for (Voice& v : g_voice) if (v.used && v.sound == int(s - g_sounds.data())) v.group = g;
      break;
    }
    case 0x8283A940:  // Sound_SetMusicChannelVolume: ~6,000 calls a second, nearly always the value it has
      if (b < 64 && g_chan_vol[b].load(std::memory_order_relaxed) != f1) {
        g_chan_vol[b] = f1;
        g_chan_dirty |= 1ull << b;
      }
      break;
    case 0x8283A958:  // the game counts the channels by asking until the first error (FMOD: 64)
      if (b < 64) StoreF(base, ctx.r5.u32, g_chan_vol[b]); else rc = kInvalidParam;
      break;
    case 0x8283A970:
      if (g_speed != f1) g_speed = f1, g_chan_dirty |= 1;
      break;
    case 0x8283A988: StoreF(base, b, g_speed); break;
    case 0x8283A9A0:  // Channel_Stop: fades within a block, the handle is dead at once
      voice([](Voice& v) { v.stopping = true; if (v.music) ++g_mus.seq; });
      break;
    case 0x8283A9B8: voice([&](Voice& v) { v.paused = (b & 0xFF) != 0; }); break;
    case 0x8283A9D8: voice([&](Voice& v) { v.vol = std::clamp(f1, 0.0f, 1.0f); }); break;
    case 0x8283A9F0: voice([&](Voice& v) { StoreF(base, b, v.vol); }); break;
    case 0x8283AA08: voice([&](Voice& v) { v.freq = f1; }); break;
    case 0x8283AA20: voice([&](Voice& v) { v.pan = std::clamp(f1, -1.0f, 1.0f); }); break;
    case 0x8283AA50:  // Channel_SetPosition
      voice([&](Voice& v) {
        const uint32_t unit = ctx.r5.u32;
        if (v.music) {
          if (unit == 0x100) g_mus.want_order = g_mus.order = int(b), g_mus.want_row = -1, g_mus.row = 0;
          if (unit == 0x200) g_mus.want_row = g_mus.row = int(b);
          ++g_mus.seq;
        } else if (v.entry >= 0) {
          const Entry& e = g_entries[v.entry];
          const uint64_t at = unit == 1 ? uint64_t(b) * e.rate / 1000 : b;
          v.pos = std::min<uint64_t>(at, e.total) << 32;
          v.block = -1;
        }
      });
      break;
    case 0x8283AA68:  // Channel_GetPosition
      voice([&](Voice& v) {
        const uint32_t unit = ctx.r5.u32;
        uint32_t x = 0;
        if (v.music) x = uint32_t(unit == 0x100 ? g_mus.order : unit == 0x200 ? g_mus.row : 0);
        else if (v.entry >= 0) x = uint32_t(unit == 1 ? (v.pos >> 32) * 1000 / g_entries[v.entry].rate : v.pos >> 32);
        Store32(base, b, x);
      });
      break;
    case 0x8283AA98:
      Store32(base, b, 0);
      voice([&](Voice&) { Store32(base, b, 1); });
      break;
    case 0x8283AB00: voice([&](Voice& v) { v.loop = (b & 6) != 0; }); break;
    case 0x8283AB18: voice([&](Voice& v) { v.loop = int32_t(b) != 0; }); break;
    case 0x8283AB30: case 0x8283AB48: {
      std::lock_guard<std::mutex> lock(g_m);
      const int g = GroupIndex(a);
      if (g < 0) { rc = kInvalidHandle; break; }
      if (fn == 0x8283AB30) g_groups[g] = std::clamp(f1, 0.0f, 1.0f); else StoreF(base, b, g_groups[g]);
      break;
    }
    default: break;  // System_Init, Update, channel priority and group: nothing to do
  }
  ctx.r3.u64 = rc;
  return true;
}
