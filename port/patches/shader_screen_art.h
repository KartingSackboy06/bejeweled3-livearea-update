// What the shader screen looks like: the title screen's sky, gem and logo at their places there; the gem is dark and fills with its own light.
#pragma once
#include "game_art.h"

namespace bj3art {

struct ShaderScreen {
  Pic frame;  // 960x544, what is on the screen
  bool Open(const char *rsb) {
    frame.w = 960, frame.h = 544;
    frame.px.assign(960 * 544 * 4, 0);
    for (size_t i = 3; i < frame.px.size(); i += 4) frame.px[i] = 255;
    back_ = frame;
    Bundle b(rsb);
    std::vector<Pic> p;
    std::vector<std::vector<uint8_t>> r;
    b.Load("BG_MAIN_MENU_FLAT_720", {"FLATTENEDPAM.PTX"}, p, r);
    if (p[0]) Over(back_, Scale(p[0], 248, 0, 640, 360, 960, 544), 0, 0, 190, 190, 190);
    b.Load("Init_720", {"INIT_720_00.PTX"}, p, r);
    if (p[0]) {
      gem_ = Scale(p[0], 0, 0, 450, 450, 338, 338);
      dark_ = gem_;
      for (size_t i = 0; i < dark_.px.size(); i += 4) {
        uint8_t *q = &dark_.px[i];
        const int l = (q[0] * 2 + q[1] * 5 + q[2]) >> 3;
        // the glow around the gem is bright where it is thin: gone in the dark one
        const int a = std::clamp((q[3] - 205) * 256 / 45, 0, 256);
        q[0] = uint8_t((l * 46 >> 8) * a >> 8), q[1] = uint8_t((l * 58 >> 8) * a >> 8), q[2] = uint8_t((l * 92 >> 8) * a >> 8), q[3] = uint8_t(q[3] * a >> 8);
      }
    }
    b.Load("Init_720_ENUS", {"INIT_720_ENUS_00.PTX", "FLAREGOTHIC55.TXT.CFW2", "FLAREGOTHIC55_LAYER0.PTX", "FLAREGOTHIC55_LAYER2.PTX"}, p, r);
    if (p[0]) logo_ = Scale(p[0], 0, 0, 830, 301, 622, 226);
    text_ = font_.Read(r[1], std::move(p[2]), std::move(p[3]));
    Over(back_, dark_, kGemX, kGemY);
    return bool(gem_) && text_;
  }
  // part: 0..1 of the gem lit; two lines of text. Only what differs from the last call is drawn: rows [first, last) of `changed`, two bands.
  struct Band { int first = 0, last = 0; } changed[2];
  void Draw(float part, const std::string &line, const std::string &small) {
    const int top = 16, bottom = 328, cut = bottom - int((bottom - top) * std::clamp(part, 0.0f, 1.0f) + 0.5f);
    const bool all = cut_ < 0 || small != small_;
    changed[0] = changed[1] = {};
    if (all) changed[0] = {0, 544};
    else if (cut != cut_) changed[0] = {kGemY + (part >= 1 ? 0 : std::min(cut, cut_)), kGemY + std::max(cut, cut_) + 3};
    if (!all && line != line_) changed[1] = {432, 480};
    cut_ = cut, line_ = line, small_ = small;
    for (const Band &b : changed) {
      if (b.first >= b.last) continue;
      frame.y0 = b.first, frame.y1 = b.last;
      std::memcpy(frame.at(0, b.first), back_.at(0, b.first), size_t(b.last - b.first) * 960 * 4);
      if (part > 0) Over(frame, gem_, kGemX, kGemY, 256, 256, 256, 256, part >= 1 ? 0 : cut);
      for (int k = 0; k < 3 && part > 0 && part < 1; ++k) Glint(cut + k, 90 - 25 * k);
      Over(frame, logo_, kLogoX, kLogoY);
      if (!text_) continue;
      font_.Draw(frame, line, 480, 436, 0.62f);
      font_.Draw(frame, small, 480, 486, 0.42f, 215);
    }
  }

 private:
  static constexpr int kGemX = 317, kGemY = 112, kLogoX = 168, kLogoY = 92;  // as on the title screen
  void Glint(int row, int add) {  // the edge of the light
    if (row < 0 || row >= gem_.h || kGemY + row < frame.y0 || kGemY + row >= frame.y1) return;
    for (int x = 0; x < gem_.w; ++x) {
      if (gem_.at(x, row)[3] < 250) continue;
      uint8_t *t = frame.at(kGemX + x, kGemY + row);
      for (int k = 0; k < 3; ++k) t[k] = uint8_t(std::min(255, t[k] + add));
    }
  }
  Pic back_, gem_, dark_, logo_;
  Font font_;
  bool text_ = false;
  int cut_ = -1;
  std::string line_, small_;
};

}  // namespace bj3art
