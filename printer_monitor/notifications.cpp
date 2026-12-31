#include "notifications.h"
#include <stdio.h>
#include <string.h>

namespace pm {

void EventDetector::init(Slot s, uint32_t nowMs) {
  *this = EventDetector();
  slot_ = s;
  lastGoodMs_ = nowMs;
}

bool EventDetector::seen(uint32_t id) const {
  for (uint8_t i = 0; i < ringN_; i++) if (ring_[i] == id) return true;
  return false;
}
void EventDetector::remember(uint32_t id) {
  ring_[ringHead_] = id;
  ringHead_ = (uint8_t)((ringHead_ + 1) % PM_DEDUPE_RING);
  if (ringN_ < PM_DEDUPE_RING) ringN_++;
}
// Event identity = printer + kind + job + code + "episode" (a counter that distinguishes two separate
// occurrences of the same thing inside one job, e.g. two filament run-outs).
uint32_t EventDetector::makeId(const PrinterState &st, EventKind k, uint32_t code, uint32_t salt) const {
  uint32_t h = st.jobKeyHash();
  h ^= (uint32_t)(slot_ + 1) * 0x9E3779B1u;
  h ^= (uint32_t)(k) * 0x85EBCA6Bu;
  h ^= code * 0xC2B2AE35u;
  h ^= (salt + 1) * 0x27D4EB2Fu;
  return h ? h : 1;
}

bool EventDetector::emit(const PrinterState &st, EventKind k, uint32_t code, uint32_t salt, uint32_t now, Event *out, int &n) {
  const uint32_t id = makeId(st, k, code, salt);
  if (seen(id) || n >= 2) return false;
  remember(id);
  out[n].kind = k; out[n].slot = slot_; out[n].id = id; out[n].code = code; out[n].atMs = now;
  n++;
  if (k == EventKind::Attention) { lastAttCode_ = code; lastAttMs_ = now; lastAttValid_ = true; }
  return true;
}

int EventDetector::onDelta(const PrinterState &st, const ApplyInfo &info, uint32_t now, Event *out) {
  int n = 0;
  if (!info.telemetry) return 0;

  if (info.jobChanged) { cancelSeen_ = false; pausePending_ = false; failPending_ = false; }

  // A new non-zero error code while a job is active (or just failed): needs attention, once per occurrence.
  if (info.errorChanged && st.printError.known && st.printError.v != 0) {
    if (st.printError.v == PRINT_ERR_USER_CANCEL) cancelSeen_ = true;
    else if (gstateActive(st.gstate.v) || st.gstate.v == GState::Failed) { errorEpisode_++; emit(st, EventKind::Attention, st.printError.v, errorEpisode_, now, out, n); }
  }

  // State transitions. info.prev == Unknown means "first state this process has seen": baseline, no event.
  if (info.stateChanged && info.prev != GState::Unknown) {
    const GState cur = st.gstate.v;
    if (cur == GState::Finish && gstateActive(info.prev)) {
      emit(st, EventKind::Finished, 0, 0, now, out, n);
      pausePending_ = false;
    } else if (cur == GState::Failed && gstateActive(info.prev)) {
      failPending_ = true; failSince_ = now;                    // classify after print_error has had time to arrive
      pausePending_ = false;
    } else if (cur == GState::Pause && info.prev != GState::Pause) {
      pausePending_ = true; pauseSince_ = now; pauseEpisode_++;
    } else if (cur != GState::Pause) {
      pausePending_ = false;
    }
    if (cur != GState::Failed) failPending_ = false;
  }
  return n;
}

int EventDetector::tick(const PrinterState &st, uint32_t now, Event *out) {
  int n = 0;

  if (pausePending_ && (uint32_t)(now - pauseSince_) >= (uint32_t)PM_PAUSE_CLASSIFY_MS) {
    pausePending_ = false;
    if (st.gstate.known && st.gstate.v == GState::Pause) {
      const bool err = st.printError.known && st.printError.v != 0 && st.printError.v != PRINT_ERR_USER_CANCEL;
      const bool stg = st.stage.known && stageIsAttentionPause(st.stage.v);
      const bool alreadyTold = err && lastAttValid_ && lastAttCode_ == st.printError.v && (uint32_t)(now - lastAttMs_) < 60000u;
      if (err && !alreadyTold) emit(st, EventKind::Attention, st.printError.v, errorEpisode_, now, out, n);
      else if (!err && stg) emit(st, EventKind::Attention, 0x10000u + (uint32_t)st.stage.v, pauseEpisode_, now, out, n);
      // an ordinary pause (user, M400, user G-code) stays visible on the page but raises no banner
    }
  }
  if (failPending_ && (uint32_t)(now - failSince_) >= (uint32_t)PM_PAUSE_CLASSIFY_MS) {
    failPending_ = false;
    if (st.gstate.known && st.gstate.v == GState::Failed) {
      const uint32_t code = st.printError.known ? st.printError.v : 0;
      const bool cancelled = cancelSeen_ || code == PRINT_ERR_USER_CANCEL;
      const bool alreadyTold = code != 0 && lastAttValid_ && lastAttCode_ == code && (uint32_t)(now - lastAttMs_) < 30000u;
      if (!cancelled && !alreadyTold) emit(st, EventKind::Failed, code, 0, now, out, n);
    }
  }

  // Connectivity: judged on the link, not on the printer's state.
  const Link l = deriveLink(st, now);
  if (l == Link::Live || l == Link::Syncing) { lastGoodMs_ = now; lostRaised_ = false; }
  else if (!lostRaised_ && st.conn.everConnected && (uint32_t)(now - lastGoodMs_) >= (uint32_t)PM_CONN_LOST_NOTICE_MS && l != Link::BadConfig) {
    // Only for a printer that WAS reachable in this session: one that has simply been switched off since before we started
    // already says "Unreachable" on its own page; a banner and a dot for it every time would just be noise.
    lostRaised_ = true;
    lostEpisode_++;
    emit(st, EventKind::ConnLost, l == Link::PoweredOff ? 1u : 0u, lostEpisode_, now, out, n);   // code 1 = it was switched off
  }
  return n;
}

// ---- banners ------------------------------------------------------------------------------------------------
void NotifCenter::init() { for (auto &b : b_) b = Banner(); }

static Urgency urgency(EventKind k) {
  switch (k) { case EventKind::Attention: case EventKind::Failed: return Urgency::High;
               case EventKind::Finished: return Urgency::Normal; default: return Urgency::Low; }
}

void NotifCenter::post(const Event &e, Slot visibleSlot) {
  if (e.kind == EventKind::None || e.slot >= SLOTS) return;
  if (e.slot == visibleSlot) return;                              // the page itself shows it
  Banner &b = b_[e.slot];
  // do not let a calm notice (connectivity) replace something the user has not seen yet
  if (b.active && !b.dismissed && urgency(e.kind) < urgency(b.kind)) return;
  b.active = true; b.dismissed = false;
  b.unseen = e.kind != EventKind::ConnLost;                       // a connectivity notice gets a banner but no "something happened" dot
  b.kind = e.kind; b.slot = e.slot; b.id = e.id; b.code = e.code; b.atMs = e.atMs;
}

void NotifCenter::dismiss(Slot s) { if (s < SLOTS) b_[s].dismissed = true; }
void NotifCenter::acknowledge(Slot s) { if (s < SLOTS) b_[s] = Banner(); }
void NotifCenter::clearKind(Slot s, EventKind k) {
  if (s < SLOTS && b_[s].active && b_[s].kind == k) b_[s] = Banner();
}

const Banner *NotifCenter::forPage(Slot visibleSlot) const {
  for (int s = 0; s < SLOTS; s++) {
    if (s == visibleSlot) continue;
    if (b_[s].active && !b_[s].dismissed) return &b_[s];
  }
  return nullptr;
}

void NotifCenter::bannerText(const Banner &b, const char *name, char *out, size_t n) {
  switch (b.kind) {
    case EventKind::Finished: snprintf(out, n, "%s finished printing", name); break;
    case EventKind::Failed: snprintf(out, n, "%s print failed", name); break;
    case EventKind::Attention: snprintf(out, n, "%s needs attention", name); break;
    case EventKind::ConnLost: snprintf(out, n, b.code == 1 ? "%s turned off" : "%s unreachable", name); break;
    default: snprintf(out, n, "%s", name); break;
  }
}

}  // namespace pm
