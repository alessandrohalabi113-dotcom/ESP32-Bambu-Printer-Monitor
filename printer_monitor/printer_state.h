// printer_state - the merge model for ONE printer. Pure C++ (host-tested); no locking in here: the firmware
// wraps each PrinterState in a mutex (printer_hub.cpp) and hands the UI a copy (PrinterView).
//
// Rules implemented here (see docs/ARCHITECTURE.md):
//  * partial / delta reports are merged field by field; an absent key never resets anything
//  * every field remembers when it was seen and when it last changed
//  * "report age" = last status report that carried telemetry, not MQTT traffic
//  * a verified job change clears job-specific fields (and only those) so a new print can't inherit the last
//    print's name, layers or ETA
//  * remaining time is minutes; it is never counted down locally
#pragma once
#include "pm_types.h"
#include "pm_tunables.h"

namespace pm {

struct WallClock {                               // result of a real SNTP sync, or valid=false
  bool valid = false;
  int64_t epochUtc = 0;
};

struct ApplyInfo {
  bool telemetry = false;                        // the message refreshed telemetry (report age was reset)
  bool snapshot = false;
  bool jobChanged = false;                       // verified new job: job-specific fields were cleared
  bool stateChanged = false;
  GState prev = GState::Unknown, cur = GState::Unknown;
  bool errorChanged = false;
  bool wentOffline = false, wentOnline = false;
};

struct ProbeState {
  uint32_t lastPushAllMs = 0;
  bool everSent = false;
  bool versionPending = true;                    // ask get_version once per connection
  bool pushAllPending = true;                    // ask pushall right after (re)connecting
  bool jobPushPending = false;                   // ask pushall after a verified job change (fills in late metadata)
};

struct PrinterState {
  Slot slot = SLOT_P2S;
  Model model = Model::Unknown;
  char name[16] = {0};

  // ---- telemetry (all with provenance) ----
  Field<GState> gstate; Field<Str<16>> gstateRaw;
  Field<int16_t> stage;
  Field<uint8_t> percent;
  Field<uint32_t> remainMin;
  Field<uint32_t> layer, totalLayers;
  Field<float> nozzle, nozzleTgt, bed, bedTgt, chamber, chamberTgt;
  Field<uint8_t> speedLvl;
  Field<int16_t> wifiDbm;
  Field<Str<96>> jobName; Field<Str<64>> gcodeFile;
  Field<Str<24>> taskId, subtaskId, projectId;
  Field<uint32_t> printError;
  Field<uint8_t> prepPercent;
  Field<uint8_t> hmsCount; HmsItem hms[HMS_MAX];
  AmsState ams;
  Field<Str<24>> fwVersion;

  // ---- bookkeeping ----
  bool hasTelemetry = false;
  uint32_t lastTelemetryMs = 0;                  // last status report with telemetry (monotonic ms)
  uint32_t lastSnapshotMs = 0;
  uint32_t lastRxMs = 0;                         // any parsed message (diagnostics only; never used for freshness)
  uint32_t jobSerial = 0;                        // increments on each verified new job
  bool etaKnown = false; int64_t etaEpoch = 0;   // finish time, fixed when the remaining-time value was received
  ConnInfo conn;
  Counters ctr;
  ProbeState probe;

  void init(Slot s, Model m, const char *displayName);

  // Merge one parsed message. `wall` is used only to fix the ETA at the moment remaining time is received.
  ApplyInfo applyDelta(const Delta &d, uint32_t nowMs, const WallClock &wall);

  // ---- transport hooks (called by printer_client) ----
  void onPhase(ConnPhase p, uint32_t nowMs);
  void onConnected(uint32_t nowMs);
  void onDisconnected(uint32_t nowMs);
  void onFail(FailKind k, int32_t detail, uint32_t tlsFlags, uint32_t nowMs);

  // ---- presence (the printer's own network announcements) ----
  void onListening(uint32_t nowMs);              // the announcement listener (re)started: nothing heard yet
  void onHeard(uint32_t nowMs);                  // this printer announced itself
  uint32_t silentLimit() const;                  // how long without an announcement counts as "switched off"
  bool heardRecently(uint32_t nowMs) const;      // it announced itself within silentLimit(): it is switched on
  bool seemsOff(uint32_t nowMs) const;           // listening long enough and nothing from this printer: switched off
  uint32_t silentFor(uint32_t nowMs) const;      // time since its last announcement (or since listening started)

  // ---- freshness ----
  bool stale(uint32_t nowMs) const;              // telemetry known but too old for the current activity level
  uint32_t telemetryAge(uint32_t nowMs) const { return hasTelemetry ? (uint32_t)(nowMs - lastTelemetryMs) : 0; }
  bool tempIsOld(const Field<float> &f, uint32_t nowMs) const;   // heaters on / printing, but not re-reported recently
  bool synced(uint32_t nowMs) const;             // enough current data after a (re)connect to call it live
  bool silentTooLong(uint32_t nowMs) const;      // connected, but no report for PM_SILENT_RECONNECT_MS: start a new session

  // ---- read-only probe scheduling ----
  // true when a probe should be sent now; sets wantVersion / wantPushAll. Call probeSent() after sending.
  bool probeDue(uint32_t nowMs, bool &wantVersion, bool &wantPushAll) const;
  void probeSent(uint32_t nowMs, bool version, bool pushAll);

  uint32_t jobKeyHash() const;                   // identity hash of the current job fields (for event ids)
  bool activeJob() const { return gstate.known && gstateActive(gstate.v); }

 private:
  void clearJobFields(uint32_t nowMs, const Delta &d);
  void mergeAms(const Delta &d, uint32_t nowMs);
};

}  // namespace pm
