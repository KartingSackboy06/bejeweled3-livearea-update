
// bejeweled3-vita (apply_vita_ball_mesh.py, 2026-12-19): the glass mesh of the menus' crystal balls (829FEE20).
// 10 rings of 30 points, bent by the ball's zoom curve, drawn as nine strips. The game works out the angles and powers again for
// every ball and frame; here they come from tables. The sines are taken from the first ball the game's own code has drawn.
// Off: noballmesh.txt. ballcheck.txt: the game's code draws, every strip is compared with this one.
namespace {
struct BallMesh {
  bool learned = false;
  float a[30], b[30], p[30];  // the game's two angle tables (widget +1680, +1804); the power that bends the outline
  alignas(16) uint32_t v[10][30][8];  // big-endian, as the game's vertices: x, y, 0, 1, colour, 0, u, v
} g_ball;
inline uint32_t BallBits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return __builtin_bswap32(u); }
inline float BallFloat(uint32_t be) { float f; be = __builtin_bswap32(be); std::memcpy(&f, &be, 4); return f; }
bool BallFile(const char* name) { std::FILE* f = std::fopen(name, "rb"); if (f) std::fclose(f); return f != nullptr; }
}  // namespace
// 0: the game's code, 1: this one, 2: the game's code, compared.
int Bejeweled3BallMode() {
  static const bool off = BallFile("ux0:data/bejeweled3/noballmesh.txt"), check = BallFile("ux0:data/bejeweled3/ballcheck.txt");
  return off || !g_ball.learned ? 0 : check ? 2 : 1;
}
void Bejeweled3BallLearn(uint8_t* base, uint32_t widget) {
  if (g_ball.learned) return;
  for (uint32_t k = 0; k < 30; ++k) { g_ball.a[k] = FxLoadF(base, widget + 1680 + 4 * k); g_ball.b[k] = FxLoadF(base, widget + 1804 + 4 * k); }
  const bool cosine = g_ball.a[0] > 0.5f;
  for (uint32_t k = 0; k < 30; ++k) {
    const float a = (float(k) + 0.5f) * 0.0333333351f * 6.28318024f * 2.0f;
    g_ball.p[k] = std::pow(std::fabs(cosine ? std::cos(a) : std::sin(a)), 6.0f);
  }
  g_ball.learned = true;
}
// zoom: the curve at widget +368; size, shift, half the screen's width and height, and the two factors of the glass: from the game's code.
void Bejeweled3BallMesh(uint8_t* base, uint32_t widget, uint32_t g, double zoom, double size, double shift, uint64_t u0_bits,
                        uint64_t half_h, uint64_t half_w, uint64_t fy_bits, uint64_t fx_bits) {
  auto num = [](uint64_t bits) { double d; std::memcpy(&d, &bits, 8); return float(d); };
  const float z = float(zoom), rest = 1.0f - z, gx = FxLoadF(base, g + 8), gy = FxLoadF(base, g + 12);
  const float clear = FxLoadF(base, widget + 1360), hw = num(half_w), hh = num(half_h), u1 = num(u0_bits) + float(shift);
  const float fx = num(fx_bits), fy = num(fy_bits);
  float bend[30];
  for (int k = 0; k < 30; ++k) bend[k] = 1.0f + 0.2f * (g_ball.p[k] * z);
  const uint32_t one = BallBits(1.0f);
  for (int i = 0; i < 10; ++i) {
    const float raw = float(i) * 0.13333334f, pw = rest == 0.0f ? raw : std::pow(raw, rest + 1.0f);
    const float alpha = i == 9 ? 1.0f - rest * 10.0f : clear + (1.0f - clear) * z - rest * (pw * 0.5f);
    const float r = float(size) * raw, t = pw * (z * 0.25f + 0.75f);
    const uint32_t colour = __builtin_bswap32(uint32_t(int32_t(std::max(alpha, 0.0f) * 255.0f)) << 24 | 0xFFFFFFu);
    const float rx = r * hw, ry = r * hh, tx = t * fx * 0.5f, ty = t * fy * 0.5f;
    for (int k = 0; k < 30; ++k) {
      const float sx = bend[k] * g_ball.b[k], sy = bend[k] * g_ball.a[k];
      uint32_t* const o = g_ball.v[i][k];
      o[0] = BallBits(sx * rx + gx); o[1] = BallBits(sy * ry + gy); o[2] = 0; o[3] = one;
      o[4] = colour; o[5] = 0; o[6] = BallBits(sx * tx + 0.5f + u1); o[7] = BallBits(sy * ty + 0.5f);
    }
  }
}
void Bejeweled3BallStrip(uint8_t* base, uint32_t ring, uint32_t to) {  // 62 points: this ring and the next, in turn, closed
  uint8_t* o = ::rex::memory::GuestPtr(base, to);
  for (int m = 0; m < 31; ++m, o += 64) {
    const int k = m == 30 ? 0 : m;
    std::memcpy(o, g_ball.v[ring][k], 32);
    std::memcpy(o + 32, g_ball.v[ring + 1][k], 32);
  }
}
void Bejeweled3BallCompare(uint8_t* base, uint32_t ring, uint32_t at) {
  static uint32_t strips = 0, bad = 0;
  static float place = 0.0f, glass = 0.0f;
  static int32_t light = 0;
  float worst = 0.0f;
  for (uint32_t m = 0; m < 62; ++m) {
    uint32_t theirs[8];
    std::memcpy(theirs, ::rex::memory::GuestPtr(base, at + 32 * m), 32);
    const uint32_t* const mine = g_ball.v[ring + (m & 1)][m / 2 % 30];
    const float d = std::max(std::fabs(BallFloat(theirs[0]) - BallFloat(mine[0])), std::fabs(BallFloat(theirs[1]) - BallFloat(mine[1])));
    const float t = std::max(std::fabs(BallFloat(theirs[6]) - BallFloat(mine[6])), std::fabs(BallFloat(theirs[7]) - BallFloat(mine[7])));
    const uint32_t ct = __builtin_bswap32(theirs[4]), cm = __builtin_bswap32(mine[4]);
    const int32_t c = std::abs(int32_t(ct >> 24) - int32_t(cm >> 24));
    const bool rest = theirs[2] == mine[2] && theirs[3] == mine[3] && theirs[5] == mine[5] && (ct & 0xFFFFFF) == (cm & 0xFFFFFF);
    if (!(d < 0.05f) || !(t < 0.0005f) || c > 1 || !rest) worst = 1.0f;
    place = std::max(place, d); glass = std::max(glass, t); light = std::max(light, c);
  }
  bad += worst > 0.0f;
  if (++strips == 90 || strips % 900 == 0 || (worst > 0.0f && bad <= 5))
    REXLOG_INFO("[ballmeshcheck] {} strips, {} bad; furthest off: {:.5f} pixels, {:.7f} of the picture, {} of 255 alpha", strips, bad, place, glass, light);
}
