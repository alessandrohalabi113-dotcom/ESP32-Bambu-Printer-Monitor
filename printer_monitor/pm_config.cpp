#include "pm_config.h"
#include "pm_format.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "pm_build.h"

namespace pm {

static void copyTo(char *dst, size_t n, const char *src) { snprintf(dst, n, "%s", src ? src : ""); }

bool validHost(const char *h, char *why, size_t n) {
  size_t L = h ? strlen(h) : 0;
  if (!L) { snprintf(why, n, "host: empty (printer IP address)"); return false; }
  if (L > 63) { snprintf(why, n, "host: too long"); return false; }
  for (size_t i = 0; i < L; i++) {
    char c = h[i];
    if (!(isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_')) { snprintf(why, n, "host: unexpected character"); return false; }
  }
  if (!strcmp(h, "0.0.0.0")) { snprintf(why, n, "host: 0.0.0.0 is not an address"); return false; }
  return true;
}

bool validSerial(const char *s, char *why, size_t n) {
  size_t L = s ? strlen(s) : 0;
  if (!L) { snprintf(why, n, "serial: empty"); return false; }
  if (L != 15) { snprintf(why, n, "serial: must be 15 letters/digits"); return false; }
  for (size_t i = 0; i < L; i++) if (!isalnum((unsigned char)s[i])) { snprintf(why, n, "serial: letters/digits only"); return false; }
  return true;
}

bool validCode(const char *c, char *why, size_t n) {
  size_t L = c ? strlen(c) : 0;
  if (!L) { snprintf(why, n, "access code: empty"); return false; }
  if (L < 4 || L > 16) { snprintf(why, n, "access code: unexpected length"); return false; }
  for (size_t i = 0; i < L; i++) if (c[i] <= ' ' || c[i] > '~' || c[i] == '"' || c[i] == '\\') { snprintf(why, n, "access code: unusual character"); return false; }
  return true;
}

bool parseSha256Hex(const char *hex, uint8_t out[32]) {
  if (!hex) return false;
  int nib = 0; uint8_t cur = 0;
  for (const char *p = hex; *p; p++) {
    char c = *p;
    if (c == ':' || c == ' ') continue;
    int v;
    if (c >= '0' && c <= '9') v = c - '0'; else if (c >= 'a' && c <= 'f') v = c - 'a' + 10; else if (c >= 'A' && c <= 'F') v = c - 'A' + 10; else return false;
    if (nib >= 64) return false;
    if ((nib & 1) == 0) cur = (uint8_t)(v << 4); else out[nib / 2] = (uint8_t)(cur | v);
    nib++;
  }
  return nib == 64;
}

void fillPrinter(PrinterCfg &p, Slot slot, Model model, const char *name, const char *host, const char *serial,
                 const char *code, const char *pinHex, bool insecure) {
  p = PrinterCfg();
  p.slot = slot; p.model = model;
  copyTo(p.name, sizeof p.name, (name && *name) ? name : modelName(model));
  copyTo(p.host, sizeof p.host, host);
  copyTo(p.serial, sizeof p.serial, serial);
  for (char *c = p.serial; *c; c++) *c = (char)toupper((unsigned char)*c);
  copyTo(p.code, sizeof p.code, code);
  p.tls = insecure ? TlsMode::InsecureDiag : TlsMode::CaChain;
  if (pinHex && *pinHex) {
    if (parseSha256Hex(pinHex, p.pin)) { p.hasPin = true; if (!insecure) p.tls = TlsMode::Pin; }
    else { snprintf(p.problem, sizeof p.problem, "TLS pin: need 64 hex digits"); return; }
  }
  if (!validHost(p.host, p.problem, sizeof p.problem)) return;
  if (!validSerial(p.serial, p.problem, sizeof p.problem)) return;
  if (!validCode(p.code, p.problem, sizeof p.problem)) return;
  p.valid = true;
  const char *pre = serialPrefixForModel(model);
  if (pre && strncmp(p.serial, pre, strlen(pre)) != 0)
    snprintf(p.warning, sizeof p.warning, "serial prefix is not the usual %s for a %s", pre, modelName(model));
}

void crossCheck(MonitorCfg &c) {
  PrinterCfg &a = c.pr[0], &b = c.pr[1];
  if (a.valid && b.valid) {
    if (!strcmp(a.serial, b.serial)) { b.valid = false; snprintf(b.problem, sizeof b.problem, "serial: same as the other printer"); }
    else if (!strcmp(a.host, b.host)) { b.valid = false; snprintf(b.problem, sizeof b.problem, "host: same as the other printer"); }
  }
}

const MonitorCfg &cfg() {
  static MonitorCfg c;
  static bool built = false;
  if (built) return c;
  built = true;
  c.haveUserFile = PM_USER_FILE != 0;
  copyTo(c.ssid, sizeof c.ssid, PM_WIFI_SSID);
  copyTo(c.pass, sizeof c.pass, PM_WIFI_PASSWORD);
  c.wifiValid = c.ssid[0] != 0 && strlen(c.ssid) <= 32 && strlen(c.pass) <= 63 && (strlen(c.pass) == 0 || strlen(c.pass) >= 8);
  c.demo = PM_DEMO != 0; c.diag = PM_DIAG != 0;
  c.allowUnsyncedClock = PM_TLS_ALLOW_UNSYNCED_CLOCK != 0;
  c.insecureTls = PM_TLS_INSECURE_DIAGNOSTIC != 0;
  c.cnViaHostname = PM_TLS_CN_VIA_HOSTNAME != 0;
  fillPrinter(c.pr[0], SLOT_P2S, Model::P2S, PM_P2S_NAME, PM_P2S_HOST, PM_P2S_SERIAL, PM_P2S_ACCESS_CODE, PM_P2S_TLS_PIN_SHA256, c.insecureTls);
  fillPrinter(c.pr[1], SLOT_A1, Model::A1, PM_A1_NAME, PM_A1_HOST, PM_A1_SERIAL, PM_A1_ACCESS_CODE, PM_A1_TLS_PIN_SHA256, c.insecureTls);
  crossCheck(c);
  return c;
}

}  // namespace pm
