#include "telemetry_parser.h"
#include <ArduinoJson.h>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace pm {

static JsonDocument g_filter;
static bool g_filterReady = false;

void parserInit() {
  if (g_filterReady) return;
  JsonDocument &f = g_filter;
  JsonObject p = f["print"].to<JsonObject>();
  const char *scalars[] = {"command", "msg", "gcode_state", "stg_cur", "mc_percent", "mc_remaining_time", "layer_num",
                           "total_layer_num", "nozzle_temper", "nozzle_target_temper", "bed_temper", "bed_target_temper",
                           "chamber_temper", "spd_lvl", "wifi_signal", "subtask_name", "gcode_file", "task_id",
                           "subtask_id", "project_id", "print_error", "gcode_file_prepare_percent"};
  for (const char *k : scalars) p[k] = true;
  p["hms"][0]["attr"] = true;
  p["hms"][0]["code"] = true;
  p["device"]["extruder"]["info"][0]["id"] = true;
  p["device"]["extruder"]["info"][0]["temp"] = true;
  p["device"]["bed"]["info"]["temp"] = true;
  p["device"]["ctc"]["info"]["temp"] = true;
  JsonObject a = p["ams"].to<JsonObject>();
  a["tray_now"] = true;
  a["ams_exist_bits"] = true;
  JsonObject u = a["ams"][0].to<JsonObject>();
  u["id"] = true; u["humidity"] = true; u["humidity_raw"] = true; u["temp"] = true;
  JsonObject t = u["tray"][0].to<JsonObject>();
  t["id"] = true; t["tray_type"] = true; t["tray_color"] = true; t["remain"] = true;
  JsonObject v = p["vt_tray"].to<JsonObject>();
  v["id"] = true; v["tray_type"] = true; v["tray_color"] = true; v["remain"] = true;
  f["info"]["command"] = true;
  f["info"]["module"][0]["name"] = true;
  f["info"]["module"][0]["sw_ver"] = true;
  f["info"]["module"][0]["product_name"] = true;
  f["event"]["event"] = true;
  g_filterReady = true;
}

const char *parseResultName(ParseResult r) {
  switch (r) { case ParseResult::Ok: return "ok"; case ParseResult::BadJson: return "bad json";
               case ParseResult::NoMemory: return "no memory"; case ParseResult::NotAnObject: return "not an object"; }
  return "?";
}

// ---- scalar helpers ----------------------------------------------------------------------------
// Numbers may be integers, floats, or (only where Bambu really sends them that way) numeric strings.
static bool toNum(JsonVariantConst v, double &out, bool allowString) {
  if (v.isNull()) return false;
  if (v.is<const char *>()) {
    if (!allowString) return false;
    const char *s = v.as<const char *>();
    if (!s || !*s) return false;
    char *end = nullptr;
    double d = strtod(s, &end);
    if (end == s) return false;
    while (*end == ' ') end++;
    if (*end != 0) return false;                       // trailing junk: not a plain number
    out = d;
    return isfinite(d);
  }
  if (v.is<double>()) { out = v.as<double>(); return isfinite(out); }
  return false;
}

static bool toIntRange(JsonVariantConst v, long long lo, long long hi, long long &out, bool allowString = false) {
  double d;
  if (!toNum(v, d, allowString)) return false;
  if (d < (double)lo || d > (double)hi) return false;
  double r = floor(d + 0.5);
  if (fabs(d - r) > 1e-6 && !allowString) {
    // a fractional value for an integer field: accept only if it is clearly a rounded float (x.0)
    return false;
  }
  out = (long long)r;
  return true;
}

static bool toFloatRange(JsonVariantConst v, float lo, float hi, float &out, bool allowString = false) {
  double d;
  if (!toNum(v, d, allowString)) return false;
  if (d < lo || d > hi) return false;
  out = (float)d;
  return true;
}

static bool getStr(JsonVariantConst v, const char *&s) {
  if (!v.is<const char *>()) return false;
  s = v.as<const char *>();
  return s != nullptr;
}

static GState gstateFromText(const char *s) {
  if (!s || !*s) return GState::Unknown;
  char u[16]; size_t i = 0;
  for (; s[i] && i < sizeof u - 1; i++) { char c = s[i]; u[i] = (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }
  u[i] = 0;
  if (s[i]) return GState::Other;                       // longer than any known value
  if (!strcmp(u, "IDLE")) return GState::Idle;
  if (!strcmp(u, "INIT")) return GState::Init;
  if (!strcmp(u, "SLICING")) return GState::Slicing;
  if (!strcmp(u, "PREPARE")) return GState::Prepare;
  if (!strcmp(u, "RUNNING")) return GState::Running;
  if (!strcmp(u, "PAUSE")) return GState::Pause;
  if (!strcmp(u, "FINISH")) return GState::Finish;
  if (!strcmp(u, "FAILED")) return GState::Failed;
  return GState::Other;
}

static bool parseColor(const char *s, uint32_t &rgb) {  // "RRGGBBAA" or "RRGGBB"
  if (!s) return false;
  size_t n = strlen(s);
  if (n != 6 && n != 8) return false;
  for (size_t i = 0; i < n; i++) if (!isxdigit((unsigned char)s[i])) return false;
  char b[7]; memcpy(b, s, 6); b[6] = 0;
  rgb = (uint32_t)strtoul(b, nullptr, 16);
  return true;
}

// ---- tray / AMS ---------------------------------------------------------------------------------
static void parseTray(JsonObjectConst t, TrayDelta &d, Delta &out) {
  const char *s;
  if (!t["tray_type"].isNull()) {
    if (getStr(t["tray_type"], s)) {
      size_t n = strlen(s); if (n >= sizeof d.type) n = sizeof d.type - 1;
      memcpy(d.type, s, n); d.type[n] = 0;
      d.exists = n > 0;
      d.mask |= 1 | 8;
    } else out.rejected++;
  }
  if (!t["tray_color"].isNull()) {
    if (getStr(t["tray_color"], s) && parseColor(s, d.rgb)) d.mask |= 2; else out.rejected++;
  }
  if (!t["remain"].isNull()) {
    long long r;
    if (toIntRange(t["remain"], -1, 100, r, true)) { d.remain = (int8_t)r; d.mask |= 4; } else out.rejected++;
  }
}

static void parseAms(JsonObjectConst ams, Delta &out) {
  out.ams.has = true;
  long long n;
  if (!ams["tray_now"].isNull()) {
    if (toIntRange(ams["tray_now"], 0, 255, n, true)) { out.ams.hasTrayNow = true; out.ams.trayNow = (int16_t)n; }
    else out.rejected++;
  }
  JsonArrayConst units = ams["ams"].as<JsonArrayConst>();
  int seen = 0;
  for (JsonObjectConst u : units) {
    if (++seen > 8) break;
    long long id;
    if (!toIntRange(u["id"], 0, 255, id, true) || id >= AMS_UNITS) continue;      // AMS HT (128+) etc. are not shown in v1
    AmsUnitDelta &ud = out.ams.unit[id];
    ud.present = true; ud.id = (uint8_t)id;
    if (id + 1 > out.ams.nUnits) out.ams.nUnits = (uint8_t)(id + 1);
    long long h;
    if (!u["humidity"].isNull()) { if (toIntRange(u["humidity"], 1, 5, h, true)) { ud.humidityIdx = (uint8_t)h; ud.mask |= 1; } else out.rejected++; }
    if (!u["humidity_raw"].isNull()) { if (toIntRange(u["humidity_raw"], 0, 100, h, true)) { ud.humidityPct = (int8_t)h; ud.mask |= 2; } else out.rejected++; }
    float tf;
    if (!u["temp"].isNull()) { if (toFloatRange(u["temp"], -40, 120, tf, true)) { ud.tempC = (int8_t)lroundf(tf); ud.mask |= 4; } else out.rejected++; }
    int ts = 0;
    for (JsonObjectConst t : u["tray"].as<JsonArrayConst>()) {
      if (++ts > 8) break;
      long long tid;
      if (!toIntRange(t["id"], 0, 255, tid, true) || tid >= AMS_TRAYS) continue;
      parseTray(t, ud.tray[tid], out);
    }
  }
}

// ---- packed temperatures: (target << 16) | current -----------------------------------------------
static bool unpackTemp(JsonVariantConst v, float &cur, float &tgt) {
  double d;
  if (!toNum(v, d, false) || d < 0 || d > 4294967295.0) return false;
  uint32_t u = (uint32_t)d;
  cur = (float)(u & 0xFFFF);
  tgt = (float)((u >> 16) & 0xFFFF);
  return true;
}

ParseResult parseReport(const char *json, size_t len, Delta &out) {
  out = Delta();
  if (!g_filterReady) parserInit();
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, json, len, DeserializationOption::Filter(g_filter),
                                             DeserializationOption::NestingLimit(16));
  if (err == DeserializationError::NoMemory) return ParseResult::NoMemory;
  if (err) return ParseResult::BadJson;
  JsonObjectConst root = doc.as<JsonObjectConst>();
  if (root.isNull()) return ParseResult::NotAnObject;

  JsonObjectConst ev = root["event"];
  if (!ev.isNull()) {
    out.kind = MsgKind::Event;
    const char *e;
    if (getStr(ev["event"], e)) {
      if (!strcmp(e, "client.disconnected")) out.eventOffline = true;
      else if (!strcmp(e, "client.connected")) out.eventOnline = true;
    }
    return ParseResult::Ok;
  }

  JsonObjectConst info = root["info"];
  if (!info.isNull()) {
    out.kind = MsgKind::InfoVersion;
    for (JsonObjectConst m : info["module"].as<JsonArrayConst>()) {
      const char *nm = nullptr, *sw = nullptr, *pn = nullptr;
      getStr(m["name"], nm); getStr(m["sw_ver"], sw); getStr(m["product_name"], pn);
      if (nm && sw && !strcmp(nm, "ota") && *sw) { out.fwVersion.v.set(sw); out.fwVersion.has = true; }
      if (pn && *pn && !out.productName.has) { out.productName.v.set(pn); out.productName.has = true; }
    }
    return ParseResult::Ok;
  }

  JsonObjectConst p = root["print"];
  if (p.isNull()) { out.kind = MsgKind::Other; return ParseResult::Ok; }

  const char *cmd = nullptr;
  getStr(p["command"], cmd);
  bool isPush = !cmd || !strcmp(cmd, "push_status");
  out.kind = isPush ? MsgKind::PrintStatus : MsgKind::PrintOther;

  auto bump = [&](bool ok) { if (ok) out.applied++; else out.rejected++; };
  long long n; float f; const char *s;

  if (!p["gcode_state"].isNull()) {
    if (getStr(p["gcode_state"], s) && *s) { out.gstate.set(gstateFromText(s)); out.gstateRaw.v.set(s); out.gstateRaw.has = true; out.applied++; }
    else if (!getStr(p["gcode_state"], s)) out.rejected++;
  }
  if (!p["stg_cur"].isNull()) { bool ok = toIntRange(p["stg_cur"], -1, 255, n, true); if (ok) out.stage.set((int16_t)n); bump(ok); }
  if (!p["mc_percent"].isNull()) { bool ok = toIntRange(p["mc_percent"], 0, 100, n); if (ok) out.percent.set((uint8_t)n); bump(ok); }
  if (!p["mc_remaining_time"].isNull()) { bool ok = toIntRange(p["mc_remaining_time"], 0, 86400, n); if (ok) out.remainMin.set((uint32_t)n); bump(ok); }  // minutes
  if (!p["layer_num"].isNull()) { bool ok = toIntRange(p["layer_num"], 0, 200000, n); if (ok) out.layer.set((uint32_t)n); bump(ok); }
  if (!p["total_layer_num"].isNull()) { bool ok = toIntRange(p["total_layer_num"], 0, 200000, n); if (ok) out.totalLayers.set((uint32_t)n); bump(ok); }
  if (!p["nozzle_temper"].isNull()) { bool ok = toFloatRange(p["nozzle_temper"], -50, 500, f); if (ok) out.nozzle.set(f); bump(ok); }
  if (!p["nozzle_target_temper"].isNull()) { bool ok = toFloatRange(p["nozzle_target_temper"], 0, 500, f); if (ok) out.nozzleTgt.set(f); bump(ok); }
  if (!p["bed_temper"].isNull()) { bool ok = toFloatRange(p["bed_temper"], -50, 300, f); if (ok) out.bed.set(f); bump(ok); }
  if (!p["bed_target_temper"].isNull()) { bool ok = toFloatRange(p["bed_target_temper"], 0, 300, f); if (ok) out.bedTgt.set(f); bump(ok); }
  if (!p["chamber_temper"].isNull()) { bool ok = toFloatRange(p["chamber_temper"], -50, 200, f); if (ok) out.chamber.set(f); bump(ok); }
  if (!p["spd_lvl"].isNull()) { bool ok = toIntRange(p["spd_lvl"], 1, 4, n, true); if (ok) out.speedLvl.set((uint8_t)n); bump(ok); }
  if (!p["gcode_file_prepare_percent"].isNull()) { bool ok = toIntRange(p["gcode_file_prepare_percent"], 0, 100, n, true); if (ok) out.prepPercent.set((uint8_t)n); bump(ok); }
  if (!p["print_error"].isNull()) { bool ok = toIntRange(p["print_error"], 0, 4294967295LL, n); if (ok) out.printError.set((uint32_t)n); bump(ok); }

  if (!p["wifi_signal"].isNull()) {            // "-53dBm"
    bool ok = false;
    if (getStr(p["wifi_signal"], s)) {
      char *end = nullptr; long v = strtol(s, &end, 10);
      if (end != s && v >= -127 && v <= 0 && (*end == 0 || !strcmp(end, "dBm"))) { out.wifiDbm.set((int16_t)v); ok = true; }
    } else if (toIntRange(p["wifi_signal"], -127, 0, n)) { out.wifiDbm.set((int16_t)n); ok = true; }
    bump(ok);
  }

  struct { const char *key; Opt<Str<24>> *dst; } ids[] = {{"task_id", &out.taskId}, {"subtask_id", &out.subtaskId}, {"project_id", &out.projectId}};
  for (auto &e : ids) {
    if (p[e.key].isNull()) continue;
    if (getStr(p[e.key], s)) { e.dst->v.set(s); e.dst->has = true; out.applied++; } else out.rejected++;
  }
  if (!p["subtask_name"].isNull()) { if (getStr(p["subtask_name"], s)) { out.subtaskName.v.set(s); out.subtaskName.has = true; out.applied++; } else out.rejected++; }
  if (!p["gcode_file"].isNull()) { if (getStr(p["gcode_file"], s)) { out.gcodeFile.v.set(s); out.gcodeFile.has = true; out.applied++; } else out.rejected++; }

  if (p["hms"].is<JsonArrayConst>()) {
    out.hasHms = true;
    size_t total = 0;                                    // valid entries (the array can be long; only HMS_MAX are kept)
    for (JsonObjectConst h : p["hms"].as<JsonArrayConst>()) {
      long long a, c;
      if (toIntRange(h["attr"], 0, 4294967295LL, a) && toIntRange(h["code"], 0, 4294967295LL, c)) {
        if (total < HMS_MAX) { out.hms[total].attr = (uint32_t)a; out.hms[total].code = (uint32_t)c; }
        total++;
      } else out.rejected++;
    }
    out.hmsCount = (uint8_t)(total > 255 ? 255 : total);
    out.applied++;
  }

  // Newer firmware: packed temperatures in print.device.*  (preferred over the flat, rounded fields)
  JsonObjectConst dev = p["device"];
  if (!dev.isNull()) {
    float cur, tgt;
    for (JsonObjectConst e : dev["extruder"]["info"].as<JsonArrayConst>()) {
      long long id;
      if (toIntRange(e["id"], 0, 15, id, true) && id == 0 && unpackTemp(e["temp"], cur, tgt)) {
        if (cur <= 500) out.nozzle.set(cur);
        if (tgt <= 500) out.nozzleTgt.set(tgt);
        out.applied++;
      }
    }
    if (unpackTemp(dev["bed"]["info"]["temp"], cur, tgt)) {
      if (cur <= 300) out.bed.set(cur);
      if (tgt <= 300) out.bedTgt.set(tgt);
      out.applied++;
    }
    if (unpackTemp(dev["ctc"]["info"]["temp"], cur, tgt)) {
      if (cur <= 200) out.chamber.set(cur);
      if (tgt <= 200) out.chamberTgt.set(tgt);
      out.applied++;
    }
  }

  JsonObjectConst ams = p["ams"];
  if (!ams.isNull()) { parseAms(ams, out); out.applied++; }
  JsonObjectConst vt = p["vt_tray"];
  if (!vt.isNull()) { out.ams.hasExt = true; parseTray(vt, out.ams.ext, out); out.applied++; }

  // Snapshot detection: msg==0 on push_status is the reply to pushall; a message that carries a lot of the
  // standard status keys at once (X1-style printers always send everything) is treated the same way.
  long long m;
  bool msg0 = !p["msg"].isNull() && toIntRange(p["msg"], 0, 1000000, m, true) && m == 0;
  out.full = isPush && (msg0 || out.applied >= 24);
  return ParseResult::Ok;
}

}  // namespace pm
