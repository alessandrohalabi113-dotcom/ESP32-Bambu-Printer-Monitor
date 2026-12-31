// ui_pages - the screens: two full-screen printer pages (P2S -> A1), Details, hidden-printer banner.
//
// LVGL 8.3 only; no Arduino / ESP-IDF includes, so the SAME file is compiled into the firmware and into the desktop
// preview renderer (test/preview) - the preview shows the real layout code, drawn by the real LVGL, at 320 x 240.
//
// Data flows ONE way into this module (views are copies made by the hub); input flows in through ui_press/tap/swipe.
// Every printer has its own pre-built page, so a page switch only moves already-populated widgets - no value of one
// printer can ever appear under the other printer's name.
#pragma once
#include <lvgl.h>
#include "conn_classify.h"
#include "notifications.h"
#include "printer_view.h"

namespace pm {

struct SysInfo {
  bool wifiConfigured = false;
  bool demo = false, tlsInsecure = false;
  char fw[16] = {0};
  char problem[SLOTS][56] = {{0}, {0}};          // configuration problem text, per printer
  char host[SLOTS][24] = {{0}, {0}};             // masked
  char serial[SLOTS][24] = {{0}, {0}};           // masked
  char tlsMode[SLOTS][28] = {{0}, {0}};
  int8_t inNet[SLOTS] = {0, 0};                  // is the printer's address inside the monitor's own Wi-Fi network? 1 yes, -1 NO, 0 unknown
  bool hostFound[SLOTS] = {false, false};        // the address in use was announced by the printer (differs from monitor_config.h)

  // ---- shown on the Details page only (kept current only while it is open) ----
  int wifiRssi = 0;                              // the MONITOR's own Wi-Fi signal (not the printer's), 0 = down
  char wifiStatus[40] = {0};                     // "connected", "connecting (attempt 3)", "no Wi-Fi credentials" ...
  bool clockValid = false;
  char utcOffset[12] = {0};                      // "UTC+4": the offset the finish times use right now
  uint32_t heapFree = 0, heapMin = 0, psramTotal = 0, psramFree = 0, uptimeS = 0;
  uint32_t touchFails = 0;
  char client[SLOTS][96] = {{0}, {0}};           // transport status line
  char advice[SLOTS][kAdviceCap] = {{0}, {0}};   // what to check next (failure advice)
};

struct UiCallbacks {
  void (*pageShown)(Slot s) = nullptr;           // the user moved to this printer's page (or Details closed): acknowledge alerts
  void (*bannerDismissed)(Slot s) = nullptr;     // the user closed the banner of printer s
};

void uiPagesInit(lv_obj_t *parent, const UiCallbacks &cb, bool demo, bool tlsInsecure);
// Redraw from fresh data. banner may be null. dots[s] = unseen event on printer s.
void uiPagesUpdate(const PrinterView views[SLOTS], const Banner *banner, const bool dots[SLOTS], const SysInfo &sys);

// ---- input, in screen pixels ----
void uiPress(int16_t x, int16_t y);              // finger down: shows pressed feedback on a hit button
void uiPressCancel();                            // the press turned into a swipe / drag: remove feedback
void uiTap(int16_t x, int16_t y);                // completed tap
void uiSwipe(int dir);                           // -1 = swipe left (next page), +1 = swipe right (previous page)

Slot uiCurrentSlot();
bool uiDetailsOpen();
bool uiBusy();                                   // a page transition is running (input is ignored meanwhile)
void uiGoto(Slot s, bool animate);
void uiSetDetailsOpen(bool open, Slot s);        // (preview / tests)
void uiDetailsScrollTo(int y);                   // (preview / tests) scroll the Details list

// Diagnostic helpers for the preview: layout self-check (returns the number of problems and prints them).
int uiSelfCheck();

}  // namespace pm
