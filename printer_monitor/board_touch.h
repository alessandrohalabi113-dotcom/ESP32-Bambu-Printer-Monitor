// board_touch - CST3530 capacitive touch controller (hardware revision V2) on its own I2C bus (Wire1).
// Ported from the Study Tracker's hal_touch (touch input confirmed working on this board, 2026-10-14):
// 4-byte big-endian command words as in the open-source SensorLib TouchDrvCST3530 driver and Waveshare's
// esp_lcd_touch_cst3530; 100 kHz bus; INT driven low during the reset pulse.
// The debug console of the old driver was removed; counters stay for the Details page.
#pragma once
#include <Arduino.h>

// Same layout as the Study Tracker's TouchCal so a stored calibration blob is compatible.
struct TouchCal {
  uint8_t valid;          // 1 = calibration present
  uint8_t swap;           // 1 = raw X is the screen's vertical axis
  float sx, ox;           // screen_x = sx * u + ox      (u = swap ? rawY : rawX)
  float sy, oy;           // screen_y = sy * v + oy      (v = swap ? rawX : rawY)
};

struct TouchStats {
  uint32_t reads, i2cFail, noData, badSum, downs, restarts, readUsMax;
  bool present;
  uint8_t addr;
  bool calibrated;
};

bool touchInit();                                 // true if the controller answered
bool touchPresent();
// Polled by the UI every few ms. Returns true while a finger is down and fills SCREEN coordinates.
bool touchPoll(int16_t &x, int16_t &y);
void touchRaw(int &rawX, int &rawY);              // last raw point (for calibration)
TouchStats touchStats();

void touchSetCal(const TouchCal &c);
TouchCal touchGetCal();
// Four corner taps (raw + target screen px) -> calibration. False if the taps were not usable.
bool touchComputeCal(const int rawX[4], const int rawY[4], const int scrX[4], const int scrY[4], TouchCal &out);
// Is a calibration plausible for this panel (scale near 1 screen px per raw unit, no swap needed)?
bool touchCalPlausible(const TouchCal &c);
