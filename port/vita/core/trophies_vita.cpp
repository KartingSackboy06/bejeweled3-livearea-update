// Xbox 360 achievements as PS Vita trophies (2026-12-16).
//
// The game's achievements (names, descriptions, icons) are in its own XDBF, so the trophy pack is never shipped:
// on first run it is built here from the player's game files and written to
//   ux0:app/<TITLEID>/sce_sys/trophy/<COMMID>_00/TROPHY.TRP   (= app0:sce_sys/trophy/..., where sceNpTrophy looks)
// The pack is unsigned and unencrypted; the system accepts it with Rinnegatamante's NoTrpDrm plugin (*main in
// ur0:tai/config.txt). Without the plugin CreateContext fails and the game runs as before (unlocks still go to the
// SDK's own achievements file).
//
// Unlocks: every achievement the SDK records (KernelState achievement manager) is queued to a worker thread that
// calls sceNpTrophyUnlockTrophy (it does file I/O and shows the system pop-up; never on the game thread). At start the
// achievements already unlocked in earlier sessions are queued too, so trophies catch up.
//
// TROPHY.TRP (big-endian): header 0x40 {magic DC A2 4D 00, version 3, u64 file size, u32 count, u32 entry size 0x40,
// u32 dev flag 1, sha1[20] of the whole file with this field zeroed, pad}, then count entries of 0x40 {name[32],
// u64 offset, u64 size, u32 0, pad[12]}, then the files, 16-byte aligned. TROPCONF.SFM / TROP.SFM are plain XML.
// Trophy ids: 000 the platinum, 001.. the achievements in id order. Once a Vita has registered the set, these must
// not change (a changed pack needs a new communication id).
// (Layout: Vita3K np/trophy/trp_parser.cpp and RPCS3 Loader/TRP.h.)

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <psp2/appmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/sysmodule.h>
#include <zlib.h>

#include <filesystem>

#include <fmt/format.h>
#include <rex/runtime.h>
#include <rex/system/xam/content_manager.h>

#include <rex/system/kernel_state.h>
#include <rex/system/util/xdbf_utils.h>
#include <rex/ui/image_decode.h>

extern "C" {
// SceNpTrophy (libSceNpTrophy_stub; VitaSDK has no header for it).
typedef struct {
  char data[9];
  char term;
  uint8_t num;
  char dummy;
} RexNpCommunicationId;
typedef struct {
  uint8_t data[160];
} RexNpCommunicationSignature;
int sceNpTrophyInit(void* opt);
int sceNpTrophyCreateContext(int* context, const RexNpCommunicationId* comm_id,
                             const RexNpCommunicationSignature* comm_sign, uint64_t options);
int sceNpTrophyCreateHandle(int* handle);
int sceNpTrophyUnlockTrophy(int context, int handle, int trophy_id, int* platinum_id);
}

namespace {

// A communication id of our own (no real title uses NPWR9xxxx). Changing it makes a new trophy set.
constexpr char kCommId[] = "NPWR93330";
constexpr char kFallbackTitleId[] = "BJWL00003";
// Bump when the pack's contents change (rebuilt at the next start). A Vita that registered an older set keeps it: once
// on hardware, change the communication id instead.
constexpr char kPackVersion[] = "5";  // 5: transparent icons

// The game's 20 badges, in its own order (BADGES.TXT thresholds; the profile blob keeps their levels in this order).
// Two are left out: they are earned with an achievement (Ice Breaker's x5 Column Combo = Cold Feat, Heroes Welcome's
// finished Quest = Relics Revealed). Trophies 013.. in this table's order, group 001, earned at the badge's bronze
// level (elite badges have one level).
struct BadgeDef {
  int index;              // in the game's badge list (BADGES.TXT order)
  const char* art;        // BADGES_BIG_<art>_720 group of main.rsb
  const char* name;
  const char* how;        // the requirement, "%s" = the tier's threshold
  const char* tiers[4];   // thresholds for Bronze, Silver, Gold, Platinum (BADGES.TXT); elite badges: one
  bool elite;
  int first_tier;         // 1 = all four; Ice Breaker starts at Silver (its Bronze is the Cold Feat achievement)
};
// The user, 2026-12-16: every tier of a badge is its own trophy. Left out as duplicates of achievements: Ice Breaker
// Bronze (= Cold Feat, x5 multiplier in Ice Storm) and Heroes Welcome (= Relics Revealed).
constexpr BadgeDef kBadges[] = {
    {0, "INFERNO", "Inferno", "Clear %s Flame Gems.", {"50", "400", "1,400", "3,400"}, false, 1},
    {1, "STELLAR", "Stellar", "Clear %s Star Gems.", {"25", "150", "550", "1,300"}, false, 1},
    {2, "CHROMATIC", "Chromatic", "Clear %s Hypercubes.", {"25", "150", "550", "1,300"}, false, 1},
    {3, "BLASTER", "Blaster", "Destroy %s Gems in a single move.", {"30", "40", "50", "60"}, false, 1},
    {4, "BEJEWELER", "Bejeweler", "Score over %s points in a Classic game.",
     {"50,000", "150,000", "300,000", "500,000"}, false, 1},
    {5, "ELECTRIFIER", "Final Frenzy", "Score over %s points during a Last Hurrah in Lightning Mode.",
     {"20,000", "30,000", "40,000", "60,000"}, false, 1},
    {6, "HIGH_VOLTAGE", "High Voltage", "Score %s points in Lightning Mode.",
     {"100,000", "300,000", "500,000", "750,000"}, false, 1},
    {7, "ANTE_UP", "Ante Up", "Score %s points in Poker.", {"100,000", "300,000", "500,000", "750,000"}, false, 1},
    {8, "THE_GAMBLER", "The Gambler", "Get %s Flushes in Poker.", {"10", "30", "60", "100"}, false, 1},
    {9, "GLACIAL_EXPLORER", "Glacial Explorer", "Score %s points in Ice Storm.",
     {"100,000", "300,000", "500,000", "750,000"}, false, 1},
    {10, "ICE_BREAKER", "Ice Breaker", "Get a x%s multiplier in Ice Storm.", {"5", "8", "12", "15"}, false, 2},
    {11, "DIAMOND_MINE", "Diamond Mine", "Score %s points in Diamond Mine.",
     {"100,000", "300,000", "500,000", "750,000"}, false, 1},
    {12, "RELIC_HUNTER", "Relic Hunter", "Collect %s artifacts in Diamond Mine.", {"5", "8", "12", "15"}, false, 1},
    {13, "BUTTERFLY_MONARCH", "Butterfly Monarch", "Score %s points in Butterflies.",
     {"100,000", "300,000", "500,000", "750,000"}, false, 1},
    {14, "BUTTERFLY_BONANZA", "Butterfly Bonanza", "Collect %s butterflies in one move.", {"4", "6", "8", "10"}, false,
     1},
    {16, "ANNIHILATOR", "Annihilator", "Match two Hypercubes together.", {}, true, 1},
    {17, "SUPERSTAR", "Superstar", "Create a Supernova Gem.", {}, true, 1},
    {18, "LEVELORD", "Levelord", "Reach level 10 in Classic Mode.", {}, true, 1},
    {19, "RANK_LEVEL_40", "Top 40", "Reach a Bejeweled Rating of 40.", {}, true, 1},
};
// One trophy per (badge, tier): tier 1..4 = Bronze..Platinum (the profile's level), 0 = an elite badge.
struct BadgeTrophy {
  int badge;  // index into kBadges
  int tier;
};
std::vector<BadgeTrophy> badge_trophies() {
  std::vector<BadgeTrophy> out;
  for (int k = 0; k < int(std::size(kBadges)); k++) {
    if (kBadges[k].elite) {
      out.push_back({k, 0});
      continue;
    }
    for (int t = kBadges[k].first_tier; t <= 4; t++) out.push_back({k, t});
  }
  return out;
}
constexpr const char* kTierName[] = {"Elite", "Bronze", "Silver", "Gold", "Platinum"};
constexpr const char* kTierFrame[] = {"ELITE", "BRONZE", "SILVER", "GOLD", "PLATINUM"};
constexpr char kTierGrade[] = {'S', 'B', 'S', 'G', 'G'};
constexpr int kFirstBadgeTrophy = 13;
// The title's profile blob (title setting 0x63E83FFF): badge j's level (0 none .. 4 platinum) is the 16-bit
// little-endian value at 0xB9 + 2 * j (found 2026-12-16 by writing a pattern and reading the Badges screen).
constexpr uint32_t kProfileSetting = 0x63E83FFF;
constexpr size_t kBadgeLevels = 0xB9;

#define TLOG(...) sceClibPrintf("[trophy] " __VA_ARGS__)

// ---- SHA-1 (only for the pack's checksum) ----
struct Sha1 {
  uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
  static uint32_t rol(uint32_t v, int s) { return (v << s) | (v >> (32 - s)); }
  void block(const uint8_t* p) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++) w[i] = (p[i * 4] << 24) | (p[i * 4 + 1] << 16) | (p[i * 4 + 2] << 8) | p[i * 4 + 3];
    for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; i++) {
      uint32_t f, k;
      if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
      else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
      else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
      else { f = b ^ c ^ d; k = 0xCA62C1D6; }
      uint32_t t = rol(a, 5) + f + e + k + w[i];
      e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
  }
  void digest(const uint8_t* data, size_t len, uint8_t out[20]) {
    size_t full = len / 64;
    for (size_t i = 0; i < full; i++) block(data + i * 64);
    uint8_t tail[128] = {};
    size_t rem = len - full * 64;
    memcpy(tail, data + full * 64, rem);
    tail[rem] = 0x80;
    size_t tl = rem + 1 + 8 <= 64 ? 64 : 128;
    uint64_t bits = uint64_t(len) * 8;
    for (int i = 0; i < 8; i++) tail[tl - 1 - i] = uint8_t(bits >> (8 * i));
    block(tail);
    if (tl == 128) block(tail + 64);
    for (int i = 0; i < 5; i++) {
      out[i * 4] = uint8_t(h[i] >> 24); out[i * 4 + 1] = uint8_t(h[i] >> 16);
      out[i * 4 + 2] = uint8_t(h[i] >> 8); out[i * 4 + 3] = uint8_t(h[i]);
    }
  }
};

void put_be32(uint8_t* p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
void put_be64(uint8_t* p, uint64_t v) { put_be32(p, uint32_t(v >> 32)); put_be32(p + 4, uint32_t(v)); }

// ---- images ----
struct Rgba {
  int w = 0, h = 0;
  std::vector<uint8_t> px;
};

Rgba decode(const rex::system::util::XdbfBlock& b) {
  Rgba img;
  if (b) img.px = rex::ui::DecodeImageRGBA(b.buffer, b.size, img.w, img.h);
  if (img.px.empty()) img.w = img.h = 0;
  return img;
}

// Bilinear scale of src into a w x h box at (x0, y0) of dst (dst w x h_total), aspect kept by the caller.
void blit_scaled(const Rgba& src, Rgba& dst, int x0, int y0, int w, int h) {
  for (int y = 0; y < h; y++) {
    float sy = (y + 0.5f) * src.h / h - 0.5f;
    int y1 = std::clamp(int(sy), 0, src.h - 1), y2 = std::min(y1 + 1, src.h - 1);
    float fy = std::clamp(sy - y1, 0.f, 1.f);
    for (int x = 0; x < w; x++) {
      float sx = (x + 0.5f) * src.w / w - 0.5f;
      int x1 = std::clamp(int(sx), 0, src.w - 1), x2 = std::min(x1 + 1, src.w - 1);
      float fx = std::clamp(sx - x1, 0.f, 1.f);
      uint8_t* o = &dst.px[((y0 + y) * dst.w + x0 + x) * 4];
      for (int c = 0; c < 4; c++) {
        float a = src.px[(y1 * src.w + x1) * 4 + c] * (1 - fx) + src.px[(y1 * src.w + x2) * 4 + c] * fx;
        float b = src.px[(y2 * src.w + x1) * 4 + c] * (1 - fx) + src.px[(y2 * src.w + x2) * 4 + c] * fx;
        o[c] = uint8_t(a * (1 - fy) + b * fy + 0.5f);
      }
    }
  }
}

// RGBA PNG (straight alpha: transparent where the art is), zlib-compressed.
std::vector<uint8_t> encode_png(const Rgba& img) {
  std::vector<uint8_t> raw;
  raw.reserve(size_t(img.h) * (img.w * 4 + 1));
  for (int y = 0; y < img.h; y++) {
    raw.push_back(0);
    for (int x = 0; x < img.w; x++) {
      const uint8_t* p = &img.px[(y * img.w + x) * 4];
      for (int c = 0; c < 4; c++) raw.push_back(p[c]);
    }
  }
  uLongf zlen = compressBound(raw.size());
  std::vector<uint8_t> z(zlen);
  if (compress2(z.data(), &zlen, raw.data(), raw.size(), 9) != Z_OK) return {};
  z.resize(zlen);

  std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  auto chunk = [&](const char* type, const uint8_t* data, size_t len) {
    uint8_t hdr[8];
    put_be32(hdr, uint32_t(len));
    memcpy(hdr + 4, type, 4);
    png.insert(png.end(), hdr, hdr + 8);
    png.insert(png.end(), data, data + len);
    uLong crc = crc32(0, hdr + 4, 4);
    crc = crc32(crc, data, uInt(len));
    uint8_t c[4];
    put_be32(c, uint32_t(crc));
    png.insert(png.end(), c, c + 4);
  };
  uint8_t ihdr[13];
  put_be32(ihdr, img.w);
  put_be32(ihdr + 4, img.h);
  ihdr[8] = 8;   // bit depth
  ihdr[9] = 6;   // RGBA
  ihdr[10] = ihdr[11] = ihdr[12] = 0;
  chunk("IHDR", ihdr, 13);
  chunk("IDAT", z.data(), z.size());
  chunk("IEND", nullptr, 0);
  return png;
}

// Fit src into a w x h black canvas, centred, aspect kept.
Rgba fit(const Rgba& src, int w, int h) {
  Rgba out;
  out.w = w;
  out.h = h;
  out.px.assign(size_t(w) * h * 4, 0);  // transparent around the picture
  if (!src.w || !src.h) return out;
  float s = std::min(float(w) / src.w, float(h) / src.h);
  int dw = std::max(1, int(src.w * s)), dh = std::max(1, int(src.h * s));
  blit_scaled(src, out, (w - dw) / 2, (h - dh) / 2, dw, dh);
  return out;
}

std::string xml_escape(const std::string& s) {
  std::string o;
  for (char c : s) {
    switch (c) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      default: o += c;
    }
  }
  return o;
}

// Xbox gamerscore to a trophy grade. Bejeweled 3: 12 achievements, 200 G (5/10 x9 bronze, 25 x2 silver: Game in
// Hand, Relics Revealed; 70 gold: All that Glitters). None is secret (XDBF flags 9 = show while locked).
char grade_for(uint32_t gamerscore) {
  if (gamerscore >= 50) return 'G';
  if (gamerscore >= 20) return 'S';
  return 'B';
}

// ---- the game's own badge art, from main.rsb (big-endian PopCap RSB v3; port/tools/rsb_vita_repack.py) ----
uint32_t rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

bool read_at(SceUID fd, uint64_t off, void* dst, size_t n) {
  if (sceIoLseek(fd, off, SCE_SEEK_SET) < 0) return false;
  return sceIoRead(fd, dst, n) == int(n);
}

struct Rsb {
  SceUID fd = -1;
  std::vector<uint8_t> hdr;
  ~Rsb() {
    if (fd >= 0) sceIoClose(fd);
  }
  bool open(const char* path) {
    fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    uint8_t h[0x60];
    if (fd < 0 || !read_at(fd, 0, h, sizeof(h)) || memcmp(h, "rsb1", 4) != 0) return false;
    hdr.resize(rd32(h + 0x0C));
    return read_at(fd, 0, hdr.data(), hdr.size());
  }
  // The first texture of group `name`, as RGBA.
  Rgba texture(const std::string& name) const {
    Rgba img;
    if (hdr.size() < 0x60) return img;
    const uint32_t ngrp = rd32(&hdr[0x28]), gbeg = rd32(&hdr[0x2C]), geach = rd32(&hdr[0x30]);
    const uint32_t xbeg = rd32(&hdr[0x58]), xeach = rd32(&hdr[0x5C]);
    for (uint32_t gi = 0; gi < ngrp; gi++) {
      const uint8_t* e = &hdr[gbeg + gi * geach];
      if (strncmp(reinterpret_cast<const char*>(e), name.c_str(), 128) != 0) continue;
      const uint32_t goff = rd32(e + 128), ptx_before = rd32(e + 128 + 18 * 4);
      uint8_t g[0x50];
      if (!read_at(fd, goff, g, sizeof(g)) || memcmp(g, "rsgp", 4) != 0) return img;
      const uint32_t p1off = rd32(g + 0x28), p1z = rd32(g + 0x2C), p1size = rd32(g + 0x30);
      const uint8_t* x = &hdr[xbeg + ptx_before * xeach];
      const uint32_t w = rd32(x), h = rd32(x + 4), pitch = rd32(x + 8), fmt = rd32(x + 12);
      std::vector<uint8_t> z(p1z), data(p1size);
      if (!read_at(fd, goff + p1off, z.data(), z.size())) return img;
      if (p1z == p1size) {
        data.swap(z);
      } else {
        uLongf n = p1size;
        if (uncompress(data.data(), &n, z.data(), z.size()) != Z_OK) return img;
      }
      img.w = int(w);
      img.h = int(h);
      img.px.assign(size_t(w) * h * 4, 0);
      if (fmt == 0 && size_t(pitch) * h <= data.size()) {  // ARGB8888, big-endian
        for (uint32_t y = 0; y < h; y++)
          for (uint32_t xx = 0; xx < w; xx++) {
            const uint8_t* s = &data[y * pitch + xx * 4];
            uint8_t* o = &img.px[(y * w + xx) * 4];
            o[0] = s[1]; o[1] = s[2]; o[2] = s[3]; o[3] = s[0];
          }
      } else if (fmt == 1 && size_t(pitch) * h <= data.size()) {  // ARGB4444, big-endian
        for (uint32_t y = 0; y < h; y++)
          for (uint32_t xx = 0; xx < w; xx++) {
            const uint8_t* s = &data[y * pitch + xx * 2];
            const uint32_t v = uint32_t(s[0]) << 8 | s[1];
            uint8_t* o = &img.px[(y * w + xx) * 4];
            o[0] = ((v >> 8) & 15) * 17; o[1] = ((v >> 4) & 15) * 17; o[2] = (v & 15) * 17; o[3] = (v >> 12) * 17;
          }
      } else if (fmt == 256) {  // Xenos DXT5 (DXT4_5), 16-bit words byte-swapped (8in16)
        const uint32_t bw = (w + 3) / 4, bh = (h + 3) / 4;
        if (size_t(pitch) * bh > data.size()) return Rgba{};
        for (size_t i = 0; i + 1 < data.size(); i += 2) std::swap(data[i], data[i + 1]);
        for (uint32_t by = 0; by < bh; by++)
          for (uint32_t bx = 0; bx < bw; bx++) {
            const uint8_t* b = &data[by * pitch + bx * 16];
            uint8_t ap[8] = {b[0], b[1]};
            if (b[0] > b[1]) {
              for (int i = 1; i < 7; i++) ap[1 + i] = uint8_t(((7 - i) * b[0] + i * b[1] + 3) / 7);
            } else {
              for (int i = 1; i < 5; i++) ap[1 + i] = uint8_t(((5 - i) * b[0] + i * b[1] + 2) / 5);
              ap[6] = 0;
              ap[7] = 255;
            }
            uint64_t abits = 0;
            for (int k = 0; k < 6; k++) abits |= uint64_t(b[2 + k]) << (8 * k);
            const uint32_t c0 = b[8] | b[9] << 8, c1 = b[10] | b[11] << 8;
            uint8_t cp[4][3];
            for (int k = 0; k < 2; k++) {
              const uint32_t c = k ? c1 : c0;
              const uint32_t r = (c >> 11) & 31, gg = (c >> 5) & 63, bb = c & 31;
              cp[k][0] = uint8_t(r << 3 | r >> 2); cp[k][1] = uint8_t(gg << 2 | gg >> 4); cp[k][2] = uint8_t(bb << 3 | bb >> 2);
            }
            for (int ch = 0; ch < 3; ch++) {  // DXT4/5 colour blocks are always four-colour
              cp[2][ch] = uint8_t((2 * cp[0][ch] + cp[1][ch] + 1) / 3);
              cp[3][ch] = uint8_t((cp[0][ch] + 2 * cp[1][ch] + 1) / 3);
            }
            const uint32_t cbits = b[12] | b[13] << 8 | b[14] << 16 | uint32_t(b[15]) << 24;
            for (int i = 0; i < 16; i++) {
              const uint32_t px = bx * 4 + i % 4, py = by * 4 + i / 4;
              if (px >= w || py >= h) continue;
              uint8_t* o = &img.px[(py * w + px) * 4];
              const uint8_t* c = cp[(cbits >> (2 * i)) & 3];
              o[0] = c[0]; o[1] = c[1]; o[2] = c[2]; o[3] = ap[(abits >> (3 * i)) & 7];
            }
          }
      } else {
        TLOG("%s: texture format %u not read\n", name.c_str(), unsigned(fmt));
        return Rgba{};
      }
      return img;
    }
    return img;
  }
};

// src drawn over dst (alpha blend), bilinear-scaled into the w x h box at (x0, y0).
void draw_over(const Rgba& src, Rgba& dst, int x0, int y0, int w, int h) {
  if (!src.w || !src.h || w <= 0 || h <= 0) return;
  for (int y = 0; y < h; y++) {
    if (y0 + y < 0 || y0 + y >= dst.h) continue;
    float sy = (y + 0.5f) * src.h / h - 0.5f;
    int y1 = std::clamp(int(sy), 0, src.h - 1), y2 = std::min(y1 + 1, src.h - 1);
    float fy = std::clamp(sy - y1, 0.f, 1.f);
    for (int x = 0; x < w; x++) {
      if (x0 + x < 0 || x0 + x >= dst.w) continue;
      float sx = (x + 0.5f) * src.w / w - 0.5f;
      int x1 = std::clamp(int(sx), 0, src.w - 1), x2 = std::min(x1 + 1, src.w - 1);
      float fx = std::clamp(sx - x1, 0.f, 1.f);
      float c[4];
      for (int k = 0; k < 4; k++) {  // premultiplied, so transparent texels do not darken the edges
        auto at = [&](int xx, int yy) {
          const uint8_t* p = &src.px[(yy * src.w + xx) * 4];
          return k == 3 ? float(p[3]) : p[k] * p[3] / 255.f;
        };
        float a = at(x1, y1) * (1 - fx) + at(x2, y1) * fx, b = at(x1, y2) * (1 - fx) + at(x2, y2) * fx;
        c[k] = a * (1 - fy) + b * fy;
      }
      uint8_t* o = &dst.px[((y0 + y) * dst.w + x0 + x) * 4];
      const float ia = 1 - c[3] / 255.f;
      for (int k = 0; k < 3; k++) o[k] = uint8_t(std::clamp(c[k] + o[k] * ia, 0.f, 255.f));
      o[3] = uint8_t(std::clamp(c[3] + o[3] * ia, 0.f, 255.f));
    }
  }
}

// A badge as the game shows it: the emblem inside its frame, both at the frame's scale, on a transparent background.
Rgba badge_icon(const Rgba& frame, const Rgba& emblem, int size) {
  Rgba out;
  out.w = out.h = size;
  out.px.assign(size_t(size) * size * 4, 0);
  // draw_over leaves premultiplied colour over the transparent start; PNG wants straight alpha
  auto unpremultiply = [](Rgba& img) {
    for (size_t i = 0; i < img.px.size(); i += 4) {
      const int a = img.px[i + 3];
      for (int k = 0; k < 3; k++) img.px[i + k] = a ? uint8_t(std::min(255, img.px[i + k] * 255 / a)) : 0;
    }
  };
  if (!frame.w) {
    draw_over(emblem, out, 0, 0, size, size);
    unpremultiply(out);
    return out;
  }
  const float s = size * 0.96f / std::max(frame.w, frame.h);
  const int ew = int(emblem.w * s), eh = int(emblem.h * s), fw = int(frame.w * s), fh = int(frame.h * s);
  draw_over(emblem, out, (size - ew) / 2, (size - eh) / 2, ew, eh);
  draw_over(frame, out, (size - fw) / 2, (size - fh) / 2, fw, fh);
  unpremultiply(out);
  return out;
}

struct TrpFile {
  std::string name;
  std::vector<uint8_t> data;
};

std::vector<uint8_t> build_trp(const std::vector<TrpFile>& files) {
  const size_t table = 0x40, count = files.size();
  size_t off = table + count * 0x40;
  off = (off + 15) & ~size_t(15);
  std::vector<size_t> offs;
  for (const auto& f : files) {
    offs.push_back(off);
    off = (off + f.data.size() + 15) & ~size_t(15);
  }
  std::vector<uint8_t> out(off, 0);
  out[0] = 0xDC; out[1] = 0xA2; out[2] = 0x4D; out[3] = 0x00;
  put_be32(&out[0x04], 3);
  put_be64(&out[0x08], out.size());
  put_be32(&out[0x10], uint32_t(count));
  put_be32(&out[0x14], 0x40);
  put_be32(&out[0x18], 1);
  for (size_t i = 0; i < count; i++) {
    uint8_t* e = &out[table + i * 0x40];
    memcpy(e, files[i].name.c_str(), std::min<size_t>(files[i].name.size(), 31));
    put_be64(e + 0x20, offs[i]);
    put_be64(e + 0x28, files[i].data.size());
    memcpy(&out[offs[i]], files[i].data.data(), files[i].data.size());
  }
  uint8_t digest[20];
  Sha1().digest(out.data(), out.size(), digest);
  memcpy(&out[0x1C], digest, 20);
  return out;
}

bool file_exists(const std::string& path) {
  SceIoStat st;
  return sceIoGetstat(path.c_str(), &st) >= 0;
}

bool write_file(const std::string& path, const std::vector<uint8_t>& data) {
  std::string tmp = path + ".tmp";
  SceUID fd = sceIoOpen(tmp.c_str(), SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  if (fd < 0) return false;
  int n = sceIoWrite(fd, data.data(), data.size());
  sceIoClose(fd);
  if (n != int(data.size())) {
    sceIoRemove(tmp.c_str());
    return false;
  }
  sceIoRemove(path.c_str());
  return sceIoRename(tmp.c_str(), path.c_str()) >= 0;
}

// ---- state ----
std::mutex g_mutex;
std::condition_variable g_cv;
std::deque<int> g_queue;             // trophy ids to unlock
std::vector<uint32_t> g_ids;         // trophy id - 1 -> achievement id (trophy 000 is the platinum)
bool g_ready = false;                // context made; the worker may unlock

bool make_pack(rex::system::KernelState* ks, const std::vector<rex::system::AchievementInfo>& list,
               const std::string& dir, const std::string& path) {
  const auto db = ks->title_xdbf();
  if (!db.is_valid()) {
    TLOG("no XDBF in the executable: no trophies\n");
    return false;
  }
  std::string title = db.title();
  if (title.empty()) title = "Bejeweled 3";

  std::string conf, names;
  const char* head = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n";
  conf += head;
  conf += "<trophyconf version=\"1.1\" platform=\"psp2\">\r\n";
  conf += std::string("<npcommid>") + kCommId + "_00</npcommid>\r\n";
  conf += "<trophyset-version>01.00</trophyset-version>\r\n";
  conf += "<parental-level license-area=\"default\">0</parental-level>\r\n";
  conf += "<title-name>" + xml_escape(title) + "</title-name>\r\n";
  conf += "<title-detail>" + xml_escape(title) + "</title-detail>\r\n";
  names = conf;
  // Trophy 000: the platinum (the Xbox had none). The system unlocks it once every trophy linked to it (pid 000:
  // the 12 achievements) is unlocked.
  {
    const std::string attrs = "id=\"000\" hidden=\"no\" ttype=\"P\" pid=\"-1\"";
    conf += "<trophy " + attrs + "></trophy>\r\n";
    names += "<trophy " + attrs + "><name>" + xml_escape(title) + " Master</name><detail>Earn every " +
             xml_escape(title) + " achievement.</detail></trophy>\r\n";
  }
  for (size_t i = 0; i < list.size(); i++) {
    const auto& a = list[i];
    char id[8];
    snprintf(id, sizeof(id), "%03u", unsigned(i + 1));
    std::string attrs = std::string("id=\"") + id + "\" hidden=\"no\" ttype=\"" + grade_for(a.gamerscore) +
                        "\" pid=\"000\"";
    conf += "<trophy " + attrs + "></trophy>\r\n";
    names += "<trophy " + attrs + "><name>" + xml_escape(a.label) + "</name><detail>" +
             xml_escape(a.description.empty() ? a.unachieved_description : a.description) +
             "</detail></trophy>\r\n";
  }
  // Group 001: the game's badges (outside the platinum, as a Vita title's extra trophy groups are).
  conf += "<group id=\"001\"></group>\r\n";
  names += "<group id=\"001\"><name>Badges</name><detail>Earn the " + xml_escape(title) +
           " badges.</detail></group>\r\n";
  const auto bts = badge_trophies();
  for (size_t n = 0; n < bts.size(); n++) {
    const auto& b = kBadges[bts[n].badge];
    const int tier = bts[n].tier;
    char id[8], how[160];
    snprintf(id, sizeof(id), "%03u", unsigned(kFirstBadgeTrophy + n));
    snprintf(how, sizeof(how), b.how, tier ? b.tiers[tier - 1] : "");
    const std::string attrs = std::string("id=\"") + id + "\" hidden=\"no\" ttype=\"" + kTierGrade[tier] +
                              "\" pid=\"-1\" gid=\"001\"";
    const std::string title = tier ? std::string(b.name) + " (" + kTierName[tier] + ")" : std::string(b.name);
    conf += "<trophy " + attrs + "></trophy>\r\n";
    names += "<trophy " + attrs + "><name>" + xml_escape(title) + "</name><detail>Earn the " + kTierName[tier] + " " +
             xml_escape(b.name) + " badge: " + xml_escape(how) + "</detail></trophy>\r\n";
  }
  conf += "</trophyconf>\r\n";
  names += "</trophyconf>\r\n";

  std::vector<TrpFile> files;
  files.push_back({"TROPCONF.SFM", std::vector<uint8_t>(conf.begin(), conf.end())});
  files.push_back({"TROP.SFM", std::vector<uint8_t>(names.begin(), names.end())});
  const Rgba title_icon = decode(db.icon());
  Rsb rsb;
  if (!rsb.open("ux0:data/bejeweled3/game_root/main.rsb")) TLOG("main.rsb not read: badges without their art\n");
  files.push_back({"ICON0.PNG", encode_png(fit(title_icon, 320, 176))});
  // Platinum: the game's blue diamond (the Bejeweler badge art) in its platinum badge frame.
  {
    const Rgba gem = rsb.texture("BADGES_BIG_BEJEWELER_720");
    files.push_back({"TROP000.PNG",
                     encode_png(badge_icon(rsb.texture("BADGES_BIG_PLATINUM_720"), gem.w ? gem : title_icon, 240))});
  }
  for (size_t i = 0; i < list.size(); i++) {
    char name[16];
    snprintf(name, sizeof(name), "TROP%03u.PNG", unsigned(i + 1));
    auto img = decode(db.GetEntry(rex::system::util::XdbfSection::kImage, list[i].image_id));
    files.push_back({name, encode_png(fit(img, 240, 240))});
  }
  {
    Rgba frames[5];
    for (int t = 0; t < 5; t++) frames[t] = rsb.texture(std::string("BADGES_BIG_") + kTierFrame[t] + "_720");
    files.push_back({"GR001.PNG", encode_png(badge_icon(frames[0], rsb.texture("BADGES_BIG_SUPERSTAR_720"), 240))});
    const auto bts = badge_trophies();
    std::vector<Rgba> emblems(std::size(kBadges));
    for (size_t n = 0; n < bts.size(); n++) {
      Rgba& emblem = emblems[bts[n].badge];
      if (!emblem.w) emblem = rsb.texture(std::string("BADGES_BIG_") + kBadges[bts[n].badge].art + "_720");
      char name[16];
      snprintf(name, sizeof(name), "TROP%03u.PNG", unsigned(kFirstBadgeTrophy + n));
      files.push_back({name, encode_png(badge_icon(frames[bts[n].tier], emblem.w ? emblem : title_icon, 240))});
    }
  }

  for (const auto& f : files) {
    if (f.data.empty()) {
      TLOG("could not encode %s\n", f.name.c_str());
      return false;
    }
  }
  auto trp = build_trp(files);

  sceIoMkdir(dir.substr(0, dir.rfind('/')).c_str(), 0777);  // sce_sys/trophy (the Vita does not resolve "..")
  sceIoMkdir(dir.c_str(), 0777);
  if (!write_file(path, trp)) {
    TLOG("could not write %s\n", path.c_str());
    return false;
  }
  TLOG("wrote %s: %u trophies, %u bytes\n", path.c_str(), unsigned(1 + list.size() + badge_trophies().size()),
       unsigned(trp.size()));
  write_file(dir + "/PACK.VER", std::vector<uint8_t>(kPackVersion, kPackVersion + strlen(kPackVersion)));
  return true;
}

void worker(rex::system::KernelState* ks) {
  auto list = ks->loaded_achievements();
  if (list.empty()) {
    TLOG("no achievements: no trophies\n");
    return;
  }
  std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.id < b.id; });

  char title_id[16] = {};
  if (sceAppMgrAppParamGetString(0, 12, title_id, sizeof(title_id)) < 0 || !title_id[0])
    strcpy(title_id, kFallbackTitleId);
  const std::string dir = std::string("ux0:app/") + title_id + "/sce_sys/trophy/" + kCommId + "_00";
  const std::string path = dir + "/TROPHY.TRP";
  bool current = false;
  {
    SceUID fd = sceIoOpen((dir + "/PACK.VER").c_str(), SCE_O_RDONLY, 0);
    if (fd >= 0) {
      char v[8] = {};
      sceIoRead(fd, v, sizeof(v) - 1);
      sceIoClose(fd);
      current = strcmp(v, kPackVersion) == 0;
    }
  }
  if ((!current || !file_exists(path)) && !make_pack(ks, list, dir, path)) return;

  if (sceSysmoduleLoadModule(SCE_SYSMODULE_NP_TROPHY) < 0) {
    TLOG("NpTrophy module did not load\n");
    return;
  }
  int r = sceNpTrophyInit(nullptr);
  if (r < 0) {
    TLOG("sceNpTrophyInit 0x%08X\n", r);
    return;
  }
  RexNpCommunicationId cid{};
  memcpy(cid.data, kCommId, 9);
  RexNpCommunicationSignature sig{};
  int ctx = -1, handle = -1;
  r = sceNpTrophyCreateContext(&ctx, &cid, &sig, 0);
  if (r < 0) {
    TLOG("CreateContext 0x%08X (is NoTrpDrm under *main in ur0:tai/config.txt?)\n", r);
    return;
  }
  r = sceNpTrophyCreateHandle(&handle);
  if (r < 0) {
    TLOG("CreateHandle 0x%08X\n", r);
    return;
  }
  TLOG("trophy set ready (%u)\n", unsigned(list.size()));

  {
    std::lock_guard lock(g_mutex);
    for (const auto& a : list) g_ids.push_back(a.id);
    for (size_t i = 0; i < list.size(); i++)
      if (ks->IsAchievementUnlocked(list[i].id)) g_queue.push_back(int(i) + 1);
    g_ready = true;
  }

  // Badges: the game saves their levels in its profile blob; read it again whenever it changes (and once now, which
  // catches up badges earned before).
  std::string blob;
  if (auto* cm = ks->content_manager())
    blob = (cm->ResolveGameUserContentPath() / fmt::format("{:08X}", kProfileSetting)).string();
  TLOG("badges from %s\n", blob.c_str());
  SceDateTime last_mtime{};
  const auto bts = badge_trophies();
  std::vector<bool> badge_done(bts.size());
  auto check_badges = [&] {
    SceIoStat st{};
    if (sceIoGetstat(blob.c_str(), &st) < 0 || memcmp(&st.st_mtime, &last_mtime, sizeof(last_mtime)) == 0) return;
    last_mtime = st.st_mtime;
    uint8_t buf[512] = {};
    SceUID fd = sceIoOpen(blob.c_str(), SCE_O_RDONLY, 0);
    if (fd < 0) return;
    const int n = sceIoRead(fd, buf, sizeof(buf));
    sceIoClose(fd);
    if (n < int(kBadgeLevels + 40)) return;
    std::lock_guard lock(g_mutex);
    for (size_t n = 0; n < bts.size(); n++) {
      const size_t o = kBadgeLevels + 2 * kBadges[bts[n].badge].index;
      const unsigned level = buf[o] | buf[o + 1] << 8;
      // A tier's trophy once the badge is at that tier or above (elite badges: any level).
      if (level >= unsigned(std::max(bts[n].tier, 1)) && level <= 4 && !badge_done[n]) {
        badge_done[n] = true;
        g_queue.push_back(kFirstBadgeTrophy + int(n));
      }
    }
  };
  // Achievements: the save is read after this thread starts, so the catch-up above can see none; check them again
  // on every poll (the user, 2026-12-16: a save with achievements did not sync until one was earned again).
  std::vector<bool> ach_done(list.size());
  auto check_achievements = [&] {
    for (size_t i = 0; i < list.size(); i++) {
      if (ach_done[i] || !ks->IsAchievementUnlocked(list[i].id)) continue;
      ach_done[i] = true;
      std::lock_guard lock(g_mutex);
      g_queue.push_back(int(i) + 1);
    }
  };

  for (;;) {
    int trophy;
    {
      std::unique_lock lock(g_mutex);
      while (g_queue.empty()) {
        lock.unlock();
        check_achievements();
        check_badges();
        lock.lock();
        if (g_queue.empty()) g_cv.wait_for(lock, std::chrono::seconds(3));
      }
      trophy = g_queue.front();
      g_queue.pop_front();
    }
    int plat = -1;
    r = sceNpTrophyUnlockTrophy(ctx, handle, trophy, &plat);
    // 0x8055160F (already unlocked) is the normal answer for the catch-up at start.
    if (r < 0 && uint32_t(r) != 0x8055160F) TLOG("unlock trophy %d: 0x%08X\n", trophy, r);
    if (r >= 0) TLOG("trophy %d unlocked\n", trophy);
    if (r >= 0 && plat >= 0) TLOG("platinum unlocked\n");
  }
}

}  // namespace

// Called once the SDK has loaded the achievements (KernelState::LoadAchievementsData).
extern "C" void RexVitaTrophiesStart(rex::system::KernelState* ks) {
  static bool started = false;
  if (started || !ks) return;
  started = true;
  ks->achievements().RegisterUnlockCallback([](const rex::system::AchievementEvent& ev) {
    std::lock_guard lock(g_mutex);
    if (!g_ready) return;  // the catch-up at start queues it (the manager saved it before this callback)
    auto it = std::find(g_ids.begin(), g_ids.end(), ev.achievement.id);
    if (it != g_ids.end()) g_queue.push_back(int(it - g_ids.begin()) + 1);
    g_cv.notify_one();
  });
  std::thread(worker, ks).detach();
}
