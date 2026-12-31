#include "settings_store.h"
#include <Preferences.h>

static Preferences s_p;
static bool s_ok = false;
static const char *NS = "prmon";
static const char *OLD_NS = "sttrk";          // Study Tracker namespace: read-only access, never modified

bool storeInit() {
  if (s_ok) return true;
  s_ok = s_p.begin(NS, false);
  Serial.printf("[NVS] namespace '%s' %s\n", NS, s_ok ? "open" : "FAILED to open");
  return s_ok;
}

bool storeLoadCal(TouchCal &out, bool &imported) {
  imported = false;
  if (s_ok && s_p.getBytesLength("cal") == sizeof(TouchCal)) {
    TouchCal c;
    s_p.getBytes("cal", &c, sizeof c);
    if (touchCalPlausible(c)) { out = c; return true; }
    Serial.println("[NVS] stored calibration is implausible - ignored");
  }
  Preferences old;
  if (old.begin(OLD_NS, true)) {              // read-only; fails harmlessly if the namespace does not exist
    TouchCal c;
    bool have = old.getBytesLength("cal") == sizeof(TouchCal);
    if (have) old.getBytes("cal", &c, sizeof c);
    old.end();
    if (have && touchCalPlausible(c)) {
      out = c; imported = true;
      Serial.println("[NVS] using the Study Tracker's touch calibration (read-only import)");
      return true;
    }
  }
  return false;
}

bool storeSaveCal(const TouchCal &c) { return s_ok && s_p.putBytes("cal", &c, sizeof c) == sizeof c; }
bool storeClearCal() { return s_ok && s_p.remove("cal"); }
