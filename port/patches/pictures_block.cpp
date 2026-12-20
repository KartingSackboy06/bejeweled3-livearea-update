// Kept pictures without the way back and forth (apply_vita_pictures.py, 2026-12-20). The engine draws into one target: when it goes to another picture in the
// middle of a frame it saves what it has (a full-screen copy), loads the other picture's old content, and loads the saved frame again afterwards. Measured with
// gputime.txt: 2.7-3.2 full-screen passes a frame in Ice Storm, 3.4 on the Quest screen (26-31 ms of GPU). Here: a picture that is drawn completely anew is
// not loaded first, and a frame that nothing has been drawn into yet is neither saved nor loaded. Off: nofreshpics.txt.
// Picture: +8 its data, there +196 "has content". Device: +88 corners waiting to be sent, +124 the picture being drawn into, +136 the screen's.
uint32_t g_bj3_draw_ups = 0;         // counted in bj3_drawup.h
bool g_bj3_no_overlay = false;       // the board's picture is made before its frame: its request for the overlay belongs to the frame (82A14078)
static uint32_t g_bj3_frame_ups = 0, g_bj3_frame_image = 0, g_bj3_pics_fresh = 0, g_bj3_frames_kept = 0;
static bool Bj3PicturesOn() {
  static const bool on = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/nofreshpics.txt", "rb"); if (f) std::fclose(f); return f == nullptr; }();
  return on;
}
// img is about to be drawn completely anew
void Bj3PictureFresh(uint8_t* base, uint32_t dev, uint32_t img) {
  if (!Bj3PicturesOn() || !dev) return;
  const uint32_t data = img ? BgLoad32(base, img + 8) : 0;
  if (data) *::rex::memory::GuestPtr(base, data + 196) = 0, ++g_bj3_pics_fresh;
  const uint32_t at = BgLoad32(base, dev + 124);
  if (!at || at == img || g_bj3_draw_ups != g_bj3_frame_ups || BgLoad32(base, dev + 88) != 0) return;
  if (at != g_bj3_frame_image && at != BgLoad32(base, dev + 136)) return;
  const uint32_t screen = BgLoad32(base, at + 8);
  if (!screen) return;
  *::rex::memory::GuestPtr(base, screen + 196) = 0;
  BgStore32(base, dev + 124, 0);
  ++g_bj3_frames_kept;
}
void Bj3LayersAhead(PPCContext& ctx, uint8_t* base);
// WidgetManager::DrawScreen (823FBC48), before the first widget. image: what the frame is drawn into
void Bj3FrameStart(PPCContext& ctx, uint8_t* base, uint32_t image) {
  g_bj3_frame_image = image;
  g_bj3_frame_ups = g_bj3_draw_ups;
  static uint32_t frames = 0;
  if ((++frames & 1023) == 0) REXLOG_INFO("[pictures] {} frames: {} pictures not loaded first, {} frames not saved and loaded", frames, g_bj3_pics_fresh, g_bj3_frames_kept);
  Bj3LayersAhead(ctx, base);
}
