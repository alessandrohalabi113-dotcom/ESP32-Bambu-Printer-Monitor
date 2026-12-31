// diag - sanitized diagnostics: serial console, step-by-step report, message key-tree capture.
//
// Everything printed here is safe to paste into an issue or a chat: the Wi-Fi password and the printers' access codes are
// never printed anywhere; serial numbers, IP addresses and the Wi-Fi name are masked; message CONTENT is never dumped -
// the capture shows key names and value types only (plus a short allow-list of enum-like values such as gcode_state).
#pragma once
#include <Arduino.h>
#include "pm_types.h"

namespace pm {

void diagBoot();                                       // configuration summary at start-up (sanitized)
void diagTick();                                       // non-blocking serial console; call from loop()
void diagReport();                                     // the full sanitized report ('d' on the console)
void diagCapture(Slot s, const char *json, size_t len);// key/type tree of one message (called by the transport when requested)
// Periodic one-line-per-printer status in the diagnostic build.
void diagPeriodic(uint32_t everyMs);

}  // namespace pm
