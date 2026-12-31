// demo_data - OFFLINE DEMO MODE (build option PM_DEMO 1 in monitor_config.h).
// Feeds invented, clearly labelled data through the real parser/state/UI path. The code exists only in demo builds:
// a normal build contains none of it, so a production monitor can never fall back to fake print data.
#pragma once
#include <Arduino.h>

void demoStart();      // marks both printers "connected" and starts the scripted timeline
void demoTick();       // call from loop()
