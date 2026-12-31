#include "printer_state.h"
#include <string.h>

namespace pm {

void PrinterState::init(Slot s, Model m, const char *displayName) {
  *this = PrinterState();
  slot = s; model = m;
  strncpy(name, displayName ? displayName : "", sizeof name - 1);
  name[sizeof name - 1] = 0;
}

static bool emptyId(const char *s) { return !s[0] || (s[0] == '0' && !s[1]); }

template <size_t N>
static bool idDiffers(const Field<Str<N>> &f, const Opt<Str<N>> &o) {      // a real id replacing a different real id
  return o.has && f.known && !emptyId(f.v.s) && !emptyId(o.v.s) && !(f.v == o.v);
}

template <typename T> static void keepRecent(Field<T> &f, bool inDelta, uint32_t now) {
  // Clear a job-specific field unless the same message carries it, or it changed so recently that it already
  // belongs to the NEW job (the printer sometimes announces the file a moment before gcode_state flips).
  if (inDelta || !f.known) return;
  if ((uint32_t)(now - f.changedMs) <= PM_JOB_META_GRACE_MS) return;
  f.clear();
}

void PrinterState::clearJobFields(uint32_t now, const Delta &d) {
  keepRecent(jobName, d.subtaskName.has, now);
  keepRecent(gcodeFile, d.gcodeFile.has, now);
  keepRecent(taskId, d.taskId.has, now);
  keepRecent(subtaskId, d.subtaskId.has, now);
  keepRecent(projectId, d.projectId.has, now);
  keepRecent(layer, d.layer.has, now);
  keepRecent(totalLayers, d.totalLayers.has, now);
  keepRecent(percent, d.percent.has, now);
  keepRecent(remainMin, d.remainMin.has, now);
  keepRecent(prepPercent, d.prepPercent.has, now);
  etaKnown = false;
}

void PrinterState::mergeAms(const Delta &d, uint32_t now) {
  const AmsDelta &a = d.ams;
  if (d.full && !a.has) { ams.known = false; for (auto &u : ams.unit) u = AmsUnit(); ams.trayNow = 255; }
  if (d.full && !a.hasExt) { ams.extPresent = false; ams.ext = Tray(); }
  auto applyTray = [](Tray &t, const TrayDelta &td) {
    if (td.mask & 8) {
      t.exists = td.exists;
      if (!td.exists) { t = Tray(); return; }
    }
    if (td.mask & 1) { memcpy(t.type, td.type, sizeof t.type); t.hasType = td.type[0] != 0; if (td.type[0]) t.exists = true; }
    if (td.mask & 2) { t.rgb = td.rgb; t.hasColor = true; }
    if (td.mask & 4) t.remain = td.remain;
  };
  if (a.has) {
    ams.known = true; ams.seenMs = now;
    if (a.hasTrayNow) ams.trayNow = a.trayNow;
    for (int u = 0; u < AMS_UNITS; u++) {
      const AmsUnitDelta &ud = a.unit[u];
      if (!ud.present) { if (d.full) ams.unit[u] = AmsUnit(); continue; }
      AmsUnit &us = ams.unit[u];
      us.present = true;
      if (ud.mask & 1) us.humidityIdx = ud.humidityIdx;
      if (ud.mask & 2) us.humidityPct = ud.humidityPct;
      if (ud.mask & 4) us.tempC = ud.tempC;
      // A snapshot describes every slot, and an empty one may arrive as a bare {"id":"3"}: forget the old spools first,
      // or a spool that was taken out would stay on the Details page. A delta still changes only what it carries.
      if (d.full) for (auto &old : us.tray) old = Tray();
      for (int t = 0; t < AMS_TRAYS; t++) if (ud.tray[t].mask) applyTray(us.tray[t], ud.tray[t]);
    }
  }
  if (a.hasExt) { ams.extPresent = true; applyTray(ams.ext, a.ext); ams.seenMs = now; }
}

ApplyInfo PrinterState::applyDelta(const Delta &d, uint32_t now, const WallClock &wall) {
  ApplyInfo info;
  ctr.rxMsgs++;
  lastRxMs = now;
  ctr.rxFieldReject += d.rejected;

  switch (d.kind) {
    case MsgKind::Event:
      ctr.rxInfo++;
      if (d.eventOffline) { conn.explicitOffline = true; info.wentOffline = true; }
      if (d.eventOnline) { conn.explicitOffline = false; info.wentOnline = true; }
      return info;
    case MsgKind::InfoVersion:
      ctr.rxInfo++;
      if (d.fwVersion.has) fwVersion.set(d.fwVersion.v, now);
      return info;
    case MsgKind::PrintStatus:
    case MsgKind::PrintOther:
      break;
    default:
      ctr.rxIgnored++;
      return info;
  }
  if (d.applied == 0) { ctr.rxIgnored++; return info; }            // command acks etc: must not refresh data age
  ctr.rxPrint++;

  const bool prevKnown = gstate.known;
  const GState prevG = prevKnown ? gstate.v : GState::Unknown;
  const GState newG = d.gstate.has ? d.gstate.v : prevG;
  info.prev = prevG;

  // ---- verified job change? (decided BEFORE the fields of this message are applied) ----
  const bool startsJob = prevKnown && d.gstate.has && gstateActive(newG) && !gstateActive(prevG);
  const bool swapsJob = gstateActive(prevG) && gstateActive(newG) &&
                        (idDiffers(jobName, d.subtaskName) || idDiffers(gcodeFile, d.gcodeFile) || idDiffers(taskId, d.taskId) ||
                         idDiffers(subtaskId, d.subtaskId) || idDiffers(projectId, d.projectId));
  if (startsJob || swapsJob) {
    clearJobFields(now, d);
    jobSerial++;
    info.jobChanged = true;
    probe.jobPushPending = true;
  }

  // ---- merge ----
  if (d.gstate.has) {
    info.stateChanged = gstate.set(d.gstate.v, now);
    if (d.gstateRaw.has) gstateRaw.set(d.gstateRaw.v, now);
  }
  if (d.stage.has) stage.set(d.stage.v, now);
  if (d.percent.has) percent.set(d.percent.v, now);
  if (d.remainMin.has) {
    remainMin.set(d.remainMin.v, now);
    if (wall.valid) { etaEpoch = ((wall.epochUtc + (int64_t)d.remainMin.v * 60) / 60) * 60; etaKnown = true; }
    else etaKnown = false;
  }
  if (d.layer.has) layer.set(d.layer.v, now);
  if (d.totalLayers.has) totalLayers.set(d.totalLayers.v, now);
  if (d.nozzle.has) nozzle.set(d.nozzle.v, now);
  if (d.nozzleTgt.has) nozzleTgt.set(d.nozzleTgt.v, now);
  if (d.bed.has) bed.set(d.bed.v, now);
  if (d.bedTgt.has) bedTgt.set(d.bedTgt.v, now);
  if (d.chamber.has) chamber.set(d.chamber.v, now);
  if (d.chamberTgt.has) chamberTgt.set(d.chamberTgt.v, now);
  if (d.speedLvl.has) speedLvl.set(d.speedLvl.v, now);
  if (d.wifiDbm.has) wifiDbm.set(d.wifiDbm.v, now);
  if (d.subtaskName.has) jobName.set(d.subtaskName.v, now);
  if (d.gcodeFile.has) gcodeFile.set(d.gcodeFile.v, now);
  if (d.taskId.has) taskId.set(d.taskId.v, now);
  if (d.subtaskId.has) subtaskId.set(d.subtaskId.v, now);
  if (d.projectId.has) projectId.set(d.projectId.v, now);
  if (d.prepPercent.has) prepPercent.set(d.prepPercent.v, now);
  if (d.printError.has) info.errorChanged = printError.set(d.printError.v, now);
  if (d.hasHms) {
    hmsCount.set(d.hmsCount, now);
    for (int i = 0; i < HMS_MAX; i++) hms[i] = i < d.hmsCount ? d.hms[i] : HmsItem();
  }
  mergeAms(d, now);

  if (!gstateActive(newG)) etaKnown = false;                       // finished / idle / failed: an old ETA means nothing

  // ---- freshness bookkeeping ----
  hasTelemetry = true;
  lastTelemetryMs = now;
  conn.deltaSinceConnect = true;
  conn.explicitOffline = false;
  conn.attempt = 0;                                                // a usable report: the connection really works
  conn.lastFail = FailKind::None;
  if (d.full) { conn.snapshotSinceConnect = true; lastSnapshotMs = now; info.snapshot = true; }
  info.telemetry = true;
  info.cur = gstate.known ? gstate.v : GState::Unknown;
  return info;
}

// ---- transport hooks -----------------------------------------------------------------------------------
void PrinterState::onPhase(ConnPhase p, uint32_t now) {
  if (conn.phase != p) { conn.phase = p; conn.phaseSinceMs = now; }
}
void PrinterState::onConnected(uint32_t now) {
  conn.phase = ConnPhase::Connected; conn.phaseSinceMs = now;
  conn.everConnected = true; conn.connectedAtMs = now;
  conn.snapshotSinceConnect = false; conn.deltaSinceConnect = false; conn.explicitOffline = false;
  probe.versionPending = true; probe.pushAllPending = true;
}
void PrinterState::onDisconnected(uint32_t now) {
  if (conn.phase == ConnPhase::Connected) ctr.reconnects++;
  conn.phase = ConnPhase::Backoff; conn.phaseSinceMs = now;
  conn.snapshotSinceConnect = false; conn.deltaSinceConnect = false;
}
void PrinterState::onFail(FailKind k, int32_t detail, uint32_t tlsFlags, uint32_t now) {
  if (conn.phase == ConnPhase::Connected) ctr.reconnects++;               // an established connection was lost
  conn.lastFail = k; conn.failDetail = detail; conn.tlsFlags = tlsFlags;
  conn.attempt++;
  conn.phase = ConnPhase::Backoff; conn.phaseSinceMs = now;
  conn.snapshotSinceConnect = false; conn.deltaSinceConnect = false;
}

// ---- presence ----------------------------------------------------------------------------------------------
void PrinterState::onListening(uint32_t now) {
  conn.listening = true; conn.listenSinceMs = now;
  conn.heard = false; conn.heardMs = 0; conn.heardGapMs = 0;
}
void PrinterState::onHeard(uint32_t now) {
  if (!conn.listening) { conn.listening = true; conn.listenSinceMs = now; }
  if (conn.heard) {
    const uint32_t gap = now - conn.heardMs;
    if (gap >= 500) conn.heardGapMs = gap;                           // a duplicate on the second port is not a gap
  }
  conn.heard = true; conn.heardMs = now;
}
uint32_t PrinterState::silentLimit() const {
  uint32_t lim = (uint32_t)PM_PRESENCE_LOST_MS;
  const uint32_t g4 = conn.heardGapMs * 4;
  if (g4 > lim) lim = g4 > 300000UL ? 300000UL : g4;                 // a printer that announces rarely gets more time (max 5 min)
  return lim;
}
uint32_t PrinterState::silentFor(uint32_t now) const {
  if (!conn.listening) return 0;
  return now - (conn.heard ? conn.heardMs : conn.listenSinceMs);
}
bool PrinterState::heardRecently(uint32_t now) const {
  return conn.listening && conn.heard && (uint32_t)(now - conn.heardMs) <= silentLimit();
}
bool PrinterState::seemsOff(uint32_t now) const {
  return conn.listening && silentFor(now) > silentLimit();
}

// ---- freshness ---------------------------------------------------------------------------------------------
bool PrinterState::stale(uint32_t now) const {
  if (!hasTelemetry) return false;
  const bool active = !gstate.known || gstateActive(gstate.v);      // no state yet: use the stricter threshold
  const uint32_t limit = active ? (uint32_t)PM_STALE_ACTIVE_MS : (uint32_t)PM_STALE_QUIET_MS;
  return (uint32_t)(now - lastTelemetryMs) > limit;
}

bool PrinterState::tempIsOld(const Field<float> &f, uint32_t now) const {
  if (!f.known) return false;
  const bool heating = (gstate.known && gstateActive(gstate.v)) || (nozzleTgt.known && nozzleTgt.v > 0) || (bedTgt.known && bedTgt.v > 0);
  return heating && (uint32_t)(now - f.seenMs) > (uint32_t)PM_TEMP_MAX_AGE_ACTIVE_MS;
}

bool PrinterState::synced(uint32_t now) const {
  if (conn.phase != ConnPhase::Connected || !conn.deltaSinceConnect) return false;
  return conn.snapshotSinceConnect || (uint32_t)(now - conn.connectedAtMs) >= (uint32_t)PM_SYNC_FALLBACK_MS;
}

bool PrinterState::silentTooLong(uint32_t now) const {
  if (conn.phase != ConnPhase::Connected) return false;
  const uint32_t since = conn.deltaSinceConnect ? lastTelemetryMs : conn.connectedAtMs;
  return (uint32_t)(now - since) >= (uint32_t)PM_SILENT_RECONNECT_MS;
}

// ---- probes ----------------------------------------------------------------------------------------------------
bool PrinterState::probeDue(uint32_t now, bool &wantVersion, bool &wantPushAll) const {
  wantVersion = probe.versionPending;
  const uint32_t since = (uint32_t)(now - probe.lastPushAllMs);
  const bool gapOk = !probe.everSent || since >= (uint32_t)PM_PROBE_MIN_GAP_MS;
  const bool connectGapOk = !probe.everSent || since >= 10000UL;     // reconnect flapping must not hammer the printer
  const bool periodic = !probe.everSent || since >= (uint32_t)PM_PROBE_PERIOD_MS;
  const bool silentActive = hasTelemetry && gstate.known && gstateActive(gstate.v) &&
                            (uint32_t)(now - lastTelemetryMs) >= (uint32_t)PM_PROBE_SILENT_ACTIVE_MS && gapOk;
  wantPushAll = (probe.pushAllPending && connectGapOk) || periodic || silentActive || (probe.jobPushPending && gapOk);
  if (conn.phase != ConnPhase::Connected) { wantVersion = wantPushAll = false; }
  return wantVersion || wantPushAll;
}

void PrinterState::probeSent(uint32_t now, bool version, bool pushAll) {
  if (version) probe.versionPending = false;
  if (pushAll) { probe.lastPushAllMs = now; probe.everSent = true; probe.pushAllPending = false; probe.jobPushPending = false; }
}

uint32_t PrinterState::jobKeyHash() const {
  uint32_t h = 2166136261u;
  auto mix = [&](const char *s) { while (*s) { h ^= (uint8_t)*s++; h *= 16777619u; } h ^= 0xFF; h *= 16777619u; };
  mix(jobName.known ? jobName.v.s : "");
  mix(gcodeFile.known ? gcodeFile.v.s : "");
  mix(taskId.known ? taskId.v.s : "");
  mix(subtaskId.known ? subtaskId.v.s : "");
  mix(projectId.known ? projectId.v.s : "");
  h ^= jobSerial * 2654435761u;
  return h;
}

}  // namespace pm
