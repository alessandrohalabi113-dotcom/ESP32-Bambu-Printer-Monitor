// notifications - event detection (finished / failed / needs attention / unreachable) and the banner state
// for the printer whose page is NOT on screen. Pure C++ (host-tested).
//
// Principles:
//  * events come from verified state transitions observed by this process; the first state after boot is a
//    baseline, so an old "Finished" is never a new completion
//  * every event has an id (printer, kind, job, code); an id is announced at most once
//  * connectivity trouble is its own, calmer kind - never a fictional printer error
//  * a banner never forces navigation; dismissing it keeps the current page
#pragma once
#include "printer_state.h"
#include "printer_view.h"

namespace pm {

enum class EventKind : uint8_t { None = 0, Finished, Failed, Attention, ConnLost };

struct Event {
  EventKind kind = EventKind::None;
  Slot slot = SLOT_P2S;
  uint32_t id = 0;
  uint32_t code = 0;                             // printer error code / stage, for Details
  uint32_t atMs = 0;
};

class EventDetector {
 public:
  void init(Slot s, uint32_t nowMs);
  // After PrinterState::applyDelta(). May emit up to 2 events into out[] (capacity >= 2).
  int onDelta(const PrinterState &st, const ApplyInfo &info, uint32_t nowMs, Event *out);
  // Once a second: delayed classification of pauses / failures, connectivity notice. Capacity >= 2.
  int tick(const PrinterState &st, uint32_t nowMs, Event *out);

 private:
  bool seen(uint32_t id) const;
  void remember(uint32_t id);
  uint32_t makeId(const PrinterState &st, EventKind k, uint32_t code, uint32_t salt) const;
  bool emit(const PrinterState &st, EventKind k, uint32_t code, uint32_t salt, uint32_t now, Event *out, int &n);

  Slot slot_ = SLOT_P2S;
  uint32_t ring_[PM_DEDUPE_RING] = {0};
  uint8_t ringN_ = 0, ringHead_ = 0;
  bool pausePending_ = false; uint32_t pauseSince_ = 0;
  bool failPending_ = false; uint32_t failSince_ = 0;
  bool cancelSeen_ = false;
  uint32_t pauseEpisode_ = 0, errorEpisode_ = 0, lostEpisode_ = 0;
  bool lastAttValid_ = false; uint32_t lastAttCode_ = 0, lastAttMs_ = 0;
  uint32_t lastGoodMs_ = 0;
  bool lostRaised_ = false;
};

enum class Urgency : uint8_t { Low = 0, Normal, High };

struct Banner {
  bool active = false;                           // there is something to show
  bool dismissed = false;                        // the user closed the banner
  bool unseen = false;                           // the user has not opened that printer's page since (drives the dot)
  EventKind kind = EventKind::None;
  Slot slot = SLOT_P2S;
  uint32_t id = 0, code = 0, atMs = 0;
};

class NotifCenter {
 public:
  void init();
  void post(const Event &e, Slot visibleSlot);   // an event for the visible printer is shown by its page, not as a banner
  void dismiss(Slot s);                          // banner closed; the dot stays until the page is opened
  void acknowledge(Slot s);                      // that printer's page was opened: clears banner and dot
  void clearKind(Slot s, EventKind k);           // e.g. ConnLost when the link is live again
  const Banner &banner(Slot s) const { return b_[s]; }
  // Banner to draw on top of `visibleSlot`'s page: the other printer's, if active and not dismissed.
  const Banner *forPage(Slot visibleSlot) const;
  bool dotFor(Slot s) const { return b_[s].unseen; }

  static void bannerText(const Banner &b, const char *printerName, char *out, size_t n);

 private:
  Banner b_[SLOTS];
};

}  // namespace pm
