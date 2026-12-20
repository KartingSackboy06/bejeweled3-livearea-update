// Pictures out of the player's own main.rsb, for the screens the port draws itself before the game runs (shader_screen.cpp). Plain C++ and
// zlib, so the same code is checked on the PC (tools/shader_screen_test.cpp). Format notes: tools/rsb_vita_repack.py.
#pragma once
#include <zlib.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace bj3art {

struct Pic {
  int w = 0, h = 0;
  int y0 = 0, y1 = 1 << 20;  // drawn over only in these rows
  std::vector<uint8_t> px;  // RGBA, colour multiplied by alpha
  explicit operator bool() const { return !px.empty(); }
  const uint8_t *at(int x, int y) const { return &px[(size_t(y) * w + x) * 4]; }
  uint8_t *at(int x, int y) { return &px[(size_t(y) * w + x) * 4]; }
};

inline uint32_t Be(const uint8_t *p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

inline void Dxt5Block(const uint8_t *s, uint8_t out[16][4]) {
  uint8_t b[16];
  for (int i = 0; i < 16; ++i) b[i] = s[i ^ 1];  // 8in16
  int a[8] = {b[0], b[1]};
  for (int i = 2; i < 8; ++i) a[i] = b[0] > b[1] ? ((8 - i) * b[0] + (i - 1) * b[1] + 3) / 7 : i < 6 ? ((6 - i) * b[0] + (i - 1) * b[1] + 2) / 5 : i == 6 ? 0 : 255;
  uint64_t ai = 0;
  for (int i = 0; i < 6; ++i) ai |= uint64_t(b[2 + i]) << (8 * i);
  const int c0 = b[8] | b[9] << 8, c1 = b[10] | b[11] << 8;
  int c[4][3];
  auto open = [](int v, int *o) { o[0] = (v >> 11) * 255 / 31; o[1] = (v >> 5 & 63) * 255 / 63; o[2] = (v & 31) * 255 / 31; };
  open(c0, c[0]);
  open(c1, c[1]);
  for (int k = 0; k < 3; ++k) c[2][k] = (2 * c[0][k] + c[1][k] + 1) / 3, c[3][k] = (c[0][k] + 2 * c[1][k] + 1) / 3;
  const uint32_t ci = b[12] | b[13] << 8 | b[14] << 16 | uint32_t(b[15]) << 24;
  for (int i = 0; i < 16; ++i) {
    const int al = a[ai >> (3 * i) & 7];
    const int *col = c[ci >> (2 * i) & 3];
    for (int k = 0; k < 3; ++k) out[i][k] = uint8_t(col[k] * al / 255);
    out[i][3] = uint8_t(al);
  }
}

class Bundle {
 public:
  explicit Bundle(const char *path) {
    f_ = std::fopen(path, "rb");
    uint8_t h[16];
    if (!f_ || std::fread(h, 1, 16, f_) != 16) return;
    const uint32_t n = Be(h + 12);
    if (n < 0x100 || n > (8u << 20)) return;
    head_.resize(n);
    std::fseek(f_, 0, SEEK_SET);
    if (std::fread(head_.data(), 1, n, f_) != n) head_.clear();
  }
  ~Bundle() { if (f_) std::fclose(f_); }

  // The files of a group whose names end in one of the wanted ones: pictures and raw data, by position in `want`.
  bool Load(const char *group, const std::vector<std::string> &want, std::vector<Pic> &pics, std::vector<std::vector<uint8_t>> &raw) {
    pics.assign(want.size(), {});
    raw.assign(want.size(), {});
    if (head_.empty()) return false;
    const uint32_t n = H(0x28), beg = H(0x2C), each = H(0x30), xbeg = H(0x58), xeach = H(0x5C);
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t e = beg + i * each;
      if (e + each > head_.size() || std::strncmp(reinterpret_cast<char *>(&head_[e]), group, 128)) continue;
      const uint32_t off = H(e + 128), size = H(e + 132), before = H(e + 128 + 72);
      if (size < 0x60 || size > (32u << 20)) return false;
      std::vector<uint8_t> g(size);
      if (std::fseek(f_, long(off), SEEK_SET) || std::fread(g.data(), 1, size, f_) != size) return false;
      auto G = [&](uint32_t o) { return o + 4 <= size ? Be(&g[o]) : 0; };
      auto part = [&](uint32_t o) {
        const uint32_t at = G(o), z = G(o + 4), s = G(o + 8);
        std::vector<uint8_t> out;
        if (!s || s > (32u << 20) || at > size || z > size - at) return out;
        if (z == s) { out.assign(&g[at], &g[at] + s); return out; }
        out.resize(s);
        uLongf got = s;
        if (uncompress(out.data(), &got, &g[at], z) != Z_OK) out.clear();
        return out;
      };
      const std::vector<uint8_t> data = part(0x18), tex = part(0x28);
      const uint32_t list = G(0x4C), end = list + G(0x48);
      std::map<uint32_t, std::string> pending;
      std::string name;
      bool first = true;
      for (uint32_t p = list; p < end && end <= size;) {
        const auto it = pending.find((p - list) / 4);
        name = it != pending.end() ? it->second : first ? name : std::string();
        if (it != pending.end()) pending.erase(it);
        first = false;
        for (;;) {
          const uint32_t w = G(p);
          if (w >> 8) pending[w >> 8] = name;
          p += 4;
          if (!(w & 0xFF) || p >= end) break;
          name += char(w & 0xFF);
        }
        const bool is_tex = G(p) == 1;
        for (size_t k = 0; k < want.size(); ++k) {
          if (name.size() < want[k].size() || name.compare(name.size() - want[k].size(), want[k].size(), want[k])) continue;
          const uint32_t o = G(p + 4), s = G(p + 8);
          if (!is_tex) {
            if (o <= data.size() && s <= data.size() - o) raw[k].assign(data.begin() + o, data.begin() + o + s);
          } else {
            const uint32_t x = xbeg + (before + G(p + 12)) * xeach;
            pics[k] = Decode(tex, o, H(x), H(x + 4), H(x + 8), H(x + 12));
          }
        }
        p += is_tex ? 32 : 12;
        name.clear();
      }
      return true;
    }
    return false;
  }

 private:
  uint32_t H(uint32_t o) const { return o + 4 <= head_.size() ? Be(&head_[o]) : 0; }
  static Pic Decode(const std::vector<uint8_t> &d, uint32_t off, uint32_t w, uint32_t h, uint32_t pitch, uint32_t format) {
    Pic p;
    const uint64_t need = format == 256 ? uint64_t((h + 3) / 4) * pitch : uint64_t(h) * pitch;
    if (!w || !h || w > 4096 || h > 4096 || off > d.size() || need > d.size() - off || (format != 0 && format != 256)) return p;
    if (pitch < (format ? (w + 3) / 4 * 16 : w * 4)) return p;
    p.w = int(w), p.h = int(h);
    p.px.resize(size_t(w) * h * 4);
    if (format == 0) {
      for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
          const uint8_t *s = &d[off + y * pitch + x * 4];  // ARGB
          uint8_t *t = p.at(int(x), int(y));
          for (int k = 0; k < 3; ++k) t[k] = uint8_t(s[1 + k] * s[0] / 255);
          t[3] = s[0];
        }
      return p;
    }
    uint8_t b[16][4];
    for (uint32_t y = 0; y < h; y += 4)
      for (uint32_t x = 0; x < w; x += 4) {
        Dxt5Block(&d[off + y / 4 * pitch + x * 4], b);
        for (uint32_t i = 0; i < 16; ++i)
          if (x + i % 4 < w && y + i / 4 < h) std::memcpy(p.at(int(x + i % 4), int(y + i / 4)), b[i], 4);
      }
    return p;
  }
  std::FILE *f_ = nullptr;
  std::vector<uint8_t> head_;
};

// A part of a picture at another size (the mean of the covered pixels when smaller, linear when larger).
inline Pic Scale(const Pic &s, int sx, int sy, int sw, int sh, int w, int h) {
  Pic o;
  if (!s || w <= 0 || h <= 0) return o;
  o.w = w, o.h = h;
  o.px.resize(size_t(w) * h * 4);
  auto axis = [](int from, int n, int limit, int m) {
    std::vector<std::vector<std::pair<int, float>>> v(m);
    const float k = float(n) / m, r = std::max(1.0f, k);
    for (int i = 0; i < m; ++i) {
      const float c = (i + 0.5f) * k - 0.5f;
      float sum = 0;
      for (int j = int(std::ceil(c - r)); j <= int(std::floor(c + r)); ++j) {
        const float f = 1.0f - std::fabs(j - c) / r;
        if (f > 0) v[i].push_back({std::clamp(from + std::clamp(j, 0, n - 1), 0, limit - 1), f}), sum += f;
      }
      for (auto &e : v[i]) e.second /= sum;
    }
    return v;
  };
  const auto X = axis(sx, sw, s.w, w), Y = axis(sy, sh, s.h, h);
  // Across first, then down.
  int top = s.h, bottom = -1;
  for (const auto &v : Y) for (const auto &e : v) top = std::min(top, e.first), bottom = std::max(bottom, e.first);
  std::vector<float> mid(size_t(w) * 4 * size_t(bottom - top + 1));
  for (int y = top; y <= bottom; ++y) {
    float *m = &mid[size_t(y - top) * w * 4];
    for (int x = 0; x < w; ++x, m += 4)
      for (const auto &a : X[x]) {
        const uint8_t *q = s.at(a.first, y);
        for (int k = 0; k < 4; ++k) m[k] += q[k] * a.second;
      }
  }
  std::vector<float> row(size_t(w) * 4);
  for (int y = 0; y < h; ++y) {
    std::fill(row.begin(), row.end(), 0.5f);
    for (const auto &b : Y[y]) {
      const float *m = &mid[size_t(b.first - top) * w * 4], f = b.second;
      for (size_t i = 0; i < row.size(); ++i) row[i] += m[i] * f;
    }
    uint8_t *t = o.at(0, y);
    for (size_t i = 0; i < row.size(); ++i) t[i] = uint8_t(std::min(255.0f, row[i]));
  }
  return o;
}

// s over d; tint 0..256 for each channel, rows [from, to) of s.
inline void Over(Pic &d, const Pic &s, int x0, int y0, int r = 256, int g = 256, int b = 256, int a = 256, int from = 0, int to = 1 << 20) {
  const int tint[3] = {r * a >> 8, g * a >> 8, b * a >> 8};
  for (int y = std::max({0, from, -y0, d.y0 - y0}); y < std::min({s.h, to, d.h - y0, d.y1 - y0}); ++y)
    for (int x = std::max(0, -x0); x < std::min(s.w, d.w - x0); ++x) {
      const uint8_t *q = s.at(x, y);
      if (!q[3] && !q[0] && !q[1] && !q[2]) continue;
      uint8_t *t = d.at(x0 + x, y0 + y);
      const int keep = 255 - (q[3] * a >> 8);
      for (int k = 0; k < 3; ++k) t[k] = uint8_t(std::min(255, t[k] * keep / 255 + (q[k] * tint[k] >> 8)));
      t[3] = 255;
    }
}

// One of the game's fonts: the glyph tables of its layers (CFW2: 38 bytes a glyph, in the order of their codes).
class Font {
 public:
  struct Glyph { int x, y, w, h, ox, oy, advance; };
  std::map<int, Glyph> glow, main;
  Pic glow_pic, main_pic;
  bool Read(const std::vector<uint8_t> &d, Pic glow_sheet, Pic main_sheet) {
    auto i32 = [&](size_t o) { return int32_t(d[o] | d[o + 1] << 8 | d[o + 2] << 16 | uint32_t(d[o + 3]) << 24); };
    auto glyph = [&](size_t o, int &c, Glyph &g) {
      if (o + 38 > d.size()) return false;
      c = d[o] | d[o + 1] << 8;
      g = {i32(o + 2), i32(o + 6), i32(o + 10), i32(o + 14), i32(o + 18), i32(o + 22), i32(o + 30)};
      return c > 0 && g.x >= 0 && g.x < 2048 && g.y >= 0 && g.y < 2048 && g.w >= 0 && g.w < 256 && g.h >= 0 && g.h < 256 && std::abs(g.ox) < 128 &&
             std::abs(g.oy) < 128 && g.advance >= 0 && g.advance < 256;
    };
    std::vector<std::map<int, Glyph>> tables;
    for (size_t o = 0; o + 38 * 30 < d.size();) {
      std::map<int, Glyph> t;
      size_t p = o;
      int c = 0, last = 0;
      for (Glyph g; glyph(p, c, g) && c > last; p += 38) t[c] = g, last = c;
      if (t.size() >= 30 && t.count('0') && t['0'].w) tables.push_back(std::move(t)), o = p;
      else ++o;
    }
    if (tables.size() < 2) return false;
    glow = tables.front();  // the first layer and its copy, ..., the main layer and its copy
    main = tables.back();
    glow_pic = std::move(glow_sheet);
    main_pic = std::move(main_sheet);
    return glow_pic && main_pic;
  }
  int Width(const std::string &s, float k) const {
    float w = 0;
    for (unsigned char c : s) if (auto i = main.find(c); i != main.end()) w += i->second.advance * k; else w += 14 * k;
    return int(w + 0.5f);
  }
  // Centred on x; y = the top of the line.
  void Draw(Pic &d, const std::string &s, int x, int y, float k, int bright = 256) {
    for (int pass = 0; pass < 2; ++pass) {
      const auto &t = pass ? main : glow;
      const Pic &sheet = pass ? main_pic : glow_pic;
      float at = x - Width(s, k) / 2.0f;
      for (unsigned char c : s) {
        const auto m = std::as_const(main).find(c), i = t.find(c);
        if (i != t.end() && i->second.w > 0) {
          const Glyph &g = i->second;
          Pic &q = kept_[{pass * 256 + c, k}];
          if (!q) q = Scale(sheet, g.x, g.y, g.w, g.h, std::max(1, int(g.w * k + 0.5f)), std::max(1, int(g.h * k + 0.5f)));
          if (pass) Over(d, q, int(at + g.ox * k + 0.5f), int(y + g.oy * k + 0.5f), bright, bright, bright);
          else Over(d, q, int(at + g.ox * k + 0.5f), int(y + g.oy * k + 0.5f), 0, 0, 0, 150);
        }
        at += (m != main.end() ? m->second.advance : 14) * k;
      }
    }
  }

 private:
  std::map<std::pair<int, float>, Pic> kept_;  // the letters at their size
};

}  // namespace bj3art
