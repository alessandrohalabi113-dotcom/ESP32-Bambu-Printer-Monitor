// =============================================================================
//  Printer Monitor  -  Waveshare ESP32-S3-Touch-LCD-2.8 (SKU 27690), hardware revision V2
//  A read-only desk monitor for two Bambu Lab printers (P2S, A1) over their LOCAL network MQTT service.
//  See README.md for the exact Arduino IDE settings, libraries, configuration and the first-run checklist.
// =============================================================================
#include <Arduino.h>
#include "board_config.h"
#include "board_hal.h"
#include "board_touch.h"
#include "demo_data.h"
#include "diag.h"
#include "discovery.h"
#include "net_manager.h"
#include "pm_build.h"
#include "pm_config.h"
#include "printer_client.h"
#include "printer_hub.h"
#include "settings_store.h"
#include "telemetry_parser.h"
#include "tls_trust.h"
#include "ui_driver.h"

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

void setup() {
  Serial.setTxBufferSize(8192);                               // room for the diagnostic report (must be called before begin)
  Serial.begin(SERIAL_BAUD);
  Serial.setTxTimeoutMs(0);                                   // a log line must never stall the UI when the PC is attached but not reading
  pinMode(PIN_BOOT_BTN, INPUT_PULLUP);
  // BOOT must NOT be held while the chip resets (GPIO0 low at reset = download mode). Press it just AFTER plugging in:
  // this loop (0.8-1.5 s) waits for the USB serial monitor and watches the button at the same time.
  bool bootHeld = false;
  uint32_t t0 = millis();
  while ((millis() - t0 < 800) || (!Serial && millis() - t0 < 1500)) {
    if (digitalRead(PIN_BOOT_BTN) == LOW) bootHeld = true;     // held shortly after power-up: colour test + touch calibration
    delay(10);
  }
  storeInit();

  const pm::MonitorCfg &c = pm::cfg();
  pm::diagBoot();

  if (!boardInit()) Serial.println("[SETUP] LCD failed to start - serial diagnostics continue");
  lcdSetBacklight(PM_BRIGHTNESS_PCT);
  if (bootHeld) lcdTestPattern(900);                          // red / green / blue / white / black bands

  touchInit();
  TouchCal cal; bool imported = false;
  if (storeLoadCal(cal, imported)) { touchSetCal(cal); if (imported) storeSaveCal(cal); }

  pm::parserInit();
  pm::hubInit();
  uiInit();
  if (bootHeld) uiCalibrate();

  pm::tlsTrustInit();
  pm::netInit();
  if (c.demo) demoStart();
  else pm::clientsStart();
  Serial.printf("[SETUP] ready after %lu ms, internal heap free %lu\n", (unsigned long)millis(), (unsigned long)ESP.getFreeHeap());
}

void loop() {
  pm::netTick();
  pm::discoveryTick();
  pm::diagTick();
  if (pm::cfg().demo) demoTick();
  uiTick();
  if (pm::cfg().diag) {
    pm::diagPeriodic(5000);
    static bool r1 = false, r2 = false;
    if (!r1 && millis() > 20000UL) { r1 = true; pm::diagReport(); }
    if (!r2 && millis() > 90000UL) { r2 = true; pm::diagReport(); }
  }
  delay(3);
}
