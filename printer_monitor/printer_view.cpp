#include "printer_view.h"
#include "job_title.h"
#include <stdio.h>
#include <string.h>

namespace pm {

Caps capsFor(Model m) {
  switch (m) {
    case Model::P2S: return {true, false, true};     // chamber sensor, AMS family (the P2S works with AMS / AMS 2 Pro)
    case Model::A1:  return {false, true, false};    // no chamber sensor, AMS lite
    default:         return {false, false, false};
  }
}

const char *phaseLabel(Phase p) {
  switch (p) {
    case Phase::Waiting: return "Waiting for data"; case Phase::Idle: return "Ready"; case Phase::Preparing: return "Preparing";
    case Phase::Heating: return "Heating"; case Phase::Printing: return "Printing"; case Phase::Paused: return "Paused";
    case Phase::Finished: return "Finished"; case Phase::Cancelled: return "Cancelled"; case Phase::Failed: return "Print failed";
    case Phase::Attention: return "Needs attention"; default: return "Unknown state";
  }
}

const char *linkChip(Link l) {
  switch (l) {
    case Link::Waiting: return "Waiting"; case Link::Connecting: return "Connecting"; case Link::Reconnecting: return "Reconnecting";
    case Link::WifiDown: return "No Wi-Fi"; case Link::ClockWait: return "Setting clock"; case Link::ClockNotSynced: return "Clock not set";
    case Link::Unreachable: return "Unreachable"; case Link::PortClosed: return "Refused"; case Link::TlsError: return "TLS error";
    case Link::AuthError: return "Access code"; case Link::BrokerRefused: return "Refused"; case Link::Syncing: return "Syncing";
    case Link::NoData: return "No data"; case Link::Live: return "Live"; case Link::Stale: return "Stale"; case Link::Offline: return "Offline";
    case Link::BadConfig: return "Not set up"; case Link::LowMemory: return "Low memory"; case Link::PoweredOff: return "Turned off";
    default: return "Unsupported";
  }
}

const char *linkExplain(Link l) {
  switch (l) {
    case Link::Waiting: return "Waiting for printer data...";
    case Link::Connecting: return "Connecting to the printer...";
    case Link::Reconnecting: return "Connection lost. Retrying...";
    case Link::WifiDown: return "Wi-Fi is not connected.";
    case Link::ClockWait: return "Waiting for network time (needed to check the printer's certificate).";
    case Link::ClockNotSynced: return "Network time unavailable, so the certificate cannot be checked.";
    case Link::Unreachable: return "Printer not reachable. Check that it is on, on this Wi-Fi, and the IP address.";
    case Link::PortClosed: return "Connection refused. Is local (LAN) access enabled on the printer?";
    case Link::TlsError: return "Secure connection failed. See Details.";
    case Link::AuthError: return "Access code rejected. Check it on the printer.";
    case Link::BrokerRefused: return "The printer refused the connection. See Details.";
    case Link::Syncing: return "Connected. Waiting for a current snapshot...";
    case Link::NoData: return "Connected, but no readable reports arrived.";
    case Link::Stale: return "No recent report from the printer.";
    case Link::Offline: return "The printer reported that it went offline.";
    case Link::BadConfig: return "Settings missing or invalid.";
    case Link::LowMemory: return "Not enough memory. In Arduino IDE set Tools > PSRAM > OPI PSRAM and upload again.";
    case Link::Unsupported: return "Reports received, but in a format this firmware cannot read.";
    case Link::PoweredOff: return "The printer is switched off: it does not answer and has stopped announcing itself on the network. (Or it lost its Wi-Fi.)";
    default: return "";
  }
}

const char *speedName(uint8_t l) {
  switch (l) { case 1: return "Silent"; case 2: return "Standard"; case 3: return "Sport"; case 4: return "Ludicrous"; default: return "?"; }
}

static Link failLink(FailKind k, bool knownBefore) {
  switch (k) {
    case FailKind::None: return knownBefore ? Link::Reconnecting : Link::Connecting;
    case FailKind::NoWifi: return Link::WifiDown;
    case FailKind::ClockNotSynced: return Link::ClockNotSynced;
    case FailKind::Dns: case FailKind::Unreachable: return Link::Unreachable;
    case FailKind::PortClosed: return Link::PortClosed;
    case FailKind::TlsVerify: case FailKind::TlsHandshake: return Link::TlsError;
    case FailKind::AuthRejected: return Link::AuthError;
    case FailKind::BrokerRefused: return Link::BrokerRefused;
    case FailKind::NoData: return Link::NoData;
    case FailKind::UnsupportedData: return Link::Unsupported;
    case FailKind::BadConfig: return Link::BadConfig;
    case FailKind::LowMemory: return Link::LowMemory;
    default: return Link::Reconnecting;
  }
}

// Failures that say nothing more than "the printer did not talk to us": once the printer has also stopped announcing itself,
// "switched off" is the better description. Problems on the monitor's side (Wi-Fi, clock, memory, settings) keep their own name.
static bool printerSideFailure(Link l) {
  switch (l) {
    case Link::Connecting: case Link::Reconnecting: case Link::Unreachable: case Link::PortClosed: case Link::TlsError:
    case Link::AuthError: case Link::BrokerRefused: case Link::NoData: case Link::Unsupported: return true;
    default: return false;
  }
}

Link deriveLink(const PrinterState &st, uint32_t now) {
  const ConnInfo &c = st.conn;
  const bool had = st.hasTelemetry || c.everConnected;
  if (c.explicitOffline) return Link::Offline;
  const bool off = st.seemsOff(now);
  switch (c.phase) {
    case ConnPhase::Idle: return Link::Waiting;
    case ConnPhase::WaitWifi: return Link::WifiDown;
    case ConnPhase::WaitClock: return Link::ClockWait;
    case ConnPhase::Connecting: {
      // A retry after a failure keeps showing that failure (or "Turned off") instead of flipping to "Connecting" and back
      // on every attempt.
      const Link l = (c.attempt > 0 && c.lastFail != FailKind::None) ? failLink(c.lastFail, had) : failLink(FailKind::None, had);
      return (off && printerSideFailure(l)) ? Link::PoweredOff : l;
    }
    case ConnPhase::Backoff: {
      const Link l = failLink(c.lastFail, had);
      return (off && printerSideFailure(l)) ? Link::PoweredOff : l;
    }
    case ConnPhase::Connected:
      if (!c.deltaSinceConnect) {
        if ((uint32_t)(now - c.phaseSinceMs) > (uint32_t)PM_NO_DATA_TIMEOUT_MS) return Link::NoData;
        return st.hasTelemetry ? Link::Syncing : Link::Waiting;
      }
      if (!st.synced(now)) return Link::Syncing;
      if (st.stale(now)) return off ? Link::PoweredOff : Link::Stale;      // the session has not timed out yet, but the printer went quiet
      return Link::Live;
  }
  return Link::Waiting;
}

static bool attentionError(const PrinterState &st) {
  return st.printError.known && st.printError.v != 0 && st.printError.v != PRINT_ERR_USER_CANCEL;
}

Phase derivePhase(const PrinterState &st, char *sub, size_t n) {
  if (sub && n) sub[0] = 0;
  auto setSub = [&](const char *t) { if (sub && n && t) snprintf(sub, n, "%s", t); };
  const int stg = st.stage.known ? st.stage.v : -1;
  if (!st.gstate.known) return st.hasTelemetry ? Phase::Unknown : Phase::Waiting;
  switch (st.gstate.v) {
    case GState::Idle: return Phase::Idle;
    case GState::Init: case GState::Slicing: return Phase::Preparing;
    case GState::Prepare:
      if (stageIsHeating(stg)) { setSub(stageText(stg)); return Phase::Heating; }
      if (st.stage.known && !stageIsIdleLike(stg) && stageText(stg)) setSub(stageText(stg));
      return Phase::Preparing;
    case GState::Running:
      if (stageIsHeating(stg)) { setSub(stageText(stg)); return Phase::Heating; }
      if (st.stage.known && !stageIsIdleLike(stg) && !stageIsPrinting(stg)) {
        if (stageText(stg)) setSub(stageText(stg)); else if (sub && n) snprintf(sub, n, "Stage %d", stg);
      }
      return Phase::Printing;
    case GState::Pause:
      if (st.stage.known && stageText(stg) && !stageIsPrinting(stg)) setSub(stageText(stg));
      if ((st.stage.known && stageIsAttentionPause(stg)) || attentionError(st)) {
        if (!sub || !sub[0]) { if (attentionError(st) && sub && n) snprintf(sub, n, "Error %08lX", (unsigned long)st.printError.v); }
        return Phase::Attention;
      }
      return Phase::Paused;
    case GState::Finish: return Phase::Finished;
    case GState::Failed:
      if (st.printError.known && st.printError.v == PRINT_ERR_USER_CANCEL) return Phase::Cancelled;
      if (attentionError(st) && sub && n) snprintf(sub, n, "Error %08lX", (unsigned long)st.printError.v);
      return Phase::Failed;
    default: return Phase::Unknown;
  }
}

static void mkTemp(TempView &t, const Field<float> &cur, const Field<float> &tgt, bool old) {
  t.known = cur.known; t.cur = cur.v; t.old = cur.known && old;
  t.tgtKnown = tgt.known; t.tgt = tgt.v;
}

static void copyTray(TrayView &dst, const Tray &t) {
  dst.exists = t.exists;
  memcpy(dst.type, t.type, sizeof dst.type);
  dst.hasColor = t.hasColor; dst.rgb = t.rgb; dst.remain = t.remain;
}

void makeView(const PrinterState &st, uint32_t now, const WallClock &wall, PrinterView &v) {
  v = PrinterView();
  v.slot = st.slot; v.model = st.model;
  strncpy(v.name, st.name, sizeof v.name - 1);

  v.link = deriveLink(st, now);
  v.fail = st.conn.lastFail;
  v.hasData = st.hasTelemetry;
  v.hadData = st.hasTelemetry;
  v.heardRecently = st.heardRecently(now);
  v.silentMs = st.silentFor(now);
  v.dataAgeMs = st.telemetryAge(now);
  v.attempt = st.conn.attempt; v.failDetail = st.conn.failDetail; v.tlsFlags = st.conn.tlsFlags;
  v.dim = st.hasTelemetry && v.link != Link::Live;
  v.ctr = st.ctr;
  v.jobSerial = st.jobSerial;

  v.phase = derivePhase(st, v.subText, sizeof v.subText);
  if (st.gstate.known && st.gstate.v == GState::Other) {
    v.stateOther = true;
    strncpy(v.stateRaw, st.gstateRaw.known ? st.gstateRaw.v.s : "", sizeof v.stateRaw - 1);
  }

  const bool active = st.gstate.known && gstateActive(st.gstate.v);
  const bool jobShown = active || (st.gstate.known && (st.gstate.v == GState::Finish || st.gstate.v == GState::Failed));

  // progress only while a job is shown; an idle printer is "Ready", never "0%"
  if (jobShown && st.percent.known) { v.percentKnown = true; v.percent = st.percent.v; }
  if (active && st.remainMin.known) {
    v.remainKnown = true; v.remainMin = st.remainMin.v;
    // 0 minutes while the job is clearly not done means "no estimate yet", not "finishing now"
    if (st.remainMin.v == 0 && !(st.percent.known && st.percent.v >= 100)) { v.remainKnown = false; v.estimating = true; }
  } else if (active) {
    v.estimating = true;
  }
  // A paused print keeps its time left, but nobody knows when it goes on: no finish time then.
  const bool paused = st.gstate.known && st.gstate.v == GState::Pause;
  if (v.remainKnown && !paused && st.etaKnown && wall.valid && v.link == Link::Live) {
    fmtEta(st.etaEpoch, wall.epochUtc, v.etaText, sizeof v.etaText);
    v.etaKnown = true;
  }
  if (jobShown && st.jobName.known && !st.jobName.v.empty()) { v.jobKnown = true; snprintf(v.job, sizeof v.job, "%s", st.jobName.v.s); }
  if (jobShown && st.gcodeFile.known && !st.gcodeFile.v.empty()) { v.fileKnown = true; snprintf(v.file, sizeof v.file, "%s", st.gcodeFile.v.s); }
  if (jobShown && !v.jobKnown && v.fileKnown) { v.jobKnown = true; snprintf(v.job, sizeof v.job, "%s", v.file); }
  if (v.jobKnown) shortJobTitle(v.job, v.title, sizeof v.title);

  const Caps caps = capsFor(st.model);
  mkTemp(v.nozzle, st.nozzle, st.nozzleTgt, st.tempIsOld(st.nozzle, now));
  mkTemp(v.bed, st.bed, st.bedTgt, st.tempIsOld(st.bed, now));
  v.chamberSupported = caps.chamberSensor;
  if (caps.chamberSensor) mkTemp(v.chamber, st.chamber, st.chamberTgt, false);   // an absent sensor value is "unknown", never 0 C

  if (jobShown && st.layer.known && st.totalLayers.known && st.totalLayers.v > 0) {
    v.layerKnown = true; v.layer = st.layer.v; v.totalLayers = st.totalLayers.v;
  }
  if (st.stage.known) { v.stageKnown = true; v.stage = st.stage.v; }
  if (st.speedLvl.known) { v.speedKnown = true; v.speedLvl = st.speedLvl.v; }
  if (st.wifiDbm.known) { v.wifiKnown = true; v.wifiDbm = st.wifiDbm.v; }
  if (st.printError.known) { v.errorKnown = true; v.printError = st.printError.v; }
  if (st.hmsCount.known) { v.hmsCount = st.hmsCount.v; for (int i = 0; i < HMS_MAX; i++) v.hms[i] = st.hms[i]; }
  if (st.fwVersion.known) snprintf(v.fw, sizeof v.fw, "%s", st.fwVersion.v.s);

  if (st.ams.known || st.ams.extPresent) {
    v.amsKnown = true;
    v.trayNow = st.ams.trayNow;
    for (int u = 0; u < AMS_UNITS; u++) {
      const AmsUnit &us = st.ams.unit[u];
      if (!us.present) continue;
      v.unitPresent[u] = true; v.unitCount++;
      v.unitHumIdx[u] = us.humidityIdx; v.unitHumPct[u] = us.humidityPct;
      for (int t = 0; t < AMS_TRAYS; t++) {
        if (!us.tray[t].exists) continue;
        TrayView &tv = v.trays[v.trayCount++];
        copyTray(tv, us.tray[t]);
        tv.unit = (uint8_t)u; tv.idx = (uint8_t)t;
        tv.active = (st.ams.trayNow == u * 4 + t);
      }
    }
    if (st.ams.extPresent && st.ams.ext.exists) {
      v.extPresent = true; copyTray(v.ext, st.ams.ext); v.ext.active = (st.ams.trayNow == 254);
    }
  }

  // A switched-off printer is shown as "Turned off" - not as its last job with old temperatures, as if it were still running.
  if (v.link == Link::PoweredOff) {
    v.hasData = false; v.dim = false;
    v.phase = Phase::Waiting; v.subText[0] = 0;
    v.percentKnown = v.remainKnown = v.estimating = v.etaKnown = v.jobKnown = v.fileKnown = v.layerKnown = false;
    v.title[0] = 0;
    v.nozzle = TempView(); v.bed = TempView(); v.chamber = TempView();
  }
}

}  // namespace pm
