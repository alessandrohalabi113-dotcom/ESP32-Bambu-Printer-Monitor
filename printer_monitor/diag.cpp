#include "diag.h"
#include <ArduinoJson.h>
#include <WiFi.h>
#include "esp_heap_caps.h"
#include "bambu_ca.h"
#include "board_config.h"
#include "board_hal.h"
#include "board_touch.h"
#include "conn_classify.h"
#include "discovery.h"
#include "net_manager.h"
#include "pm_config.h"
#include "pm_format.h"
#include "printer_client.h"
#include "printer_hub.h"
#include "settings_store.h"
#include "tls_trust.h"

namespace pm {

static const char *tlsModeName(TlsMode m) {
  switch (m) { case TlsMode::CaChain: return "Bambu CA chain + serial-number check"; case TlsMode::Pin: return "pinned certificate fingerprint";
               default: return "NOT VERIFIED (diagnostic opt-in)"; }
}

void diagBoot() {
  const MonitorCfg &c = cfg();
  char b[40];
  Serial.println();
  Serial.println("==============================================");
  Serial.printf(" %s %s%s%s\n %s\n", FW_NAME, FW_VERSION, c.demo ? "  [DEMO BUILD]" : "", c.diag ? "  [DIAGNOSTIC BUILD]" : "", FW_BOARD);
  Serial.printf(" built %s %s   Arduino-ESP32 / ESP-IDF %s\n", __DATE__, __TIME__, ESP.getSdkVersion());
  Serial.println("==============================================");
  Serial.printf("[CFG] monitor_config.h %s\n", c.haveUserFile ? "found" : "NOT FOUND (copy monitor_config.example.h -> monitor_config.h)");
  maskSsid(c.ssid, b, sizeof b);
  Serial.printf("[CFG] Wi-Fi: ssid %s, %s\n", b, c.wifiValid ? "settings plausible" : "settings missing/invalid");
  for (int i = 0; i < SLOTS; i++) {
    const PrinterCfg &p = c.pr[i];
    char ip[24], sn[24];
    maskIp(p.host, ip, sizeof ip); maskSerial(p.serial, sn, sizeof sn);
    Serial.printf("[CFG] %-4s model %s host %s serial %s: %s%s%s%s\n", p.name, modelName(p.model), ip, sn,
                  p.valid ? "ok" : "INVALID - ", p.valid ? "" : p.problem, p.warning[0] ? " | warning: " : "", p.warning);
    if (p.valid) Serial.printf("[CFG] %-4s TLS: %s\n", p.name, tlsModeName(p.tls));
  }
  Serial.printf("[CFG] certificate dates checked by this mbedTLS build: %s\n", tlsChecksDates() ? "yes" : "NO (build without MBEDTLS_HAVE_TIME_DATE)");
  if (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0)
    Serial.printf("[MEM] PSRAM enabled: %u KB (large buffers and TLS sessions live there)\n", (unsigned)(heap_caps_get_total_size(MALLOC_CAP_SPIRAM) / 1024));
  else
    Serial.println("[MEM] PSRAM is NOT enabled. Two TLS sessions do not fit in internal RAM: set Tools > PSRAM > OPI PSRAM in Arduino IDE and upload again.");
  if (c.insecureTls) Serial.println("[CFG] *** TLS identity checking is DISABLED (PM_TLS_INSECURE_DIAGNOSTIC) - diagnostics only ***");
  Serial.println("[CFG] serial console: h = help");
}

static void memLine() {
  Serial.printf("[MEM] internal free %u (min %u, largest block %u) | PSRAM %s total %u free %u\n",
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                heap_caps_get_total_size(MALLOC_CAP_SPIRAM) ? "present" : "not enabled",
                (unsigned)heap_caps_get_total_size(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

void diagReport() {
  const MonitorCfg &c = cfg();
  char b[64];
  Serial.println("---- PRINTER MONITOR DIAGNOSTIC REPORT (sanitized: no passwords, access codes, serials, IPs) ----");
  Serial.printf("fw %s, built %s %s, SDK %s, uptime %lu s\n", FW_VERSION, __DATE__, __TIME__, ESP.getSdkVersion(), (unsigned long)(nowMs() / 1000));
  memLine();
  maskSsid(c.ssid, b, sizeof b);
  Serial.printf("Wi-Fi: %s, ssid %s, rssi %d dBm, status '%s'\n", netWifiUp() ? "UP" : "down", b, netRssi(), netStatusText());
  char myIp[20], myMask[20], myGw[20], mi[24], mg[24];
  const bool haveAddr = netAddrInfo(myIp, sizeof myIp, myMask, sizeof myMask, myGw, sizeof myGw);
  if (haveAddr) {
    maskIp(myIp, mi, sizeof mi); maskIp(myGw, mg, sizeof mg);
    Serial.printf("monitor address %s, netmask %s, gateway %s\n", mi, myMask, mg);
  }
  const WallClock wall = netWall();
  if (wall.valid) {
    char hm[8], off[12];
    fmtClockHM(wall.epochUtc, hm, sizeof hm); fmtUtcOffset(utcOffsetAt(wall.epochUtc), off, sizeof off);
    Serial.printf("clock: synchronised by SNTP, local time %s (%s)\n", hm, off);
  } else Serial.println("clock: NOT synchronised (finish-time display off)");
  TouchStats ts = touchStats();
  Serial.printf("touch: present=%d addr=0x%02X calibrated=%d reads=%lu fail=%lu bad=%lu restarts=%lu\n", ts.present, ts.addr, ts.calibrated,
                (unsigned long)ts.reads, (unsigned long)ts.i2cFail, (unsigned long)ts.badSum, (unsigned long)ts.restarts);
  Serial.printf("TLS: CA bundle %d/%d certificates, dates checked: %s\n", tlsCaCount(), kBambuCaCount, tlsChecksDates() ? "yes" : "no");
  {
    const DiscoveryInfo d0 = discoveryInfo(SLOT_P2S);
    Serial.printf("announcements: listener %s | UDP messages %lu, Bambu announcements %lu, from printers not configured here %lu\n",
                  d0.listening ? "running" : "NOT running", (unsigned long)d0.packets, (unsigned long)d0.bambu, (unsigned long)d0.others);
  }
  for (int i = 0; i < SLOTS; i++) {
    const PrinterCfg &p = c.pr[i];
    PrinterView v; hubView((Slot)i, v);
    char ip[24], sn[24], st[100], fp[48], age[16], cn[28], host[64];
    discoveryHostFor((Slot)i, host, sizeof host);
    maskIp(host, ip, sizeof ip); maskSerial(p.serial, sn, sizeof sn);
    clientStatusText((Slot)i, st, sizeof st);
    fmtAge(v.dataAgeMs, age, sizeof age);
    Serial.printf("\n[%s] model %s host %s serial %s cfg %s%s%s%s\n", p.name, modelName(p.model), ip, sn, p.valid ? "ok" : "INVALID: ", p.valid ? "" : p.problem,
                  p.warning[0] ? " | warning: " : "", p.warning);
    if (haveAddr) {
      const int sn2 = sameSubnet(host, myIp, myMask);
      Serial.printf("  network: the printer's address is %s\n", sn2 == 1 ? "in the monitor's Wi-Fi network" : sn2 == 0 ? "NOT in the monitor's Wi-Fi network (wrong IP, or the printer is on another network)" : "a host name (cannot compare)");
    }
    const DiscoveryInfo di = discoveryInfo((Slot)i);
    if (di.heard)
      Serial.printf("  presence: ON - announces itself on the network (last %lu s ago, model code %s, mode %s)%s\n", (unsigned long)((nowMs() - di.lastMs) / 1000),
                    di.model[0] ? di.model : "?", di.connect[0] ? di.connect : "?",
                    di.movedFromConfig ? "\n  address: CHANGED - differs from monitor_config.h; the announced address is used (set a DHCP reservation)" : "");
    else if (di.listening)
      Serial.printf("  presence: no announcement from this printer since the listener started%s\n", v.link == Link::PoweredOff ? " -> shown as TURNED OFF" : "");
    Serial.printf("  link: %s (%s)  phase: %s  data age: %s%s\n", linkChip(v.link), linkExplain(v.link), phaseLabel(v.phase), v.hasData ? age : "no data yet", v.dim ? " [shown dimmed]" : "");
    Serial.printf("  client: %s | failed attempts in a row %lu\n", st, (unsigned long)v.attempt);
    if (v.fail != FailKind::None) Serial.printf("  last failure: %s (detail %ld)\n  advice: %s\n", failKindName(v.fail), (long)v.failDetail, failKindAdvice(v.fail));
    TlsDiag td = tlsDiag((Slot)i);
    if (td.verifyRan) {
      tlsFingerprintText(td, false, fp, sizeof fp);
      maskSerial(td.leafCn, cn, sizeof cn);
      char fl[96]; tlsFlagsText(td.rawFlags, fl, sizeof fl);
      char fl2[96]; tlsFlagsText(td.flags, fl2, sizeof fl2);
      Serial.printf("  TLS: presented chain length %d, certificate name %s (%s serial), issuer '%s', fingerprint %s\n", td.chainLen, cn,
                    td.cnMatched ? "matches" : "DOES NOT match the configured", td.issuerCn, fp);
      Serial.printf("  TLS: library verdict: %s | after policy: %s\n", fl, fl2);
    } else {
      Serial.println("  TLS: handshake has not reached certificate verification");
    }
    Serial.printf("  messages: total %lu, status %lu, info/event %lu, ignored %lu | rejected: bad JSON %lu, no memory %lu, oversize %lu, fragment %lu, other-topic %lu, field %lu\n",
                  (unsigned long)v.ctr.rxMsgs, (unsigned long)v.ctr.rxPrint, (unsigned long)v.ctr.rxInfo, (unsigned long)v.ctr.rxIgnored,
                  (unsigned long)v.ctr.rxBadJson, (unsigned long)v.ctr.rxNoMem, (unsigned long)v.ctr.rxOversize, (unsigned long)v.ctr.rxFragErr,
                  (unsigned long)v.ctr.rxTopicReject, (unsigned long)v.ctr.rxFieldReject);
    Serial.printf("  largest message %lu B | re-assembly buffer %lu B (%s) | reconnects %lu | MQTT task stack free after first parse %lu B\n",
                  (unsigned long)v.ctr.maxMsgBytes, (unsigned long)clientRxBufferBytes((Slot)i), clientRxInPsram((Slot)i) ? "PSRAM" : "internal RAM",
                  (unsigned long)v.ctr.reconnects, (unsigned long)hubTaskStackFree((Slot)i));
    if (v.fw[0]) Serial.printf("  printer firmware: %s\n", v.fw);
  }
  Serial.println("\n---- END OF REPORT ----");
}

// ---- key-tree capture -----------------------------------------------------------------------------------------------------
static bool valueAllowed(const char *key) {
  static const char *ok[] = {"gcode_state", "command", "print_type", "result", "reason", "stage", "tray_type", "nozzle_diameter", "wifi_signal_unit"};
  for (const char *k : ok) if (!strcmp(k, key)) return true;
  return false;
}
static bool numberDenied(const char *key) {
  static const char *no[] = {"ip", "ip_addr", "dev_id", "sn", "mac", "ssid", "uid", "user_id", "identify_id", "access_code", "bssid"};
  for (const char *k : no) if (!strcmp(k, key)) return true;
  return false;
}

static void walk(JsonVariantConst v, const char *key, int depth, int &lines) {
  if (depth > 8 || lines > 400) return;
  char pad[24]; int n = depth * 2 < 22 ? depth * 2 : 22; memset(pad, ' ', n); pad[n] = 0;
  if (v.is<JsonObjectConst>()) {
    JsonObjectConst o = v.as<JsonObjectConst>();
    Serial.printf("%s%s: object{%u}\n", pad, key, (unsigned)o.size()); lines++;
    for (JsonPairConst kv : o) { walk(kv.value(), kv.key().c_str(), depth + 1, lines); if ((lines & 7) == 0) delay(3); }
  } else if (v.is<JsonArrayConst>()) {
    JsonArrayConst a = v.as<JsonArrayConst>();
    Serial.printf("%s%s: array[%u]\n", pad, key, (unsigned)a.size()); lines++;
    if (a.size()) walk(a[0], "[0]", depth + 1, lines);                     // first element shows the layout of all of them
  } else if (v.is<const char *>()) {
    const char *s = v.as<const char *>();
    if (valueAllowed(key)) Serial.printf("%s%s: string \"%s\"\n", pad, key, s); else Serial.printf("%s%s: string(len %u)\n", pad, key, (unsigned)strlen(s));
    lines++;
  } else if (v.is<bool>()) { Serial.printf("%s%s: bool %s\n", pad, key, v.as<bool>() ? "true" : "false"); lines++; }
  else if (v.is<double>()) {
    if (numberDenied(key)) Serial.printf("%s%s: number(masked)\n", pad, key); else Serial.printf("%s%s: number %g\n", pad, key, v.as<double>());
    lines++;
  } else if (v.isNull()) { Serial.printf("%s%s: null\n", pad, key); lines++; }
}

void diagCapture(Slot s, const char *json, size_t len) {
  Serial.printf("---- KEY TREE of one message from %s (%u bytes; values hidden except numbers and a few enum names) ----\n", cfg().pr[s].name, (unsigned)len);
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, json, len, DeserializationOption::NestingLimit(20));
  if (err) { Serial.printf("capture failed: %s (try again, or memory is short)\n", err.c_str()); return; }
  int lines = 0;
  walk(doc.as<JsonVariantConst>(), "(root)", 0, lines);
  Serial.println("---- END KEY TREE ----");
}

// ---- console ----------------------------------------------------------------------------------------------------------
void diagTick() {
  while (Serial.available() > 0) {
    int ch = Serial.read();
    switch (ch) {
      case 'd': diagReport(); break;
      case 'm': memLine(); break;
      case 'k':
        Serial.println("[DIAG] the next complete message of each printer will be printed as a key tree");
        clientRequestCapture(SLOT_P2S); clientRequestCapture(SLOT_A1);
        break;
      case 'p': {
        Serial.println("[DIAG] certificate fingerprints seen at the last handshake (for PM_xxx_TLS_PIN_SHA256 - keep private):");
        for (int i = 0; i < SLOTS; i++) {
          TlsDiag td = tlsDiag((Slot)i); char f[110]; tlsFingerprintText(td, true, f, sizeof f);
          Serial.printf("  %s: %s\n", cfg().pr[i].name, f);
        }
        break;
      }
      case 'c': Serial.println("[DIAG] colour test: red, green, blue, white, black"); lcdTestPattern(1500); break;
      case 'C': Serial.println("[DIAG] clearing OUR stored touch calibration and restarting"); storeClearCal(); delay(100); ESP.restart(); break;
      case 'r': Serial.println("[DIAG] restarting"); delay(100); ESP.restart(); break;
      case 'h': case '?':
        Serial.println("[DIAG] console: d = sanitized report | k = print a message key tree | m = memory | p = show certificate fingerprints");
        Serial.println("[DIAG]          c = colour test | C = clear touch calibration + restart | r = restart");
        break;
      default: break;
    }
  }
}

void diagPeriodic(uint32_t everyMs) {
  static uint32_t last = 0;
  uint32_t now = nowMs();
  if ((uint32_t)(now - last) < everyMs) return;
  last = now;
  for (int i = 0; i < SLOTS; i++) {
    PrinterView v; hubView((Slot)i, v);
    char st[100], age[16]; clientStatusText((Slot)i, st, sizeof st); fmtAge(v.dataAgeMs, age, sizeof age);
    Serial.printf("[%-4s] %s | %s | age %s | msgs %lu | %s\n", cfg().pr[i].name, linkChip(v.link), phaseLabel(v.phase), v.hasData ? age : "-",
                  (unsigned long)v.ctr.rxMsgs, st);
  }
}

}  // namespace pm
