// pm_config - user settings (monitor_config.h) turned into validated, immutable configuration.
// Pure C++ apart from the optional include of monitor_config.h (host-tested with defaults).
#pragma once
#include <stdint.h>
#include "pm_types.h"

namespace pm {

enum class TlsMode : uint8_t { CaChain = 0, Pin, InsecureDiag };

struct PrinterCfg {
  Slot slot = SLOT_P2S;
  Model model = Model::Unknown;
  char name[16] = {0};
  char host[64] = {0};
  char serial[20] = {0};                         // upper-cased
  char code[20] = {0};                           // LAN access code. NEVER printed or logged.
  TlsMode tls = TlsMode::CaChain;
  bool hasPin = false;
  uint8_t pin[32] = {0};
  bool valid = false;
  char problem[56] = {0};                        // why it is invalid ("serial: 15 letters/digits")
  char warning[56] = {0};                        // soft warning (e.g. serial prefix unusual for this model)
};

struct MonitorCfg {
  char ssid[40] = {0};
  char pass[72] = {0};                           // NEVER printed or logged
  bool wifiValid = false;
  PrinterCfg pr[SLOTS];
  bool demo = false, diag = false;
  bool allowUnsyncedClock = false, insecureTls = false, cnViaHostname = false;
  bool haveUserFile = false;                     // monitor_config.h was found at build time
};

// Validation helpers (exposed for the tests).
bool validHost(const char *h, char *why, size_t n);
bool validSerial(const char *s, char *why, size_t n);
bool validCode(const char *c, char *why, size_t n);
bool parseSha256Hex(const char *hex, uint8_t out[32]);       // accepts ':' / ' ' separators; false unless exactly 64 hex digits
void fillPrinter(PrinterCfg &p, Slot slot, Model model, const char *name, const char *host, const char *serial,
                 const char *code, const char *pinHex, bool insecure);
void crossCheck(MonitorCfg &c);                  // both printers must differ

const MonitorCfg &cfg();                         // built from monitor_config.h once, on first use

}  // namespace pm
