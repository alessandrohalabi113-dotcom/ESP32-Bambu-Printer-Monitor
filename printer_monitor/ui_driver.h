// ui_driver - the firmware glue around ui_pages: LVGL display + touch drivers, gesture feeding, refresh timer,
// screen dimming, and the (optional) 4-cross touch calibration screen.
#pragma once
#include <Arduino.h>

void uiInit();                 // LVGL + drivers + pages. Call after boardInit()/touchInit()/hubInit()/cfg().
void uiTick();                 // call from loop(): LVGL timers, queued touch actions, data refresh (every 250 ms). No-op if uiInit() failed.
void uiCalibrate();            // modal: 4 crosses, saves the result; returns when done (or after a timeout)
