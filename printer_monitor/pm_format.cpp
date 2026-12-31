#include "pm_format.h"
#include <stdio.h>
#include <string.h>

namespace pm {

void fmtRemaining(uint32_t m, char *out, size_t n) {
  if (m == 0) { snprintf(out, n, "<1 min"); return; }
  if (m < 60) { snprintf(out, n, "%lu min", (unsigned long)m); return; }
  uint32_t h = m / 60, mm = m % 60;
  if (h < 24) { snprintf(out, n, "%luh %lum", (unsigned long)h, (unsigned long)mm); return; }
  uint32_t d = h / 24; h %= 24;
  snprintf(out, n, "%lud %luh", (unsigned long)d, (unsigned long)h);
}

void fmtAge(uint32_t ms, char *out, size_t n) {
  uint32_t s = ms / 1000;
  if (s < 60) { snprintf(out, n, "%lu s", (unsigned long)s); return; }
  uint32_t m = s / 60;
  if (m < 60) { snprintf(out, n, "%lu min", (unsigned long)m); return; }
  snprintf(out, n, "%luh %02lum", (unsigned long)(m / 60), (unsigned long)(m % 60));
}

// ---- local time ----------------------------------------------------------------------------------
static UtcOffsetFn g_utcOffset = nullptr;
void setUtcOffsetFn(UtcOffsetFn fn) { g_utcOffset = fn; }
int32_t utcOffsetAt(int64_t e) { return g_utcOffset ? g_utcOffset(e) : 0; }

int32_t utcOffsetFromTm(const struct tm &l, const struct tm &u) {
  int32_t days = l.tm_yday - u.tm_yday;                              // the two calendars are at most one day apart
  if (l.tm_year != u.tm_year) days = l.tm_year > u.tm_year ? 1 : -1;
  return ((days * 24 + (l.tm_hour - u.tm_hour)) * 60 + (l.tm_min - u.tm_min)) * 60 + (l.tm_sec - u.tm_sec);
}

void fmtUtcOffset(int32_t off, char *out, size_t n) {
  const int m = (int)((off < 0 ? -off : off) / 60);
  const char sign = off < 0 ? '-' : '+';
  if (m == 0) snprintf(out, n, "UTC");
  else if (m % 60) snprintf(out, n, "UTC%c%d:%02d", sign, m / 60, m % 60);
  else snprintf(out, n, "UTC%c%d", sign, m / 60);
}

static int64_t floorDiv(int64_t a, int64_t b) { int64_t q = a / b; if ((a % b != 0) && ((a < 0) != (b < 0))) q--; return q; }

int64_t localDay(int64_t e) { return floorDiv(e + utcOffsetAt(e), 86400); }
int weekdayLocal(int64_t e) { int64_t d = localDay(e); int w = (int)((d + 4) % 7); return w < 0 ? w + 7 : w; }  // 1970-01-01 was a Thursday

void fmtClockHM(int64_t e, char *out, size_t n) {
  int64_t t = e + utcOffsetAt(e);
  int64_t sod = t - floorDiv(t, 86400) * 86400;
  snprintf(out, n, "%02d:%02d", (int)(sod / 3600), (int)((sod % 3600) / 60));
}

void fmtEta(int64_t eta, int64_t now, char *out, size_t n) {
  static const char *wd[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  char hm[8]; fmtClockHM(eta, hm, sizeof hm);
  int64_t dd = localDay(eta) - localDay(now);
  if (dd <= 0) snprintf(out, n, "%s", hm);
  else if (dd == 1) snprintf(out, n, "Tomorrow %s", hm);
  else snprintf(out, n, "%s %s", wd[weekdayLocal(eta)], hm);
}

// Stage ids and meanings follow ha-bambulab (MIT) pybambu/const.py CURRENT_STAGE_IDS; the wording is ours.
static const char *const kStage[78] = {
  /*0*/ "Printing", "Auto bed leveling", "Heating bed", "Sweeping XY", "Changing filament", "Paused (M400)",
  /*6*/ "Filament ran out", "Heating nozzle", "Calibrating extrusion", "Scanning bed surface", "Checking first layer",
  /*11*/ "Identifying build plate", "Calibrating lidar", "Homing toolhead", "Cleaning nozzle tip", "Checking nozzle temp",
  /*16*/ "Paused by user", "Front cover removed", "Calibrating lidar", "Calibrating flow", "Nozzle temp fault",
  /*21*/ "Bed temp fault", "Unloading filament", "Paused (skipped step)", "Loading filament", "Calibrating motor noise",
  /*26*/ "AMS connection lost", "Heatbreak fan too slow", "Chamber temp fault", "Cooling chamber", "Paused (user G-code)",
  /*31*/ "Motor noise test", "Nozzle covered by filament", "Cutter fault", "First layer problem", "Nozzle clog",
  /*36*/ "Checking accuracy", "Accuracy calibration", "Checking accuracy", "Calibrating nozzle offset", "Bed leveling (hot)",
  /*41*/ "Checking quick release", "Checking door and cover", "Laser calibration", "Checking platform", "Checking camera position",
  /*46*/ "Calibrating camera", "Bed leveling 1", "Bed leveling 2", "Heating chamber", "Cooling heatbed",
  /*51*/ "Printing calibration lines", "Checking material", "Calibrating live view", "Waiting for bed temp", "Checking material position",
  /*56*/ "Calibrating cutter", "Measuring surface", "Thermal preconditioning", "Homing blade holder", "Calibrating camera offset",
  /*61*/ "Calibrating blade holder", "Hotend swap test", "Equalizing chamber temp", "Preparing hotend", "Checking nozzle clumping",
  /*66*/ "Purifying chamber air", "Measuring rotary unit", "Moving above purge chute", "Cooling nozzle", "Centering toolhead",
  /*71*/ "Arc fitting", "Detecting hotend type", "Detecting build plate", "Checking bed for objects", "Checking under bed",
  /*76*/ "Pre-extrusion", "Preparing AMS"           // 77 is the last known id
};

const char *stageText(int s) { return (s >= 0 && s < 78) ? kStage[s] : nullptr; }
bool stageIsIdleLike(int s) { return s == -1 || s == 255; }
bool stageIsPrinting(int s) { return s == 0; }
bool stageIsHeating(int s) {
  switch (s) { case 2: case 7: case 15: case 40: case 49: case 54: case 58: case 63: case 64: return true; default: return false; }
}
bool stageIsAttentionPause(int s) {
  switch (s) { case 6: case 17: case 20: case 21: case 26: case 27: case 28: case 32: case 33: case 34: case 35: return true; default: return false; }
}

void fmtHms(const HmsItem &h, char *out, size_t n) {
  snprintf(out, n, "%04lX_%04lX_%04lX_%04lX", (unsigned long)(h.attr >> 16), (unsigned long)(h.attr & 0xFFFF),
           (unsigned long)(h.code >> 16), (unsigned long)(h.code & 0xFFFF));
}

void maskSerial(const char *s, char *out, size_t n) {
  size_t L = s ? strlen(s) : 0;
  if (L < 8) { snprintf(out, n, "%s", L ? "***" : "(none)"); return; }
  snprintf(out, n, "%.3s...%s", s, s + L - 4);
}

void maskIp(const char *ip, char *out, size_t n) {
  if (!ip || !*ip) { snprintf(out, n, "(none)"); return; }
  unsigned a, b, c, d; char tail;
  if (sscanf(ip, "%u.%u.%u.%u%c", &a, &b, &c, &d, &tail) == 4) { snprintf(out, n, "%u.%u.x.x", a, b); return; }
  snprintf(out, n, "(hostname)");                                     // a hostname may identify the owner: do not print it
}

void maskSsid(const char *ssid, char *out, size_t n) {
  size_t L = ssid ? strlen(ssid) : 0;
  if (!L) { snprintf(out, n, "(none)"); return; }
  size_t k = L < n - 1 ? L : n - 1;
  for (size_t i = 0; i < k; i++) out[i] = i == 0 ? ssid[0] : '*';
  out[k] = 0;
}

void tlsFlagsText(uint32_t f, char *out, size_t n) {
  out[0] = 0;
  auto add = [&](const char *t) { size_t l = strlen(out); snprintf(out + l, n - l, "%s%s", l ? ", " : "", t); };
  if (f & 0x08) add("issuer not trusted");
  if (f & 0x04) add("name mismatch");
  if (f & 0x201) add("expired or not yet valid (clock?)");
  if (f & 0x02) add("revoked");
  if (f & 0x40) add("no certificate");
  if (!out[0] && f) snprintf(out, n, "flags 0x%lX", (unsigned long)f);
  if (!out[0]) snprintf(out, n, "ok");
}

bool parseIp4(const char *s, uint32_t &out) {
  if (!s) return false;
  unsigned a, b, c, d; char tail;
  if (sscanf(s, "%u.%u.%u.%u%c", &a, &b, &c, &d, &tail) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return false;
  out = (a << 24) | (b << 16) | (c << 8) | d;
  return true;
}

int sameSubnet(const char *a, const char *b, const char *mask) {
  uint32_t x, y, m;
  if (!parseIp4(a, x) || !parseIp4(b, y) || !parseIp4(mask, m)) return -1;
  return ((x & m) == (y & m)) ? 1 : 0;
}

const char *serialPrefixForModel(Model m) {
  switch (m) { case Model::P2S: return "22E"; case Model::A1: return "039"; default: return nullptr; }
}

}  // namespace pm
