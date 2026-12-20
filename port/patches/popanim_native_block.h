// apply_vita_popanim.py: the animation player's drawing (PopAnim, sub_82425EB8 with sub_82424C18's plain case), see there.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
REX_EXTERN(__imp__sub_8240BB58);  // Graphics::SetColor
REX_EXTERN(__imp__sub_8240DBC0);  // a turned picture
REX_EXTERN(sub_8240BBA0);         // a picture at whole pixels
REX_EXTERN(sub_8240C370);         // ... at broken ones
REX_EXTERN(sub_8240C508);         // ... through a matrix
REX_EXTERN(sub_82424A68);         // the effects fastened to it
REX_EXTERN(sub_82424C18);         // an object's place and colour between two frames
void Bj3PopAnimLog(uint32_t draws, uint32_t bad, int kind, uint32_t img, const float* want, const float* got);
namespace bejeweled3::popanim {
inline bool Switch(const char* path) { std::FILE* f = std::fopen(path, "rb"); if (f) std::fclose(f); return f != nullptr; }
inline const bool kOn = !Switch("ux0:data/bejeweled3/nopopanim.txt"), kCheck = Switch("ux0:data/bejeweled3/popanimcheck.txt");
struct Mat { float m[9]; };
struct Shown { int kind; uint32_t img; int32_t rect[4], colour[4], mode; float at[9]; };
inline std::vector<Shown>* g_list;  // check mode: what the native version would draw; the game's version then draws and is compared
inline size_t g_next;
inline uint32_t g_draws, g_bad;

inline float F(uint8_t* base, uint32_t a) { const uint32_t v = REX_LOAD_U32(a); float f; std::memcpy(&f, &v, 4); return f; }
inline void SF(uint8_t* base, uint32_t a, float f) { uint32_t v; std::memcpy(&v, &f, 4); REX_STORE_U32(a, v); }
inline Mat Load(uint8_t* base, uint32_t a) { Mat r; for (uint32_t i = 0; i < 9; ++i) r.m[i] = F(base, a + 4 * i); return r; }
inline void Store(uint8_t* base, uint32_t a, const Mat& m) { for (uint32_t i = 0; i < 9; ++i) SF(base, a + 4 * i, m.m[i]); }
inline Mat Mul(const Mat& a, const Mat& b) {  // sub_822DFF80
  Mat r;
  for (int i = 0; i < 9; i += 3) for (int j = 0; j < 3; ++j) r.m[i + j] = a.m[i] * b.m[j] + a.m[i + 1] * b.m[3 + j] + a.m[i + 2] * b.m[6 + j];
  return r;
}
inline Mat Plain(const Mat& a, const Mat& b) {  // sub_824243A8: both without a third row
  return {{a.m[0] * b.m[0] + a.m[1] * b.m[3], a.m[0] * b.m[1] + a.m[1] * b.m[4], a.m[0] * b.m[2] + a.m[1] * b.m[5] + a.m[2],
           a.m[3] * b.m[0] + a.m[4] * b.m[3], a.m[3] * b.m[1] + a.m[4] * b.m[4], a.m[3] * b.m[2] + a.m[4] * b.m[5] + a.m[5], 0.0f, 0.0f, 1.0f}};
}
struct Args { uint32_t self, g, inst, matrix, colour; bool add, held; };

// true: drawn. r3 self, r4 Graphics, r5 the sprite's state, r6 a matrix or 0, r7 its colour, r8 additive, r9 held on this frame
inline bool Draw(PPCContext& ctx, uint8_t* base) {
  if (!kOn) return false;
  const PPCContext saved = ctx;
  const Args a{ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, (ctx.r8.u32 & 255) != 0, (ctx.r9.u32 & 255) != 0};
  if (REX_LOAD_U8(a.self + 2987)) return false;  // the game's own debugging colours
  const uint32_t sp = saved.r1.u32, frame = (sp - 448) & ~15u, gm = frame + 256, gx = frame + 304, gc = frame + 352, gr = frame + 368;
  REX_STORE_U32(frame, sp);
  const bool dry = g_list != nullptr;  // check mode, see Check
  auto begin = [&] { ctx = saved; ctx.r1.u64 = frame; };
  auto fastened = [&](uint32_t front) {
    if (dry || REX_LOAD_U32(a.inst + 100) == REX_LOAD_U32(a.inst + 104)) return;
    begin();
    ctx.r8.u64 = front;
    ctx.lr = 0x82425EF0u;
    sub_82424A68(ctx, base);
  };
  fastened(0);
  const uint32_t listener = REX_LOAD_U32(a.self + 164), host = REX_LOAD_U32(a.self + 160);
  const uint32_t def = REX_LOAD_U32(a.inst + 96), frames = REX_LOAD_U32(def + 4), now = frames + uint32_t(int32_t(F(base, a.inst + 12)) * 36);
  const bool held = a.held || int32_t(REX_LOAD_U32(a.inst + 8)) > 0 || REX_LOAD_U8(now + 16);
  const float scale = F(base, a.self + 220), shrink = F(base, a.self + 224);
  const bool between = REX_LOAD_U8(a.self + 2984) && !held, smooth = REX_LOAD_U32(a.self + 184) == 1;
  const Mat own = Load(base, a.self + 2928);
  Mat front = own;  // own * scale
  if (scale != 1.0f) for (int i = 0; i < 9; i += 3) front.m[i] *= scale, front.m[i + 1] *= scale;
  const Mat given = a.matrix ? Load(base, a.matrix) : front;
  int32_t tint[4];
  for (uint32_t i = 0; i < 4; ++i) tint[i] = int32_t(REX_LOAD_U32(a.colour + 4 * i));
  for (int32_t n = 0; n < (int32_t(REX_LOAD_U32(now + 4)) - int32_t(REX_LOAD_U32(now))) / 100; ++n) {
    const uint32_t o = REX_LOAD_U32(now) + uint32_t(n) * 100, obj = REX_LOAD_U32(a.inst + 80) + REX_LOAD_U32(o + 4) * 120;
    if (listener && !dry && REX_LOAD_U8(obj + 116)) {
      begin();
      ctx.r3.u64 = listener, ctx.r4.u64 = host, ctx.r5.u64 = a.g, ctx.r6.u64 = a.inst, ctx.r7.u64 = obj, ctx.r8.u64 = a.matrix, ctx.r9.u64 = a.colour;
      REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(listener) + 8));
      REX_STORE_U8(obj + 116, ctx.r3.u8);
    }
    const bool nested = REX_LOAD_U8(o + 8);
    Mat t;
    int32_t c[4];
    if (nested) {
      const uint32_t sprite = REX_LOAD_U32(obj + 4);
      t = Load(base, sprite + 28);
      for (uint32_t i = 0; i < 4; ++i) c[i] = int32_t(REX_LOAD_U32(sprite + 64 + 4 * i));
    } else if (between) {
      begin();
      ctx.r3.u64 = a.self, ctx.r4.u64 = a.inst, ctx.r5.s64 = n, ctx.r6.u64 = held, ctx.r7.u64 = gx, ctx.r8.u64 = gc;
      ctx.lr = 0x82426098u;
      sub_82424C18(ctx, base);
      t = Load(base, gx);
      for (uint32_t i = 0; i < 4; ++i) c[i] = int32_t(REX_LOAD_U32(gc + 4 * i));
    } else {
      t = Mul(Load(base, obj + 64), Load(base, o + 28));
      for (uint32_t i = 0; i < 4; ++i) c[i] = int32_t(REX_LOAD_U32(o + 84 + 4 * i));
      const float whole = F(base, a.self + 404);
      if (REX_LOAD_U8(obj + 60) && whole != 0.0f && REX_LOAD_U32(a.self + 396) == a.inst) {  // blending over from the last animation
        const float k = F(base, a.self + 408) / whole, l = 1.0f - k;
        const Mat was = Load(base, obj + 8);
        Mat r{{0, 0, 0, 0, 0, 0, 0, 0, 1}};
        for (int i = 0; i < 6; ++i) r.m[i] = was.m[i] * l + t.m[i] * k;
        t = r;
        for (uint32_t i = 0; i < 4; ++i) c[i] = int32_t(float(int32_t(REX_LOAD_U32(obj + 44 + 4 * i))) * l + float(c[i]) * k + 0.5f);
      }
    }
    Mat m;
    if (!a.matrix && scale != 1.0f) m = Plain(front, t);
    else if (a.matrix && !nested) m = Plain(given, t);
    else m = Mul(front, t);
    for (uint32_t i = 0; i < 4; ++i) c[i] = int32_t(uint32_t(REX_LOAD_U32(obj + 100 + 4 * i)) * uint32_t(tint[i]) * uint32_t(c[i])) / 65025;
    if (c[3] == 0) continue;
    auto colour = [&] { for (uint32_t i = 0; i < 4; ++i) REX_STORE_U32(gc + 4 * i, uint32_t(c[i])); };
    const bool add = REX_LOAD_U8(o + 9) || a.add;
    if (nested) {
      if (dry) continue;  // its own call is checked by itself
      Store(base, gm, m);
      colour();
      begin();
      ctx.r3.u64 = a.self, ctx.r4.u64 = a.g, ctx.r5.u64 = REX_LOAD_U32(obj + 4), ctx.r6.u64 = gm, ctx.r7.u64 = gc, ctx.r8.u64 = add, ctx.r9.u64 = held;
      ctx.lr = 0x8242628Cu;
      REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(a.self) + 324));
    } else {
      const uint32_t image = REX_LOAD_U32(a.self + 380) + REX_LOAD_U32(o + 12) * 100;
      const Mat placed = Plain(m, Load(base, image + 64));
      for (uint32_t k = 0;; ++k) {
        Mat x = placed;
        const uint32_t first = REX_LOAD_U32(image), many = REX_LOAD_U32(o + 20);
        const int32_t pictures = (int32_t(REX_LOAD_U32(image + 4)) - int32_t(first)) / 12;
        const bool own_picture = many != 0 && pictures != 1;
        const uint32_t p = REX_LOAD_U32(first + (own_picture ? many * 12 : 0)), img = p ? REX_LOAD_U32(p) : 0;
        if (!img) break;  // (the game would fault)
        const int32_t cel = own_picture ? 0 : int32_t(many), cols = int32_t(REX_LOAD_U32(img + 56)), rows = int32_t(REX_LOAD_U32(img + 52));
        if (cols <= 0 || rows <= 0) break;
        const int32_t w = int32_t(REX_LOAD_U32(img + 44)) / cols, h = int32_t(REX_LOAD_U32(img + 48)) / rows;
        int32_t rect[4] = {cel % cols * w, cel / cols * h, w, h};
        if (REX_LOAD_U8(o + 64)) for (uint32_t i = 0; i < 4; ++i) rect[i] = int32_t(REX_LOAD_U32(o + 68 + 4 * i));
        if (shrink != 1.0f) for (int i : {0, 1, 3, 4}) x.m[i] *= 1.0f / shrink;
        const int32_t mode = add ? 1 : int32_t(REX_LOAD_U32(image + 60));
        uint32_t answer = 0;
        if (!dry) {
          REX_STORE_U8(a.g + 104, 1);
          colour();
          begin();
          ctx.r3.u64 = a.g, ctx.r4.u64 = gc;
          ctx.lr = 0x8242637Cu;
          __imp__sub_8240BB58(ctx, base);
          REX_STORE_U32(a.g + 100, uint32_t(mode));
          if (listener && REX_LOAD_U8(obj + 117)) {
            Store(base, gx, x);
            begin();
            ctx.r3.u64 = listener, ctx.r4.u64 = host, ctx.r5.u64 = a.inst, ctx.r6.u64 = obj, ctx.r7.u64 = gx, ctx.r8.u64 = img, ctx.r9.u64 = a.g, ctx.r10.u64 = k;
            REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(listener) + 16));
            answer = ctx.r3.u32;
            if (!answer) REX_STORE_U8(obj + 117, 0);
            if (answer == 2) break;
            x = Load(base, gx);
          }
          for (uint32_t i = 0; i < 4; ++i) REX_STORE_U32(gr + 4 * i, uint32_t(rect[i]));
        }
        Shown s{0, img, {rect[0], rect[1], rect[2], rect[3]}, {c[0], c[1], c[2], c[3]}, mode, {}};
        begin();
        ctx.r3.u64 = a.g, ctx.r4.u64 = img;
        if (!(std::fabs(x.m[0] - 1.0f) > 0.001) && !(std::fabs(x.m[1]) > 0.001) && !(std::fabs(x.m[3]) > 0.001) && !(std::fabs(x.m[4] - 1.0f) > 0.001)) {
          const int32_t ix = int32_t(x.m[2]), iy = int32_t(x.m[5]);
          if (!(std::fabs(x.m[2] - float(ix)) > 0.001f) && !(std::fabs(x.m[5] - float(iy)) > 0.001f)) {
            s.kind = 1, s.at[0] = float(ix), s.at[1] = float(iy);
            if (!dry) ctx.r5.s64 = ix, ctx.r6.s64 = iy, ctx.r7.u64 = gr, ctx.lr = 0x82426654u, sub_8240BBA0(ctx, base);
          } else {
            s.kind = 2, s.at[0] = x.m[2], s.at[1] = x.m[5];
            if (!dry) ctx.f1.f64 = x.m[2], ctx.f2.f64 = x.m[5], ctx.r7.u64 = gr, ctx.lr = 0x824266BCu, sub_8240C370(ctx, base);
          }
        } else if (!smooth && !(x.m[0] == x.m[4] && x.m[1] == -x.m[3] && std::fabs(double(x.m[1] * x.m[1] + x.m[0] * x.m[0]) - 1.0) < 0.01)) {
          const float dx = float(rect[2]) * 0.5f, dy = float(rect[3]) * 0.5f;
          for (int i = 0; i < 9; i += 3) x.m[i + 2] += x.m[i] * dx + x.m[i + 1] * dy;
          s.kind = 3, std::memcpy(s.at, x.m, sizeof s.at);
          if (!dry) {
            Store(base, gx, x);
            ctx.f1.f64 = 0.0, ctx.f2.f64 = 0.0, ctx.r5.u64 = gx, ctx.r6.u64 = gr, ctx.lr = 0x824267B0u;
            sub_8240C508(ctx, base);
          }
        } else {
          const float angle = std::atan2(x.m[1], x.m[0]), co = std::cos(angle), si = -std::sin(angle), pw = float(rect[2]), ph = float(rect[3]);
          const float px = x.m[2] + pw * co * 0.5f - ph * si * 0.5f - pw * 0.5f, py = x.m[5] + (ph * co + pw * si) * 0.5f - ph * 0.5f;
          s.kind = 4, s.at[0] = px, s.at[1] = py, s.at[2] = angle;
          if (!dry) ctx.f1.f64 = px, ctx.f2.f64 = py, ctx.f3.f64 = angle, ctx.r8.u64 = gr, ctx.lr = 0x824268D8u, __imp__sub_8240DBC0(ctx, base);
        }
        if (dry) g_list->push_back(s);
        if (answer != 3) break;
      }
    }
    if (listener && !dry && REX_LOAD_U8(obj + 118)) {
      begin();
      ctx.r3.u64 = listener, ctx.r4.u64 = host, ctx.r5.u64 = a.g, ctx.r6.u64 = a.inst, ctx.r7.u64 = obj, ctx.r8.u64 = a.matrix, ctx.r9.u64 = a.colour;
      REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(listener) + 12));
      REX_STORE_U8(obj + 118, ctx.r3.u8);
    }
  }
  fastened(1);
  if (!dry) REX_STORE_U8(a.g + 104, 0), REX_STORE_U32(a.g + 100, 0);
  ctx = saved;
  return true;
}

// check mode: the native version notes its draws, the game's version draws and every draw is compared (Seen). Nested animations are checked by themselves.
struct Check {
  std::vector<Shown> mine, *list = nullptr;
  size_t next = 0;
  bool on = false;
  Check(PPCContext& ctx, uint8_t* base) {
    if (!kCheck || !kOn) return;
    auto* const was = g_list;
    list = was, next = g_next;
    g_list = &mine;
    on = Draw(ctx, base);
    g_list = on ? &mine : nullptr, g_next = 0;
  }
  ~Check() {
    if (!kCheck || !kOn) return;
    if (on && g_next != mine.size()) Bj3PopAnimLog(g_draws, ++g_bad, 0, uint32_t(mine.size()), nullptr, nullptr);
    g_list = list, g_next = next;
  }
};
inline void Seen(PPCContext& ctx, uint8_t* base, int kind, uint32_t rect) {
  if (!kCheck || !kOn || !g_list) return;
  Shown w{kind, ctx.r4.u32, {}, {}, int32_t(REX_LOAD_U32(ctx.r3.u32 + 100)), {}};
  for (uint32_t i = 0; i < 4; ++i) w.rect[i] = int32_t(REX_LOAD_U32(rect + 4 * i)), w.colour[i] = int32_t(REX_LOAD_U32(ctx.r3.u32 + 80 + 4 * i));
  if (kind == 1) w.at[0] = float(ctx.r5.s32), w.at[1] = float(ctx.r6.s32);
  else if (kind == 3) { const Mat m = Load(base, ctx.r5.u32); std::memcpy(w.at, m.m, sizeof w.at); }
  else w.at[0] = float(ctx.f1.f64), w.at[1] = float(ctx.f2.f64), w.at[2] = kind == 4 ? float(ctx.f3.f64) : 0.0f;
  ++g_draws;
  bool ok = g_next < g_list->size();
  static const Shown none{};
  const Shown& s = ok ? (*g_list)[g_next++] : none;
  ok = ok && s.kind == w.kind && s.img == w.img && s.mode == w.mode && !std::memcmp(s.rect, w.rect, 16) && !std::memcmp(s.colour, w.colour, 16);
  for (int i = 0; i < 9 && ok; ++i) ok = std::fabs(s.at[i] - w.at[i]) < 0.01f;
  if (!ok) ++g_bad;
  if (!ok ? g_bad < 40 : g_draws % 2000 == 1) Bj3PopAnimLog(g_draws, g_bad, ok ? -1 : s.kind * 10 + kind, w.img, w.at, s.at);
}
}  // namespace bejeweled3::popanim
