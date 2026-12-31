// printer_hub - the one place where per-printer state lives at run time, with a mutex around it.
//
// Writers: the two MQTT tasks (one per printer) and the supervisor task.  Reader: the UI task, which never touches
// PrinterState - it gets copies (PrinterView / Banner) made under the lock.  Critical sections are short (a merge of
// one parsed message, or a copy of ~1 KB); nothing blocks on the network while the lock is held.
#pragma once
#include <Arduino.h>
#include "notifications.h"
#include "printer_view.h"

namespace pm {

void hubInit();

// ---- transport side ----
void hubOnPhase(Slot s, ConnPhase p);
void hubOnConnected(Slot s);
void hubOnDisconnected(Slot s);
void hubOnFail(Slot s, FailKind k, int32_t detail, uint32_t tlsFlags);
void hubApply(Slot s, const Delta &d);                          // merge + event detection + banners
void hubCountParseFailure(Slot s, bool noMemory);
void hubSetAsmCounters(Slot s, const Counters &asmCounters);    // oversize / fragment / topic drops counted by the assembler
uint32_t hubAttemptCount(Slot s);                               // consecutive failed attempts (drives the back-off)
bool hubEverConnected(Slot s);
bool hubProbeDue(Slot s, bool &wantVersion, bool &wantPushAll);
void hubProbeSent(Slot s, bool version, bool pushAll);
bool hubSilentTooLong(Slot s);                                  // connected but no reports in spite of the probes
void hubNoteTaskStack(Slot s, uint32_t freeBytes);              // diagnostics: MQTT task stack headroom

// ---- presence (discovery.cpp: the printers' own network announcements) ----
void hubOnListening();                                          // the announcement listener (re)started
void hubOnHeard(Slot s);                                        // printer s announced itself
bool hubSeemsOff(Slot s);                                       // silent long enough to count as switched off

// ---- UI side ----
void hubView(Slot s, PrinterView &out);                         // consistent copy for drawing
void hubTick();                                                 // ~1 Hz: delayed event classification, connectivity notices
void hubSetVisible(Slot s);                                     // page on screen; its own events are not shown as banners
bool hubBanner(Slot visible, Banner &out);                      // banner to draw over `visible`'s page
bool hubDot(Slot s);                                            // unseen-event dot for the nav button pointing at s
void hubDismiss(Slot s);
void hubAcknowledge(Slot s);
uint32_t hubTaskStackFree(Slot s);

}  // namespace pm
