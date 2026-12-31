// tls_trust - how this firmware decides to trust a printer's TLS certificate.
//
//   CaChain (default)  the printer's certificate chain must end in one of Bambu Lab's CA certificates that are
//                      embedded in this firmware (bambu_ca.cpp), AND the certificate's common name must equal the
//                      printer's serial number. Validity dates are compared with the (NTP-synchronised) clock only if
//                      the mbedTLS build supports it; the prebuilt Arduino-ESP32 3.3.12 does NOT (see tlsChecksDates()).
//   Pin                you pasted the SHA-256 fingerprint of the printer's own certificate into monitor_config.h;
//                      only that exact certificate is accepted (chain and dates are not looked at).
//   InsecureDiag       DIAGNOSTIC ONLY (explicit opt-in): nothing is verified. The UI says so.
//
// Implemented with a custom `crt_bundle_attach` hook for esp-mqtt that configures mbedTLS directly. The module
// never weakens a mode silently: the chosen mode is part of the diagnostics report.
#pragma once
#include <Arduino.h>
#include "esp_err.h"
#include "pm_config.h"

namespace pm {

struct TlsDiag {
  bool verifyRan = false;
  bool haveLeaf = false;
  uint8_t leafSha256[32] = {0};
  char leafCn[24] = {0};                          // certificate common name as presented (a serial number: masked on output)
  char issuerCn[28] = {0};                        // CN of the certificate that signed the leaf
  uint32_t flags = 0;                             // mbedTLS verification flags after our policy was applied (0 = accepted)
  uint32_t rawFlags = 0;                          // flags before our policy (shows what the library thought)
  int chainLen = 0;
  bool cnMatched = false;
};

// Parse the embedded CA bundle once. Returns false if it did not parse completely (then CaChain mode cannot work).
bool tlsTrustInit();
// Does this build of mbedTLS compare certificate validity dates with the clock? (Prebuilt Arduino-ESP32 3.3.12: NO.)
// If true, the transport waits for NTP before connecting (unless PM_TLS_ALLOW_UNSYNCED_CLOCK).
bool tlsChecksDates();
int tlsCaCount();
// The function to put into esp_mqtt_client_config_t.broker.verification.crt_bundle_attach for this slot.
esp_err_t (*tlsAttachFor(Slot s))(void *);
// Tell the policy whether the wall clock came from a real NTP sync.
void tlsSetClockSynced(bool synced);
TlsDiag tlsDiag(Slot s);                          // thread-safe copy
void tlsDiagReset(Slot s);
// "AA:BB:CC:..." (full, for pasting into monitor_config.h) or short "AABBCCDD...EEFF" (for exported diagnostics).
void tlsFingerprintText(const TlsDiag &d, bool full, char *out, size_t n);

}  // namespace pm
