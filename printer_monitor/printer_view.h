// printer_view - everything the UI needs to draw one printer page, derived from a PrinterState snapshot.
// Pure C++ (host-tested). The UI never reads PrinterState directly and never formats telemetry itself, so
// layout code cannot mix data of two printers or invent states.
#pragma once
#include "printer_state.h"
#include "pm_format.h"

namespace pm {

// What the printer is doing (from the last report). Distinct from Link, which is how trustworthy that report is.
enum class Phase : uint8_t { Waiting = 0, Idle, Preparing, Heating, Printing, Paused, Finished, Cancelled, Failed, Attention, Unknown };

// Health of the data path to this printer.
enum class Link : uint8_t {
  Waiting = 0,      // nothing received yet
  Connecting, Reconnecting, WifiDown, ClockWait, ClockNotSynced,
  Unreachable, PortClosed, TlsError, AuthError, BrokerRefused,
  Syncing,          // transport up, waiting for a current snapshot
  NoData,           // transport up, nothing readable arrived
  Live, Stale,
  Offline,          // explicitly reported by the printer / broker
  BadConfig, LowMemory, Unsupported,
  PoweredOff        // cannot be reached AND it stopped announcing itself on the network: switched off (or off the Wi-Fi)
};

struct TempView {
  bool known = false;
  bool old = false;                              // heaters should be moving but this value has not been re-reported
  float cur = 0;
  bool tgtKnown = false;
  float tgt = 0;
};

struct TrayView {
  bool exists = false;
  char type[10] = {0};
  bool hasColor = false;
  uint32_t rgb = 0;
  int8_t remain = -1;                            // percent, -1 unknown (not an exact filament weight)
  bool active = false;
  uint8_t unit = 0, idx = 0;
};

struct PrinterView {
  Slot slot = SLOT_P2S;
  Model model = Model::Unknown;
  char name[16] = {0};

  // ---- data path ----
  Link link = Link::Waiting;
  FailKind fail = FailKind::None;
  bool hasData = false;                          // telemetry to show (false while PoweredOff: an off printer shows no old job)
  bool hadData = false;                          // telemetry arrived at some point (Details: "last report ... ago")
  bool heardRecently = false;                    // the printer announced itself on the network recently: it is switched on
  uint32_t silentMs = 0;                         // time since its last announcement (0 if the listener is not running)
  bool dim = false;                              // values are not current: draw them muted
  uint32_t dataAgeMs = 0;
  uint32_t attempt = 0;
  int32_t failDetail = 0;
  uint32_t tlsFlags = 0;

  // ---- what the printer is doing ----
  Phase phase = Phase::Waiting;
  char subText[32] = {0};                        // e.g. "Heating nozzle", "Filament ran out"
  bool stateOther = false;                       // gcode_state not recognised
  char stateRaw[16] = {0};

  // ---- progress / time ----
  bool percentKnown = false; uint8_t percent = 0;
  bool remainKnown = false; uint32_t remainMin = 0;
  bool estimating = false;                       // active job but the printer has not given a remaining time yet
  bool etaKnown = false; char etaText[20] = {0};
  bool jobKnown = false; char job[96] = {0};
  char title[24] = {0};                          // short title for the main screen (job_title.h); the full name is in Details
  bool fileKnown = false; char file[64] = {0};

  // ---- temperatures ----
  TempView nozzle, bed, chamber;
  bool chamberSupported = false;

  // ---- details ----
  bool layerKnown = false; uint32_t layer = 0, totalLayers = 0;
  bool stageKnown = false; int16_t stage = -1;
  bool speedKnown = false; uint8_t speedLvl = 0;
  bool wifiKnown = false; int16_t wifiDbm = 0;
  bool errorKnown = false; uint32_t printError = 0;
  uint8_t hmsCount = 0; HmsItem hms[HMS_MAX];
  char fw[24] = {0};

  // AMS / AMS Lite (only what the printer actually reported)
  bool amsKnown = false;
  uint8_t unitCount = 0;
  bool unitPresent[AMS_UNITS] = {false};
  uint8_t unitHumIdx[AMS_UNITS] = {0};           // 1..5 category (not a percentage)
  int8_t unitHumPct[AMS_UNITS] = {-1, -1, -1, -1};
  int16_t trayNow = 255;
  TrayView trays[AMS_UNITS * AMS_TRAYS];
  uint8_t trayCount = 0;
  TrayView ext; bool extPresent = false;

  Counters ctr;
  uint32_t jobSerial = 0;
};

// Capability map: what a model can have. Runtime availability (known fields) decides what is actually drawn.
struct Caps { bool chamberSensor; bool amsLite; bool ams; };
Caps capsFor(Model m);

Link deriveLink(const PrinterState &st, uint32_t nowMs);
Phase derivePhase(const PrinterState &st, char *subText, size_t n);

void makeView(const PrinterState &st, uint32_t nowMs, const WallClock &wall, PrinterView &out);

const char *phaseLabel(Phase p);        // "Printing", "Ready", ...
const char *linkChip(Link l);           // short chip text: "Live", "Stale", "Unreachable"
const char *linkExplain(Link l);        // one or two short sentences for the main area
const char *speedName(uint8_t lvl);     // "Silent" / "Standard" / "Sport" / "Ludicrous"

}  // namespace pm
