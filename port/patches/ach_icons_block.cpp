// The Achievements box's pictures (2026-12-22, the user: "show the achievements icon, and the achievement name, and the trophy icon instead" of the
// gamerscore, which means nothing on the Vita). The game draws the box and its text (bejeweled3_frame_hooks.cpp, "achievements box", from
// patches/ach_menu_block.h); the game can only draw its own pictures, so the achievement's icon (the title's XDBF image, through the SDK's
// AchievementIconCache: the same art as the trophy pack's TROPxxx.PNG) and the trophy cup in the trophy's grade colour go on ImGui's layer, at the
// places the box gives (bj3_ach_icon_rows, 1280 x 720). The cup is drawn from shapes here, not a picture. ImGui frames only while the box is open.
// Written by patches/apply_vita_ach_menu.py.
#include <algorithm>
#include <functional>
#include <memory>

#include <imgui.h>
#include <imgui_internal.h>  // ShadeVertsLinearColorGradientKeepAlpha

#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/image_decode.h>
#include <rex/ui/overlay/achievement_icon_cache.h>

#include "select_glyph_png.h"

struct Bj3AchIconRow { uint32_t id; int grade, got, x, y, icon, cup_x, cup_y, cup; };
extern "C" int bj3_ach_icon_rows(Bj3AchIconRow* out, int room);
extern "C" int bj3_ach_menu_open(void);
extern "C" int bj3_ach_page_arrows(int* out);  // up arrow's middle x, y, size, down arrow's middle x, y (1280 x 720); 0 = none
extern "C" int bj3_select_glyph(int* x, int* y);  // the main menu's hint's SELECT glyph: its alpha (0 none), its place (1280 x 720)

namespace bejeweled3 {
namespace {

// A trophy cup at (x, y), s across, in the PlayStation trophy's shape: a lip, a bowl curving into a thin stem, loop handles, a small neck on a
// wide block; the left half lighter (the PlayStation icon's two faces), a dark edge. Drawn from shapes (no picture of Sony's).
void Cup(ImDrawList* d, float x, float y, float s, int grade, bool got) {
  // Metal shading as the PlayStation trophy icon (2026-12-22, the user: "make the trophy texture gradient like the PS trophy"): each face goes
  // from a bright top to a deep bottom, the left face lighter than the right; a dark edge round it all.
  struct Tone { ImU32 top, bottom, ltop, lbottom, edge; };
  Tone t;
  switch (grade) {
    case 'G': t = {IM_COL32(255, 226, 120, 255), IM_COL32(168, 104, 8, 255), IM_COL32(255, 246, 196, 255), IM_COL32(222, 158, 36, 255), IM_COL32(96, 60, 4, 255)}; break;
    case 'S': t = {IM_COL32(232, 238, 246, 255), IM_COL32(112, 120, 134, 255), IM_COL32(255, 255, 255, 255), IM_COL32(170, 178, 192, 255), IM_COL32(64, 70, 80, 255)}; break;
    default: t = {IM_COL32(232, 158, 104, 255), IM_COL32(118, 56, 20, 255), IM_COL32(250, 196, 150, 255), IM_COL32(168, 92, 44, 255), IM_COL32(74, 36, 12, 255)}; break;
  }
  if (!got) t = {IM_COL32(186, 180, 172, 140), IM_COL32(108, 102, 96, 140), IM_COL32(206, 200, 194, 140), IM_COL32(140, 134, 128, 140), IM_COL32(90, 84, 78, 140)};
  const ImU32 white = got ? IM_COL32(255, 255, 255, 255) : IM_COL32(255, 255, 255, 140);
  auto P = [&](float u, float v) { return ImVec2(x + u * s, y + v * s); };
  const float hw = std::max(1.5f, s * 0.065f);
  auto shapes = [&](ImU32 c, bool handles) {
    if (handles) {  // loops from the lip out and down into the bowl
      d->AddBezierCubic(P(0.24f, 0.15f), P(0.02f, 0.12f), P(0.02f, 0.40f), P(0.33f, 0.42f), c, hw, 20);
      d->AddBezierCubic(P(0.76f, 0.15f), P(0.98f, 0.12f), P(0.98f, 0.40f), P(0.67f, 0.42f), c, hw, 20);
    }
    d->PathClear();  // the bowl
    d->PathLineTo(P(0.22f, 0.11f));
    d->PathLineTo(P(0.78f, 0.11f));
    d->PathBezierCubicCurveTo(P(0.78f, 0.36f), P(0.64f, 0.52f), P(0.545f, 0.56f), 16);
    d->PathLineTo(P(0.455f, 0.56f));
    d->PathBezierCubicCurveTo(P(0.36f, 0.52f), P(0.22f, 0.36f), P(0.22f, 0.11f), 16);
    d->PathFillConvex(c);
    d->AddRectFilled(P(0.18f, 0.06f), P(0.82f, 0.12f), c, s * 0.02f);   // the lip
    d->AddRectFilled(P(0.46f, 0.55f), P(0.54f, 0.67f), c);              // the stem
    d->AddRectFilled(P(0.36f, 0.66f), P(0.64f, 0.73f), c);              // the neck
    d->AddRectFilled(P(0.27f, 0.73f), P(0.73f, 0.90f), c, s * 0.015f);  // the block
  };
  // the edge: the shapes a little larger behind, then the faces
  d->AddBezierCubic(P(0.24f, 0.15f), P(0.02f, 0.12f), P(0.02f, 0.40f), P(0.33f, 0.42f), t.edge, hw + 2.0f, 20);
  d->AddBezierCubic(P(0.76f, 0.15f), P(0.98f, 0.12f), P(0.98f, 0.40f), P(0.67f, 0.42f), t.edge, hw + 2.0f, 20);
  d->AddRect(P(0.18f, 0.06f), P(0.82f, 0.12f), t.edge, s * 0.02f, 0, 2.0f);
  d->AddRect(P(0.27f, 0.73f), P(0.73f, 0.90f), t.edge, s * 0.015f, 0, 2.0f);
  d->AddRect(P(0.36f, 0.66f), P(0.64f, 0.73f), t.edge, 0.0f, 0, 2.0f);
  d->PathClear();
  d->PathLineTo(P(0.22f, 0.11f));
  d->PathLineTo(P(0.78f, 0.11f));
  d->PathBezierCubicCurveTo(P(0.78f, 0.36f), P(0.64f, 0.52f), P(0.545f, 0.56f), 16);
  d->PathLineTo(P(0.545f, 0.67f));
  d->PathLineTo(P(0.455f, 0.67f));
  d->PathLineTo(P(0.455f, 0.56f));
  d->PathBezierCubicCurveTo(P(0.36f, 0.52f), P(0.22f, 0.36f), P(0.22f, 0.11f), 16);
  d->PathStroke(t.edge, ImDrawFlags_Closed, 2.0f);
  // the faces drawn white, then shaded top to bottom (ImGui keeps the alpha)
  int v0 = d->VtxBuffer.Size;
  shapes(white, true);
  ImGui::ShadeVertsLinearColorGradientKeepAlpha(d, v0, d->VtxBuffer.Size, P(0.5f, 0.06f), P(0.5f, 0.90f), t.top, t.bottom);
  d->PushClipRect(P(0.0f, 0.0f), P(0.5f, 1.0f), true);  // the lighter left face
  v0 = d->VtxBuffer.Size;
  shapes(white, true);
  ImGui::ShadeVertsLinearColorGradientKeepAlpha(d, v0, d->VtxBuffer.Size, P(0.3f, 0.06f), P(0.5f, 0.90f), t.ltop, t.lbottom);
  d->PopClipRect();
}

class AchIcons final : public rex::ui::ImGuiDialog {
 public:
  AchIcons(rex::ui::ImGuiDrawer* drawer, std::function<rex::ui::ImmediateDrawer*()> immediate, std::function<rex::Runtime*()> runtime)
      : ImGuiDialog(drawer), immediate_(std::move(immediate)), runtime_(std::move(runtime)) {}
  bool WantsFrame() const override { return bj3_ach_menu_open() != 0 || bj3_select_glyph(nullptr, nullptr) > 0; }

 protected:
  void OnDraw(ImGuiIO& io) override {
    rex::ui::ImmediateDrawer* immediate = immediate_ ? immediate_() : nullptr;
    int gx = 0, gy = 0;
    if (const int ga = bj3_select_glyph(&gx, &gy); ga > 0 && immediate) {  // our own art (patches/select_glyph_png.h), made once
      if (!glyph_ && !glyph_tried_) {
        glyph_tried_ = true;
        int w = 0, h = 0;
        std::vector<uint8_t> rgba = rex::ui::DecodeImageRGBA(kBj3SelectGlyphPng, sizeof(kBj3SelectGlyphPng), w, h);
        if (!rgba.empty()) glyph_ = immediate->CreateTexture(uint32_t(w), uint32_t(h), rex::ui::ImmediateTextureFilter::kLinear, false, rgba.data()), gw_ = w, gh_ = h;
      }
      if (glyph_) {
        const float sx = io.DisplaySize.x / 1280.0f, sy = io.DisplaySize.y / 720.0f;
        ImGui::GetForegroundDrawList()->AddImage(reinterpret_cast<ImTextureID>(glyph_.get()), ImVec2(gx * sx, gy * sy), ImVec2((gx + gw_) * sx, (gy + gh_) * sy),
                                                 ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, std::min(ga, 255)));
      }
    }
    if (int a[5]; bj3_ach_page_arrows(a)) {  // pink, a dark edge, lighter at the top: as the leaderboard's arrows
      const float sx = io.DisplaySize.x / 1280.0f, sy = io.DisplaySize.y / 720.0f;
      ImDrawList* d = ImGui::GetForegroundDrawList();
      for (int k = 0; k < 2; ++k) {
        const float cx = a[k ? 3 : 0] * sx, cy = a[k ? 4 : 1] * sy, w = a[2] * sx * 0.5f, h = a[2] * sy * 0.42f, dir = k ? 1.0f : -1.0f;
        const ImVec2 tip(cx, cy + dir * h), l(cx - w, cy - dir * h), r(cx + w, cy - dir * h);
        const float e = 3.0f * sx;  // the edge
        d->AddTriangleFilled(ImVec2(tip.x, tip.y + dir * e * 1.4f), ImVec2(l.x - e * 1.6f, l.y - dir * e), ImVec2(r.x + e * 1.6f, r.y - dir * e), IM_COL32(96, 12, 56, 255));
        const int v0 = d->VtxBuffer.Size;
        d->AddTriangleFilled(tip, l, r, IM_COL32(255, 255, 255, 255));
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(d, v0, d->VtxBuffer.Size, ImVec2(cx, cy - h), ImVec2(cx, cy + h), IM_COL32(255, 150, 215, 255),
                                                      IM_COL32(205, 30, 125, 255));
      }
    }
    Bj3AchIconRow rows[8];
    const int n = bj3_ach_icon_rows(rows, 8);
    if (!n) return;
    rex::Runtime* runtime = runtime_ ? runtime_() : nullptr;
    if (!cache_ && runtime && immediate) cache_ = std::make_unique<rex::ui::AchievementIconCache>(immediate, runtime);
    const float sx = io.DisplaySize.x / 1280.0f, sy = io.DisplaySize.y / 720.0f;
    ImDrawList* d = ImGui::GetForegroundDrawList();
    auto* ks = runtime ? runtime->kernel_state() : nullptr;
    for (int i = 0; i < n; ++i) {
      const Bj3AchIconRow& r = rows[i];
      if (cache_ && ks) {
        if (const auto info = ks->achievements().FindAchievement(r.id)) {
          if (rex::ui::ImmediateTexture* icon = cache_->GetIcon(*info)) {
            const ImU32 tint = r.got ? IM_COL32(255, 255, 255, 255) : IM_COL32(110, 110, 110, 200);
            d->AddImage(reinterpret_cast<ImTextureID>(icon), ImVec2(r.x * sx, r.y * sy), ImVec2((r.x + r.icon) * sx, (r.y + r.icon) * sy),
                        ImVec2(0, 0), ImVec2(1, 1), tint);
          }
        }
      }
      Cup(d, r.cup_x * sx, r.cup_y * sy, r.cup * sx, r.grade, r.got != 0);
    }
  }

 private:
  std::function<rex::ui::ImmediateDrawer*()> immediate_;
  std::function<rex::Runtime*()> runtime_;
  std::unique_ptr<rex::ui::AchievementIconCache> cache_;
  std::unique_ptr<rex::ui::ImmediateTexture> glyph_;
  bool glyph_tried_ = false;
  int gw_ = 0, gh_ = 0;
};

}  // namespace

std::unique_ptr<rex::ui::ImGuiDialog> MakeAchIcons(rex::ui::ImGuiDrawer* drawer, std::function<rex::ui::ImmediateDrawer*()> immediate,
                                                   std::function<rex::Runtime*()> runtime) {
  return std::make_unique<AchIcons>(drawer, std::move(immediate), std::move(runtime));
}

}  // namespace bejeweled3
