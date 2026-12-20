// bejeweled3-vita (apply_vita_recover_dxt.py, 2026-12-20): the game reads a picture's pixels back from its texture (82560360: Image::GetBits) only when
// the texture is 32-bit; anything else gives zeros. tools/rsb_vita_repack.py stores most pictures as DXT5, so the patterns the game paints its
// announcements with (IMAGE_INFERNO_TEXT_CYCLE "MULTIPLIER 2x", IMAGE_DIAMOND_MINE_TEXT_CYCLE) came out black. Here DXT5 is unpacked as well.
extern "C" REX_FUNC(sub_82302950);  // D3DTexture: LockRect
extern "C" REX_FUNC(sub_823011A8);  // D3DTexture: UnlockRect
// r4: the picture (+8 its texture data, +44 / +48 size, +88 the pixels wanted). True: done, r3 = 1.
bool Bj3RecoverDxt(PPCContext& ctx, uint8_t* base) {
  const uint32_t image = ctx.r4.u32, data = BgLoad32(base, image + 8), w = BgLoad32(base, image + 44), h = BgLoad32(base, image + 48), out = BgLoad32(base, image + 88);
  if (!data || !out || !w || !h || w > 4096 || h > 4096 || BgLoad32(base, data + 264) == 1 || BgLoad32(base, data + 264) == 16) return false;
  const uint32_t parts = BgLoad32(base, data + 4), texture = parts ? BgLoad32(base, parts) : 0;
  if (!texture || (BgLoad32(base, texture + 32) & 63) != 20) return false;  // the fetch constant's format: DXT4/5
  const PPCContext saved = ctx;
  const uint32_t sp = ctx.r1.u32, frame = sp - 192, rect = frame + 128;
  BgStore32(base, frame, sp);
  ctx.r1.u32 = frame;
  FxCall(ctx, base, sub_82302950, texture, 0, rect, 0, 16);  // 16: read only
  const uint32_t pitch = BgLoad32(base, rect), bits = BgLoad32(base, rect + 4);
  const bool ok = bits && pitch >= (w + 3) / 4 * 16;
  for (uint32_t by = 0; ok && by < h; by += 4) {
    for (uint32_t bx = 0; bx < w; bx += 4) {
      const uint8_t* const s = ::rex::memory::GuestPtr(base, bits + by / 4 * pitch + bx / 4 * 16);
      uint8_t b[16];
      for (uint32_t i = 0; i < 16; ++i) b[i] = s[i ^ 1];  // 8in16
      uint32_t al[8] = {b[0], b[1]}, c[4][3];
      for (uint32_t i = 2; i < 8; ++i) al[i] = al[0] > al[1] ? ((8 - i) * al[0] + (i - 1) * al[1]) / 7 : i == 6 ? 0 : i == 7 ? 255 : ((6 - i) * al[0] + (i - 1) * al[1]) / 5;
      for (uint32_t i = 0; i < 2; ++i) {
        const uint32_t v = b[8 + 2 * i] | uint32_t(b[9 + 2 * i]) << 8, r = v >> 11, g = v >> 5 & 63, bl = v & 31;
        c[i][0] = r << 3 | r >> 2, c[i][1] = g << 2 | g >> 4, c[i][2] = bl << 3 | bl >> 2;
      }
      for (uint32_t i = 0; i < 3; ++i) c[2][i] = (2 * c[0][i] + c[1][i]) / 3, c[3][i] = (c[0][i] + 2 * c[1][i]) / 3;
      uint64_t ai = 0;
      for (uint32_t i = 0; i < 6; ++i) ai |= uint64_t(b[2 + i]) << 8 * i;
      const uint32_t ci = b[12] | uint32_t(b[13]) << 8 | uint32_t(b[14]) << 16 | uint32_t(b[15]) << 24;
      for (uint32_t k = 0; k < 16; ++k) {
        const uint32_t x = bx + (k & 3), y = by + k / 4;
        if (x >= w || y >= h) continue;
        const uint32_t* const p = c[ci >> 2 * k & 3];
        BgStore32(base, out + (y * w + x) * 4, al[ai >> 3 * k & 7] << 24 | p[0] << 16 | p[1] << 8 | p[2]);
      }
    }
  }
  FxCall(ctx, base, sub_823011A8, texture, 0);
  REXLOG_INFO("[recover] a packed picture of {}x{} read back: {} (first pixel {:08X}, middle {:08X})", w, h, ok ? "ok" : "no", BgLoad32(base, out), BgLoad32(base, out + (h / 2 * w) * 4));
  ctx = saved;
  ctx.r3.u64 = ok;
  return ok;
}
