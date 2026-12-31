// pm_types.h - plain data types shared by the parser, the state model, the event detector and the UI.
// No Arduino / ESP-IDF / LVGL includes here: this header (and everything that only includes it) is compiled
// unchanged by the host tests under test/.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace pm {

constexpr int SLOTS = 2;                       // exactly two printers; slot order = page order
enum Slot : uint8_t { SLOT_P2S = 0, SLOT_A1 = 1 };

enum class Model : uint8_t { Unknown = 0, P2S, A1 };
inline const char *modelName(Model m) {
  switch (m) { case Model::P2S: return "P2S"; case Model::A1: return "A1"; default: return "?"; }
}

// ------------------------------------------------------------------------------------------------
// Fixed-capacity UTF-8 string. Copies are always truncated on a character boundary and control
// characters are replaced by spaces, so a hostile or odd file name can never break a label.
// ------------------------------------------------------------------------------------------------
// Number of bytes (<= cap) of s[0..len) that can be kept without cutting a UTF-8 sequence in half.
inline size_t utf8SafeLen(const char *s, size_t len, size_t cap) {
  if (len <= cap) return len;
  size_t cut = cap;                                                        // s[cut] is the first byte that would be dropped
  while (cut > 0 && ((unsigned char)s[cut] & 0xC0) == 0x80) cut--;         // it continues a character: drop that character entirely
  return cut;
}

template <size_t N> struct Str {
  char s[N];
  Str() { s[0] = 0; }
  void clear() { s[0] = 0; }
  void set(const char *src, size_t n = (size_t)-1) {
    if (!src) { s[0] = 0; return; }
    size_t len = 0;
    if (n == (size_t)-1) { while (src[len]) len++; } else { while (len < n && src[len]) len++; }
    size_t keep = utf8SafeLen(src, len, N - 1);
    for (size_t i = 0; i < keep; i++) { unsigned char c = (unsigned char)src[i]; s[i] = (c < 0x20 || c == 0x7F) ? ' ' : (char)c; }
    s[keep] = 0;
  }
  bool operator==(const Str &o) const { return strcmp(s, o.s) == 0; }
  bool empty() const { return s[0] == 0; }
  const char *c_str() const { return s; }
};

template <typename T> struct Opt {            // "value present in this message"
  bool has = false;
  T v{};
  void set(const T &x) { v = x; has = true; }
};

// A value that remembers whether it is known, when it was last reported and when it last changed.
// "zero", "unknown" and "stale" are three different things: known=false means we have never been told.
template <typename T> struct Field {
  T v{};
  bool known = false;
  uint32_t seenMs = 0;                         // monotonic ms of the last report that carried this key
  uint32_t changedMs = 0;                      // monotonic ms when the value last differed from the previous one
  bool set(const T &nv, uint32_t now) {
    bool changed = !known || !(v == nv);
    if (changed) changedMs = now;
    v = nv; known = true; seenMs = now;
    return changed;
  }
  void clear() { v = T{}; known = false; seenMs = 0; changedMs = 0; }
  uint32_t age(uint32_t now) const { return known ? (uint32_t)(now - seenMs) : 0; }
};

// ------------------------------------------------------------------------------------------------
// Printer job state as reported in print.gcode_state. Anything we do not recognise is Other (the raw
// text is kept for the Details page) - never guessed into a known state.
// ------------------------------------------------------------------------------------------------
enum class GState : uint8_t { Unknown = 0, Idle, Init, Slicing, Prepare, Running, Pause, Finish, Failed, Other };
inline const char *gstateName(GState g) {
  switch (g) {
    case GState::Idle: return "IDLE"; case GState::Init: return "INIT"; case GState::Slicing: return "SLICING";
    case GState::Prepare: return "PREPARE"; case GState::Running: return "RUNNING"; case GState::Pause: return "PAUSE";
    case GState::Finish: return "FINISH"; case GState::Failed: return "FAILED"; case GState::Other: return "OTHER";
    default: return "UNKNOWN";
  }
}
inline bool gstateActive(GState g) {           // a job is (probably) in progress
  return g == GState::Init || g == GState::Slicing || g == GState::Prepare || g == GState::Running || g == GState::Pause;
}

constexpr uint32_t PRINT_ERR_USER_CANCEL = 50348044u;   // 0x0300400C, "cancelled by user" (ha-bambulab, pybambu/models.py)

// ------------------------------------------------------------------------------------------------
// AMS / AMS Lite. Humidity on the wire is a categorical index (1..5) in "humidity" and, on newer
// firmware, a percentage in "humidity_raw" - they are kept apart and never mixed.
// ------------------------------------------------------------------------------------------------
constexpr int AMS_UNITS = 4;
constexpr int AMS_TRAYS = 4;
constexpr int HMS_MAX = 4;
constexpr int8_t TEMP_UNKNOWN_I8 = -128;

struct TrayDelta {
  uint8_t mask = 0;                            // 1 type, 2 colour, 4 remain, 8 exists
  bool exists = false;
  char type[10] = {0};
  uint32_t rgb = 0;                            // 0xRRGGBB
  int8_t remain = -1;                          // percent, -1 = unknown (non-RFID spools report -1)
};
struct AmsUnitDelta {
  bool present = false;
  uint8_t id = 0;
  uint8_t mask = 0;                            // 1 humidity index, 2 humidity percent, 4 temperature
  uint8_t humidityIdx = 0;                     // 1..5
  int8_t humidityPct = -1;
  int8_t tempC = TEMP_UNKNOWN_I8;
  TrayDelta tray[AMS_TRAYS];
};
struct AmsDelta {
  bool has = false;                            // an "ams" object was present
  bool hasTrayNow = false;
  int16_t trayNow = 255;                       // 255 none, 254 external spool, else unit*4+tray
  uint8_t nUnits = 0;
  AmsUnitDelta unit[AMS_UNITS];
  bool hasExt = false;
  TrayDelta ext;
};

struct Tray {
  bool exists = false;
  bool hasType = false; char type[10] = {0};
  bool hasColor = false; uint32_t rgb = 0;
  int8_t remain = -1;
};
struct AmsUnit {
  bool present = false;
  uint8_t humidityIdx = 0;
  int8_t humidityPct = -1;
  int8_t tempC = TEMP_UNKNOWN_I8;
  Tray tray[AMS_TRAYS];
};
struct AmsState {
  bool known = false;
  uint32_t seenMs = 0;
  int16_t trayNow = 255;
  AmsUnit unit[AMS_UNITS];
  Tray ext; bool extPresent = false;
};

struct HmsItem { uint32_t attr = 0, code = 0; };

// ------------------------------------------------------------------------------------------------
// One parsed MQTT message, before it is merged into the state. Only keys that were present AND valid
// have has==true.
// ------------------------------------------------------------------------------------------------
enum class MsgKind : uint8_t { Unknown = 0, PrintStatus, PrintOther, InfoVersion, Event, Other };

struct Delta {
  MsgKind kind = MsgKind::Unknown;
  bool full = false;                           // a full snapshot (push_status msg==0, or a very large status report)
  uint8_t applied = 0;                         // recognised telemetry fields found
  uint8_t rejected = 0;                        // recognised keys with an invalid type / out-of-range value
  bool eventOffline = false;                   // explicit "client.disconnected" event
  bool eventOnline = false;

  Opt<GState> gstate; Opt<Str<16>> gstateRaw;
  Opt<int16_t> stage;                          // stg_cur; -1 = none
  Opt<uint8_t> percent;                        // mc_percent 0..100
  Opt<uint32_t> remainMin;                     // mc_remaining_time, MINUTES
  Opt<uint32_t> layer, totalLayers;
  Opt<float> nozzle, nozzleTgt, bed, bedTgt, chamber, chamberTgt;
  Opt<uint8_t> speedLvl;                       // 1..4
  Opt<int16_t> wifiDbm;                        // printer-reported Wi-Fi signal
  Opt<Str<96>> subtaskName;
  Opt<Str<64>> gcodeFile;
  Opt<Str<24>> taskId, subtaskId, projectId;
  Opt<uint32_t> printError;
  Opt<uint8_t> prepPercent;                    // gcode_file_prepare_percent
  bool hasHms = false; uint8_t hmsCount = 0; HmsItem hms[HMS_MAX];
  AmsDelta ams;
  Opt<Str<24>> fwVersion;                      // info.get_version -> ota module sw_ver
  Opt<Str<16>> productName;
};

// ------------------------------------------------------------------------------------------------
// Connection bookkeeping (written by the transport, read by the state model / UI).
// ------------------------------------------------------------------------------------------------
enum class ConnPhase : uint8_t { Idle = 0, WaitWifi, WaitClock, Connecting, Connected, Backoff };   // Connected = TLS + MQTT up and subscribed
enum class FailKind : uint8_t {
  None = 0, NoWifi, ClockNotSynced, Dns, Unreachable, PortClosed, TlsVerify, TlsHandshake, AuthRejected,
  BrokerRefused, NoData, UnsupportedData, BadConfig, LowMemory, Other
};

struct ConnInfo {
  ConnPhase phase = ConnPhase::Idle;
  FailKind lastFail = FailKind::None;
  int32_t failDetail = 0;                      // errno / esp_err / connect return code, kind-specific
  uint32_t tlsFlags = 0;                       // mbedtls verify flags when lastFail==TlsVerify
  uint32_t attempt = 0;                        // consecutive failed attempts (0 after a good connection)
  uint32_t phaseSinceMs = 0;
  bool everConnected = false;
  uint32_t connectedAtMs = 0;
  bool snapshotSinceConnect = false;           // a full snapshot arrived on the current connection
  bool deltaSinceConnect = false;              // at least one status report arrived on the current connection
  bool explicitOffline = false;                // the printer / broker said so

  // Presence = the printer's own network announcements (announce.h). A switched-on printer sends one about every 5 s;
  // they stop when it is switched off. Independent of the MQTT connection.
  bool listening = false;                      // the monitor is listening for announcements (since listenSinceMs)
  uint32_t listenSinceMs = 0;
  bool heard = false;                          // this printer announced itself since listening (re)started
  uint32_t heardMs = 0;                        // its last announcement
  uint32_t heardGapMs = 0;                     // gap between its last two announcements (stretches the "silent" limit)
};

struct Counters {
  uint32_t rxMsgs = 0, rxPrint = 0, rxInfo = 0, rxIgnored = 0, rxBadJson = 0, rxOversize = 0, rxFragErr = 0,
           rxTopicReject = 0, rxFieldReject = 0, rxNoMem = 0, reconnects = 0, queueDrops = 0;
  uint32_t maxMsgBytes = 0;
};

}  // namespace pm
