#include "ui_driver.h"
#include <lvgl.h>
#include "esp_heap_caps.h"
#include "board_config.h"
#include "board_hal.h"
#include "board_touch.h"
#include "conn_classify.h"
#include "discovery.h"
#include "gesture.h"
#include "net_manager.h"
#include "pm_config.h"
#include "pm_format.h"
#include "pm_tunables.h"
#include "printer_client.h"
#include "printer_hub.h"
#include "screen_rot.h"
#include "settings_store.h"
#include "tls_trust.h"
#include "ui_pages.h"

using namespace pm;

static lv_disp_draw_buf_t s_drawBuf;
static lv_disp_drv_t s_dispDrv;
static lv_indev_drv_t s_indevDrv;
static lv_color_t *s_buf1 = nullptr;             // LVGL draws landscape strips here
static lv_color_t *s_rot = nullptr;              // the same strip turned to the panel's portrait order, sent by DMA
static volatile bool s_txBusy = false;           // s_rot is being sent (cleared from the SPI-done interrupt)
static const bool kFlip = PM_SCREEN_FLIP != 0;
static bool s_ready = false;                     // uiInit() finished: the widgets exist

static GestureDetector s_gd;
static bool s_cancelSent = false;
static uint32_t s_lastTouchMs = 0;
static bool s_dimmed = false;
static bool s_calMode = false;

// Actions produced by the touch callback, consumed in uiTick() on the same task (so no locking is needed).
enum class ActKind : uint8_t { Press, Cancel, Tap, SwipeLeft, SwipeRight };
struct Act { ActKind k; int16_t x, y; };
static Act s_q[8];
static uint8_t s_qn = 0;
static void qpush(ActKind k, int16_t x = 0, int16_t y = 0) { if (s_qn < 8) s_q[s_qn++] = {k, x, y}; }

// ---- LVGL drivers ---------------------------------------------------------------------------------------------------------
// LVGL hands over a landscape strip; it is turned into the panel's portrait order (screen_rot.h, host-tested) and sent by DMA.
// LVGL may draw the next strip into s_buf1 while the previous one is still being sent from s_rot.
static void flushCb(lv_disp_drv_t *drv, const lv_area_t *a, lv_color_t *px) {
  const uint32_t t0 = millis();
  while (s_txBusy && millis() - t0 < 100) taskYIELD();               // the previous strip must be out of s_rot
  const int w = a->x2 - a->x1 + 1, h = a->y2 - a->y1 + 1;
  rotateToNative((const uint16_t *)px, w, h, (uint16_t *)s_rot, kFlip);
  int x1, y1, x2, y2;
  natWindow(a->x1, a->y1, a->x2, a->y2, kFlip, x1, y1, x2, y2);
  s_txBusy = true;
  lcdDraw(x1, y1, x2, y2, s_rot);
  lv_disp_flush_ready(drv);                                          // s_buf1 is free again: the pixels were copied
}
static void flushDone() { s_txBusy = false; }   // interrupt context

// Touch points come in the panel's portrait coordinates; the UI works in landscape.
static bool pollScreen(int16_t &x, int16_t &y) {
  int16_t nx = 0, ny = 0;
  const bool down = touchPoll(nx, ny);
  int X, Y;
  natToScr(nx, ny, X, Y, kFlip);
  x = (int16_t)X; y = (int16_t)Y;
  return down;
}

static void touchCb(lv_indev_drv_t *, lv_indev_data_t *d) {
  int16_t x = 0, y = 0;
  const bool down = pollScreen(x, y);
  d->point.x = x; d->point.y = y;
  d->state = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;   // lets LVGL scroll the Details list natively
  if (s_calMode) return;
  const uint32_t now = millis();
  s_gd.setSwipeEnabled(!uiDetailsOpen());
  GestureResult r = s_gd.feed(down, x, y, now);
  if (r.pressEdge) {
    s_cancelSent = false;
    s_lastTouchMs = now;
    if (s_dimmed) {                              // the first touch only wakes the screen
      lcdSetBacklight(PM_BRIGHTNESS_PCT); s_dimmed = false; s_gd.swallowCurrent();
    } else qpush(ActKind::Press, r.x, r.y);
  }
  if (down) s_lastTouchMs = now;
  if (s_gd.pressed() && s_gd.moved() && !s_cancelSent) { s_cancelSent = true; qpush(ActKind::Cancel); }
  if (r.released) {
    switch (r.kind) {
      case GestureKind::Tap: qpush(ActKind::Tap, r.x, r.y); break;
      case GestureKind::SwipeLeft: qpush(ActKind::SwipeLeft); break;
      case GestureKind::SwipeRight: qpush(ActKind::SwipeRight); break;
      default: qpush(ActKind::Cancel); break;
    }
  }
}

// ---- page callbacks -> hub --------------------------------------------------------------------------------------------------
static void onPageShown(Slot s) { hubSetVisible(s); hubAcknowledge(s); }
static void onBannerDismissed(Slot s) { hubDismiss(s); }

// ---- data refresh ---------------------------------------------------------------------------------------------------------
static SysInfo s_sys;                // the masked identifiers are filled once, the rest by the collect...() functions below

static void fillSysStatic() {
  const MonitorCfg &c = cfg();
  s_sys.wifiConfigured = c.wifiValid;
  s_sys.demo = c.demo;
  s_sys.tlsInsecure = c.insecureTls;
  snprintf(s_sys.fw, sizeof s_sys.fw, "%s", FW_VERSION);
  for (int i = 0; i < SLOTS; i++) {
    const PrinterCfg &p = c.pr[i];
    snprintf(s_sys.problem[i], sizeof s_sys.problem[i], "%s", p.valid ? "" : p.problem);
    maskIp(p.host, s_sys.host[i], sizeof s_sys.host[i]);
    maskSerial(p.serial, s_sys.serial[i], sizeof s_sys.serial[i]);
    snprintf(s_sys.tlsMode[i], sizeof s_sys.tlsMode[i], "%s",
             p.tls == TlsMode::CaChain ? "Bambu CA + serial" : p.tls == TlsMode::Pin ? "pinned certificate" : "NOT VERIFIED");
  }
}

// Addresses change rarely and turning them into text allocates memory: once a second is plenty.
static void collectNetwork() {
  char ip[20], mask[20];
  const bool up = netAddrInfo(ip, sizeof ip, mask, sizeof mask, nullptr, 0);
  for (int i = 0; i < SLOTS; i++) {
    char host[64];
    s_sys.hostFound[i] = discoveryHostFor((Slot)i, host, sizeof host);      // the address actually used for the connection
    maskIp(host, s_sys.host[i], sizeof s_sys.host[i]);
    const int same = up ? sameSubnet(host, ip, mask) : -1;
    s_sys.inNet[i] = same == 1 ? 1 : same == 0 ? -1 : 0;
  }
}

// Everything here is shown on the Details page only, so it is collected only while that page is open.
static void collectDetails(const PrinterView *views) {
  SysInfo &s = s_sys;
  s.wifiRssi = netRssi();
  snprintf(s.wifiStatus, sizeof s.wifiStatus, "%s", netStatusText());
  s.clockValid = netClockValid();
  const WallClock wall = netWall();
  if (wall.valid) fmtUtcOffset(utcOffsetAt(wall.epochUtc), s.utcOffset, sizeof s.utcOffset);
  s.heapFree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  s.heapMin = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
  s.psramTotal = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
  s.psramFree = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  s.uptimeS = millis() / 1000;
  const TouchStats ts = touchStats();
  s.touchFails = ts.i2cFail + ts.badSum;
  for (int i = 0; i < SLOTS; i++) {
    clientStatusText((Slot)i, s.client[i], sizeof s.client[i]);
    const bool fine = views[i].link == Link::Live || views[i].link == Link::Syncing;
    snprintf(s.advice[i], sizeof s.advice[i], "%s", fine ? "" : failKindAdvice(views[i].fail));
  }
}

static void refreshData() {
  static PrinterView views[SLOTS];
  static bool haveNet = false;
  static uint32_t lastNet = 0;
  for (int i = 0; i < SLOTS; i++) hubView((Slot)i, views[i]);
  Banner b; const bool haveB = hubBanner(uiCurrentSlot(), b);
  bool dots[SLOTS]; for (int i = 0; i < SLOTS; i++) dots[i] = hubDot((Slot)i);
  const uint32_t now = millis();
  if (!haveNet || (uint32_t)(now - lastNet) >= 1000) { haveNet = true; lastNet = now; collectNetwork(); }
  if (uiDetailsOpen()) collectDetails(views);
  uiPagesUpdate(views, haveB ? &b : nullptr, dots, s_sys);
}

// ---- init ---------------------------------------------------------------------------------------------------------------
void uiInit() {
  lv_init();
  const size_t px = (size_t)LCD_W * LCD_BUF_LINES;                   // same pixel count as before: 24 landscape lines per strip
  // LVGL draws into PSRAM (it is only read by the rotation copy); the DMA strip below must stay in internal RAM.
  // This keeps ~15 KB of internal RAM free for the two TLS sessions.
  s_buf1 = (lv_color_t *)heap_caps_malloc(px * sizeof(lv_color_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!s_buf1) s_buf1 = (lv_color_t *)heap_caps_malloc(px * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  s_rot = (lv_color_t *)heap_caps_malloc(px * sizeof(lv_color_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (!s_buf1 || !s_rot) { Serial.println("[UI] FATAL: cannot allocate display buffers - the screen stays off, serial diagnostics continue"); return; }
  Serial.printf("[UI] LVGL %d.%d.%d  landscape %dx%d (wide bezel %s)  internal heap free %lu\n", LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH,
                SCR_W, SCR_H, kFlip ? "left" : "right", (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
  lv_disp_draw_buf_init(&s_drawBuf, s_buf1, nullptr, px);
  lv_disp_drv_init(&s_dispDrv);
  s_dispDrv.hor_res = SCR_W;
  s_dispDrv.ver_res = SCR_H;
  s_dispDrv.flush_cb = flushCb;
  s_dispDrv.draw_buf = &s_drawBuf;
  lv_disp_t *disp = lv_disp_drv_register(&s_dispDrv);
  lcdSetFlushDoneCallback(flushDone);
  lv_indev_drv_init(&s_indevDrv);
  s_indevDrv.type = LV_INDEV_TYPE_POINTER;
  s_indevDrv.read_cb = touchCb;
  lv_indev_drv_register(&s_indevDrv);
  lv_theme_t *th = lv_theme_default_init(disp, lv_palette_main(LV_PALETTE_BLUE), lv_palette_main(LV_PALETTE_RED), true, &lv_font_montserrat_14);
  lv_disp_set_theme(disp, th);

  fillSysStatic();
  UiCallbacks cb;
  cb.pageShown = onPageShown;
  cb.bannerDismissed = onBannerDismissed;
  uiPagesInit(lv_scr_act(), cb, cfg().demo, cfg().insecureTls);
  hubSetVisible(SLOT_P2S);
  refreshData();
  s_lastTouchMs = millis();
  s_ready = true;
  Serial.printf("[UI] pages built, internal heap free %lu\n", (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
}

void uiTick() {
  if (!s_ready) return;
  lv_timer_handler();
  // actions queued by the touch callback
  Act local[8]; uint8_t n = s_qn; memcpy(local, s_q, sizeof(Act) * n); s_qn = 0;
  for (uint8_t i = 0; i < n; i++) {
    switch (local[i].k) {
      case ActKind::Press: uiPress(local[i].x, local[i].y); break;
      case ActKind::Cancel: uiPressCancel(); break;
      case ActKind::Tap: uiTap(local[i].x, local[i].y); break;
      case ActKind::SwipeLeft: uiPressCancel(); uiSwipe(-1); break;
      case ActKind::SwipeRight: uiPressCancel(); uiSwipe(+1); break;
    }
  }
  static uint32_t lastRefresh = 0, lastTick = 0;
  const uint32_t now = millis();
  if (n || (uint32_t)(now - lastRefresh) >= 250) { lastRefresh = now; refreshData(); }   // (a tap that opens Details is filled in before it is drawn)
  if ((uint32_t)(now - lastTick) >= 1000) { lastTick = now; hubTick(); }
  // optional dimming (off unless PM_DIM_AFTER_S is set)
  if (PM_DIM_AFTER_S > 0 && !s_dimmed && (uint32_t)(now - s_lastTouchMs) > (uint32_t)PM_DIM_AFTER_S * 1000UL) {
    lcdSetBacklight(PM_DIM_LEVEL_PCT); s_dimmed = true;
  }
}

// ---- calibration screen ---------------------------------------------------------------------------------------------------
void uiCalibrate() {
  if (!s_ready || !touchPresent()) return;
  s_calMode = true;
  lv_obj_t *ov = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(ov);
  lv_obj_set_size(ov, SCR_W, SCR_H);
  lv_obj_set_style_bg_color(ov, lv_color_hex(0x10151B), 0);
  lv_obj_set_style_bg_opa(ov, LV_OPA_COVER, 0);
  lv_obj_t *msg = lv_label_create(ov);
  lv_obj_set_width(msg, 200);
  lv_label_set_long_mode(msg, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_color(msg, lv_color_hex(0xF3F5F7), 0);
  lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(msg, LV_ALIGN_CENTER, 0, 0);
  lv_obj_t *h = lv_obj_create(ov), *vbar = lv_obj_create(ov);
  for (lv_obj_t *o : {h, vbar}) { lv_obj_remove_style_all(o); lv_obj_set_style_bg_color(o, lv_color_hex(0x35D6B2), 0); lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0); }
  lv_obj_set_size(h, 28, 3); lv_obj_set_size(vbar, 3, 28);

  // crosses are drawn in landscape; the calibration itself maps raw touch to the panel's PORTRAIT pixels (as before),
  // so a stored calibration keeps working and the landscape turn stays in one place (screen_rot.h)
  const int tx[4] = {24, SCR_W - 24, 24, SCR_W - 24};
  const int ty[4] = {24, 24, SCR_H - 24, SCR_H - 24};
  int nx[4], ny[4];
  for (int i = 0; i < 4; i++) scrToNat(tx[i], ty[i], nx[i], ny[i], kFlip);
  int rx[4], ry[4];
  Serial.println("[CAL] touch calibration: tap the centre of each cross");
  for (int round = 0; round < 3; round++) {
    TouchCal off = {0, 0, 1, 0, 1, 0}; touchSetCal(off);          // raw coordinates only
    bool ok = true;
    for (int i = 0; i < 4 && ok; i++) {
      char t[64]; snprintf(t, sizeof t, "Touch the cross\n(%d of 4)", i + 1);
      lv_label_set_text(msg, t);
      lv_obj_set_pos(h, tx[i] - 14, ty[i] - 1); lv_obj_set_pos(vbar, tx[i] - 1, ty[i] - 14);
      uint32_t t0 = millis(); bool seen = false; int lx = 0, ly = 0;
      while (millis() - t0 < 30000) {
        lv_timer_handler();
        int16_t x, y; bool d = touchPoll(x, y);
        if (d) { touchRaw(lx, ly); seen = true; }
        else if (seen) break;
        delay(5);
      }
      if (!seen) { ok = false; break; }
      rx[i] = lx; ry[i] = ly;
      delay(250);
    }
    if (!ok) { Serial.println("[CAL] timed out - keeping the previous calibration"); break; }
    TouchCal cal;
    if (touchComputeCal(rx, ry, nx, ny, cal)) {
      touchSetCal(cal);
      bool saved = storeSaveCal(cal);
      Serial.printf("[CAL] ok: x = %.4f*u + %.1f, y = %.4f*v + %.1f  (saved: %s)\n", cal.sx, cal.ox, cal.sy, cal.oy, saved ? "yes" : "NO");
      lv_label_set_text(msg, "Calibration saved");
      for (int i = 0; i < 20; i++) { lv_timer_handler(); delay(20); }
      break;
    }
    Serial.println("[CAL] the taps were not plausible - try again");
    lv_label_set_text(msg, "That did not look right.\nTry again.");
    for (int i = 0; i < 30; i++) { lv_timer_handler(); delay(20); }
  }
  bool dummy; TouchCal cur;
  if (storeLoadCal(cur, dummy)) touchSetCal(cur);                  // fall back to the stored one if the new one was not accepted
  lv_obj_del(ov);
  s_calMode = false;
}
