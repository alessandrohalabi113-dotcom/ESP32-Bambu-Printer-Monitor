// Screen preview: draws the firmware's real pages on a PC and saves them as PNG files.
//
//   pm_preview <output folder>
//
// The layout code is printer_monitor/ui_pages.cpp itself, drawn by the same LVGL version as on the device. Invented printer
// reports go through the real parser, state and view modules, so a picture shows what the firmware would show for them.
// The program also checks the layout, the buttons and swipes, and that unchanged data repaints nothing; a problem gives exit code 1.
#include <lvgl.h>
#include <zlib.h>
#include "../rig.h"
#include "../../printer_monitor/board_config.h"
#include "../../printer_monitor/pm_format.h"
#include "../../printer_monitor/ui_pages.h"

using namespace pm;

static const int W = 320, H = 240, SCALE = 2;
static uint8_t g_fb[H][W][3];
static unsigned long g_ms = 0;
static long g_painted = 0;                       // pixels sent to the "panel" since it was last reset
static int g_problems = 0;
static std::string g_outDir;
static int g_dismissed = 0;

extern "C" unsigned long millis(void) { return g_ms; }

static void expect(bool ok, const char *what) {
  if (!ok) { printf("  FAIL %s\n", what); g_problems++; }
}

// ---- display ----------------------------------------------------------------------------------------------------------
static void flushCb(lv_disp_drv_t *drv, const lv_area_t *a, lv_color_t *px) {
  for (int y = a->y1; y <= a->y2; y++) for (int x = a->x1; x <= a->x2; x++) {
    const uint32_t c = lv_color_to32(*px++);
    if (x < 0 || y < 0 || x >= W || y >= H) continue;
    g_fb[y][x][0] = (uint8_t)(c >> 16); g_fb[y][x][1] = (uint8_t)(c >> 8); g_fb[y][x][2] = (uint8_t)c;
  }
  g_painted += (long)lv_area_get_size(a);
  lv_disp_flush_ready(drv);
}

static void displayInit() {
  static lv_disp_draw_buf_t buf;
  static lv_disp_drv_t drv;
  static lv_color_t px[W * 24];                  // strips of 24 lines, as on the device
  lv_init();
  lv_disp_draw_buf_init(&buf, px, nullptr, W * 24);
  lv_disp_drv_init(&drv);
  drv.hor_res = W; drv.ver_res = H; drv.flush_cb = flushCb; drv.draw_buf = &buf;
  lv_disp_t *disp = lv_disp_drv_register(&drv);
  lv_disp_set_theme(disp, lv_theme_default_init(disp, lv_palette_main(LV_PALETTE_BLUE), lv_palette_main(LV_PALETTE_RED), true, &lv_font_montserrat_14));
}

static void runTimers(int ms) {
  for (int t = 0; t < ms; t += 5) { g_ms += 5; lv_timer_handler(); }
}

// ---- PNG --------------------------------------------------------------------------------------------------------------
static void put32(std::string &s, uint32_t v) { for (int sh = 24; sh >= 0; sh -= 8) s += (char)(uint8_t)(v >> sh); }

static void putChunk(std::string &png, const char *type, const std::string &data) {
  const std::string body = std::string(type, 4) + data;
  put32(png, (uint32_t)data.size());
  png += body;
  put32(png, (uint32_t)crc32(0, (const Bytef *)body.data(), (uInt)body.size()));
}

static bool savePng(const std::string &path) {
  std::string raw;
  for (int y = 0; y < H * SCALE; y++) {
    raw += '\0';                                 // no line filter
    for (int x = 0; x < W * SCALE; x++) raw.append((const char *)g_fb[y / SCALE][x / SCALE], 3);
  }
  uLongf n = compressBound((uLong)raw.size());
  std::string packed(n, '\0');
  if (compress2((Bytef *)&packed[0], &n, (const Bytef *)raw.data(), (uLong)raw.size(), 9) != Z_OK) return false;
  packed.resize(n);
  std::string head;
  put32(head, W * SCALE); put32(head, H * SCALE);
  head += (char)8; head += (char)2;              // 8 bits per channel, RGB
  head.append(3, '\0');
  std::string png("\x89PNG\r\n\x1a\n", 8);
  putChunk(png, "IHDR", head);
  putChunk(png, "IDAT", packed);
  putChunk(png, "IEND", "");
  FILE *f = fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = fwrite(png.data(), 1, png.size(), f) == png.size();
  return fclose(f) == 0 && ok;
}

// ---- invented data ------------------------------------------------------------------------------------------------------
static SysInfo sysInfo(const Rig &r) {
  SysInfo s;
  s.wifiConfigured = true;
  snprintf(s.fw, sizeof s.fw, "%s", FW_VERSION);
  s.wifiRssi = -52;
  snprintf(s.wifiStatus, sizeof s.wifiStatus, "connected");
  s.clockValid = true;
  fmtUtcOffset(utcOffsetAt(r.wall.epochUtc), s.utcOffset, sizeof s.utcOffset);
  s.heapFree = 148 * 1024; s.heapMin = 121 * 1024; s.psramTotal = 8192 * 1024; s.psramFree = 7890 * 1024;
  s.uptimeS = 3 * 3600 + 12 * 60;
  for (int i = 0; i < SLOTS; i++) {
    snprintf(s.host[i], sizeof s.host[i], "192.168.x.x");
    snprintf(s.serial[i], sizeof s.serial[i], i == SLOT_P2S ? "22E...0000" : "039...0000");
    snprintf(s.tlsMode[i], sizeof s.tlsMode[i], "Bambu CA + serial");
    snprintf(s.client[i], sizeof s.client[i], "connected, subscribed");
    s.inNet[i] = 1;
  }
  return s;
}

static Rig p2sWith(const char *fields) { Rig r(SLOT_P2S, Model::P2S, "P2S"); r.connect(); r.feed(P(fields, true)); return r; }
static Rig a1With(const char *fields) { Rig r(SLOT_A1, Model::A1, "A1"); r.connect(); r.feed(P(fields, true)); return r; }

static const char *P2S_PRINTING =
  R"("gcode_state":"RUNNING","stg_cur":0,"mc_percent":64,"mc_remaining_time":83,"layer_num":212,"total_layer_num":330,)"
  R"("nozzle_temper":220,"nozzle_target_temper":220,"bed_temper":55,"bed_target_temper":55,"chamber_temper":34,"spd_lvl":2,)"
  R"("wifi_signal":"-48dBm","subtask_name":"0.4mm_PLA_Cable_Organizer_plate_1","gcode_file":"Cable_Organizer_#2.gcode.3mf",)"
  R"("print_error":0,"hms":[],"ams":{"tray_now":"1","ams":[{"id":"0","humidity":"4","humidity_raw":"22","tray":[)"
  R"({"id":"0","tray_type":"PLA","tray_color":"F2C230FF","remain":35},{"id":"1","tray_type":"PLA","tray_color":"1A73E8FF","remain":72},)"
  R"({"id":"2","tray_type":"PETG","tray_color":"E5484DFF","remain":90},{"id":"3"}]}]})";
static const char *A1_PRINTING =
  R"("gcode_state":"RUNNING","stg_cur":0,"mc_percent":23,"mc_remaining_time":214,"layer_num":48,"total_layer_num":260,)"
  R"("nozzle_temper":255,"nozzle_target_temper":255,"bed_temper":70,"bed_target_temper":70,"spd_lvl":2,"wifi_signal":"-57dBm",)"
  R"("subtask_name":"Desk_Plant_Pot_PETG_0.2mm","gcode_file":"Desk_Plant_Pot.gcode.3mf","print_error":0,"hms":[])";

// ---- one scene ------------------------------------------------------------------------------------------------------------
// Shows the scene and checks it. file: also save a picture (a name ending in .png), or nullptr for a scene that is only checked.
static void scene(const char *name, const char *file, const Rig &p2s, const Rig &a1, Slot page, const Banner *banner = nullptr, int detailsAt = -1) {
  printf("%s\n", name);
  Rig rp = p2s, ra = a1;
  const PrinterView v[SLOTS] = {rp.view(), ra.view()};
  const bool dots[SLOTS] = {banner && banner->slot == SLOT_P2S, banner && banner->slot == SLOT_A1};
  const SysInfo sys = sysInfo(rp);
  uiSetDetailsOpen(false, page);
  uiGoto(page, false);
  uiPagesUpdate(v, banner, dots, sys);
  if (detailsAt >= 0) { uiSetDetailsOpen(true, page); uiDetailsScrollTo(detailsAt); }
  runTimers(100);
  lv_refr_now(nullptr);
  g_problems += uiSelfCheck();
  if (file) expect(savePng(g_outDir + "/" + file), "the picture could be written");

  g_painted = 0;
  uiPagesUpdate(v, banner, dots, sys);           // the same data again, as every 250 ms on the device
  runTimers(100);
  lv_refr_now(nullptr);
  if (g_painted) printf("  %ld pixels repainted\n", g_painted);
  expect(g_painted == 0, "unchanged data repaints nothing");
}

static void shot(const char *file, const Rig &p2s, const Rig &a1, Slot page, const Banner *banner = nullptr, int detailsAt = -1) {
  scene(file, file, p2s, a1, page, banner, detailsAt);
}

// ---- buttons and swipes ---------------------------------------------------------------------------------------------------
static void checkNavigation(const Rig &p2s, const Rig &a1, const Banner &banner) {
  printf("navigation\n");
  Rig rp = p2s, ra = a1;
  const PrinterView v[SLOTS] = {rp.view(), ra.view()};
  const bool dots[SLOTS] = {false, true};
  const SysInfo sys = sysInfo(rp);
  uiSetDetailsOpen(false, SLOT_P2S);
  uiGoto(SLOT_P2S, false);
  uiPagesUpdate(v, nullptr, dots, sys);
  runTimers(50);

  uiSwipe(-1); expect(uiBusy(), "a swipe starts a page transition"); runTimers(400);
  expect(!uiBusy() && uiCurrentSlot() == SLOT_A1, "swipe left opens the A1 page");
  uiSwipe(-1); runTimers(500);
  expect(!uiBusy() && uiCurrentSlot() == SLOT_A1, "swipe left on the last page stays there");
  uiSwipe(+1); runTimers(400);
  expect(uiCurrentSlot() == SLOT_P2S, "swipe right goes back to the P2S page");

  uiPress(260, 216); uiTap(260, 216); runTimers(400);
  expect(uiCurrentSlot() == SLOT_A1, "the A1 button opens the A1 page");
  uiPress(60, 216); uiTap(60, 216); runTimers(400);
  expect(uiCurrentSlot() == SLOT_P2S, "the P2S button opens the P2S page");

  uiTap(56, 216); expect(uiDetailsOpen(), "the Details button opens Details");
  uiSwipe(-1); expect(uiCurrentSlot() == SLOT_P2S && uiDetailsOpen(), "swipes are ignored in Details");
  uiTap(50, 26); expect(!uiDetailsOpen(), "Back closes Details");

  uiPagesUpdate(v, &banner, dots, sys); runTimers(50);
  uiTap(295, 20); expect(g_dismissed == 1 && uiCurrentSlot() == SLOT_P2S, "closing a banner keeps the page");
  uiPagesUpdate(v, &banner, dots, sys); runTimers(50);
  uiTap(100, 20); runTimers(400);
  expect(uiCurrentSlot() == SLOT_A1, "tapping a banner opens the other printer's page");
}

static void onDismissed(Slot) { g_dismissed++; }

int main(int argc, char **argv) {
  if (argc != 2) { printf("usage: pm_preview <output folder>\n"); return 2; }
  g_outDir = argv[1];
  displayInit();
  UiCallbacks cb;
  cb.bannerDismissed = onDismissed;
  uiPagesInit(lv_scr_act(), cb, false, false);

  const Rig p2s = p2sWith(P2S_PRINTING), a1 = a1With(A1_PRINTING);
  shot("p2s_printing.png", p2s, a1, SLOT_P2S);
  shot("a1_printing.png", p2s, a1, SLOT_A1);

  const Rig heating = p2sWith(R"("gcode_state":"PREPARE","stg_cur":2,"mc_percent":0,"mc_remaining_time":131,"nozzle_temper":141,"nozzle_target_temper":220,)"
                              R"("bed_temper":38,"bed_target_temper":55,"subtask_name":"0.4mm_PLA_Cable_Organizer_plate_1","print_error":0,"hms":[])");
  shot("heating.png", heating, a1, SLOT_P2S);

  const Rig done = p2sWith(R"("gcode_state":"FINISH","stg_cur":-1,"mc_percent":100,"mc_remaining_time":0,"nozzle_temper":96,"nozzle_target_temper":0,)"
                           R"("bed_temper":41,"bed_target_temper":0,"subtask_name":"0.4mm_PLA_Cable_Organizer_plate_1","print_error":0,"hms":[])");
  shot("done.png", done, a1, SLOT_P2S);

  const Rig runout = a1With(R"("gcode_state":"PAUSE","stg_cur":6,"mc_percent":71,"mc_remaining_time":46,"layer_num":180,"total_layer_num":260,)"
                            R"("nozzle_temper":255,"nozzle_target_temper":255,"bed_temper":70,"bed_target_temper":70,"subtask_name":"Desk_Plant_Pot_PETG_0.2mm","print_error":0,"hms":[])");
  shot("attention.png", p2s, runout, SLOT_A1);

  Rig off(SLOT_A1, Model::A1, "A1");
  off.st.onListening(off.now);
  off.st.onFail(FailKind::Unreachable, 0, 0, off.now);
  off.advance(45000);
  shot("off.png", p2s, off, SLOT_A1);

  Banner finished;
  finished.active = finished.unseen = true;
  finished.kind = EventKind::Finished;
  finished.slot = SLOT_A1;
  shot("banner.png", p2s, a1, SLOT_P2S, &finished);

  shot("details.png", p2s, a1, SLOT_P2S, nullptr, 533);          // scrolled to the filament slots

  // scenes without a picture: old readings, a lost connection and a state the firmware does not know
  Rig stale = p2s;
  stale.advance(25 * 60000);
  scene("old readings", nullptr, stale, a1, SLOT_P2S);
  Rig lost = stale;
  lost.st.onFail(FailKind::Unreachable, 0, 0, lost.now);
  scene("lost connection", nullptr, lost, a1, SLOT_P2S);
  scene("details from the top", nullptr, lost, a1, SLOT_P2S, nullptr, 0);
  const Rig unknown = p2sWith(R"("gcode_state":"SOMETHING_NEW","nozzle_temper":30,"bed_temper":25)");
  scene("unknown state", nullptr, unknown, a1, SLOT_P2S);

  checkNavigation(p2s, a1, finished);

  printf("\n%d problems\n", g_problems);
  return g_problems ? 1 : 0;
}
