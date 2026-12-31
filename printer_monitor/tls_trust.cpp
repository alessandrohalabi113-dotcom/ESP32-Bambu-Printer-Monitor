#include "tls_trust.h"
#include "bambu_ca.h"
#include "pm_tunables.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/sha256.h"
#include "mbedtls/platform.h"
#include "esp_heap_caps.h"
#include <atomic>
#include <string.h>
#include <strings.h>

namespace pm {

static mbedtls_x509_crt g_ca;
static bool g_caReady = false;
static int g_caCount = 0;
static std::atomic<bool> g_clockSynced{false};
static portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;

struct SlotCtx {
  Slot slot;
  TlsDiag diag;                                   // written by this slot's MQTT task, read through tlsDiag()
  uint32_t accumFlags = 0, accumRaw = 0;
  int maxDepth = -1;
};
static SlotCtx g_ctx[SLOTS];

// ESP-IDF builds mbedTLS WITHOUT MBEDTLS_HAVE_TIME_DATE by default (Kconfig "Enable certificate expiry check" = off), so the
// "valid from / valid to" dates of certificates are NOT checked by the prebuilt Arduino-ESP32 3.3.12 libraries. We report that
// openly (diagnostics, README) instead of pretending the dates are verified.
#ifdef MBEDTLS_HAVE_TIME_DATE
bool tlsChecksDates() { return true; }
#else
bool tlsChecksDates() { return false; }
#endif

// The prebuilt core allocates ALL mbedTLS memory from internal RAM (CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC). One TLS session needs about
// 34 KB for its two record buffers alone, so with the second printer's session there is not enough internal RAM left and the
// handshake fails with MBEDTLS_ERR_SSL_ALLOC_FAILED (-0x7F00). Big blocks therefore go to PSRAM (same idea as the IDF option
// "external memory"); small ones, and everything when PSRAM is absent, stay internal. free() works for both kinds of block.
static const size_t kTlsPsramMin = 3072;
static void *tlsCalloc(size_t n, size_t sz) {
  if (n && sz && n * sz >= kTlsPsramMin) {
    void *p = heap_caps_calloc(n, sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) return p;
  }
  return heap_caps_calloc(n, sz, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}
static void tlsFree(void *p) { heap_caps_free(p); }

bool tlsTrustInit() {
  if (g_caReady) return g_caCount == kBambuCaCount;
  mbedtls_platform_set_calloc_free(tlsCalloc, tlsFree);
  mbedtls_x509_crt_init(&g_ca);
  int rc = mbedtls_x509_crt_parse(&g_ca, (const unsigned char *)kBambuCaPem, strlen(kBambuCaPem) + 1);
  g_caCount = 0;
  for (const mbedtls_x509_crt *c = &g_ca; c && c->raw.len; c = c->next) g_caCount++;
  g_caReady = true;
  g_ctx[0].slot = SLOT_P2S; g_ctx[1].slot = SLOT_A1;
  Serial.printf("[TLS] CA bundle: %d of %d certificates parsed (mbedtls rc=%d)\n", g_caCount, kBambuCaCount, rc);
  return rc == 0 && g_caCount == kBambuCaCount;
}

int tlsCaCount() { return g_caCount; }
void tlsSetClockSynced(bool s) { g_clockSynced.store(s); }

TlsDiag tlsDiag(Slot s) {
  TlsDiag d;
  portENTER_CRITICAL(&g_mux);
  d = g_ctx[s].diag;
  portEXIT_CRITICAL(&g_mux);
  return d;
}
void tlsDiagReset(Slot s) {
  portENTER_CRITICAL(&g_mux);
  g_ctx[s].diag = TlsDiag();
  g_ctx[s].accumFlags = g_ctx[s].accumRaw = 0; g_ctx[s].maxDepth = -1;
  portEXIT_CRITICAL(&g_mux);
}

static void dnField(const mbedtls_x509_name *dn, const char *key, char *out, size_t n) {   // value of "CN=..." from a DN
  out[0] = 0;
  char buf[160];
  if (mbedtls_x509_dn_gets(buf, sizeof buf, dn) <= 0) return;
  const char *p = strstr(buf, key);
  while (p && p != buf && !(p[-1] == ' ' || p[-1] == ',')) p = strstr(p + 1, key);
  if (!p) return;
  p += strlen(key);
  size_t i = 0;
  while (p[i] && p[i] != ',' && i + 1 < n) { out[i] = p[i]; i++; }
  out[i] = 0;
}

// ---- the policy ----------------------------------------------------------------------------------------------
// mbedTLS calls this once per certificate of the chain (root-most first, the printer's own certificate last, depth 0).
// `*flags` holds what the library found wrong with THAT certificate; clearing a bit accepts it, setting one rejects.
static int verifyCb(void *ctxp, mbedtls_x509_crt *crt, int depth, uint32_t *flags) {
  SlotCtx *x = (SlotCtx *)ctxp;
  const MonitorCfg &c = cfg();
  const PrinterCfg &pc = c.pr[x->slot];
  if (depth > x->maxDepth) x->maxDepth = depth;
  x->accumRaw |= *flags;

  if (depth == 0) {                                // the printer's own certificate
    TlsDiag d;
    d.verifyRan = true; d.haveLeaf = true;
    mbedtls_sha256(crt->raw.p, crt->raw.len, d.leafSha256, 0);
    dnField(&crt->subject, "CN=", d.leafCn, sizeof d.leafCn);
    dnField(&crt->issuer, "CN=", d.issuerCn, sizeof d.issuerCn);
    d.chainLen = x->maxDepth + 1;
    d.cnMatched = d.leafCn[0] && strcasecmp(d.leafCn, pc.serial) == 0;
    d.rawFlags = x->accumRaw | *flags;

    switch (pc.tls) {
      case TlsMode::InsecureDiag:
        *flags = 0; x->accumFlags = 0;             // diagnostic only: record what was presented, accept everything
        break;
      case TlsMode::Pin: {
        bool same = pc.hasPin && memcmp(d.leafSha256, pc.pin, 32) == 0;
        *flags = same ? 0 : MBEDTLS_X509_BADCERT_NOT_TRUSTED;
        x->accumFlags = *flags;                    // the pin replaces chain and date checks of the other certificates
        break;
      }
      case TlsMode::CaChain:
      default:
        if (!c.cnViaHostname) {
          // The library compared the certificate name with the printer's IP address (it must have *some* hostname, see printer_client.cpp);
          // that comparison cannot succeed for Bambu certificates, so it is replaced by: the name must be exactly this printer's serial.
          *flags &= ~(uint32_t)MBEDTLS_X509_BADCERT_CN_MISMATCH;
          if (!d.cnMatched) *flags |= MBEDTLS_X509_BADCERT_CN_MISMATCH;
        }
        if (c.allowUnsyncedClock && !g_clockSynced) *flags &= ~(uint32_t)(MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE);
        x->accumFlags |= *flags;
        break;
    }
    d.flags = x->accumFlags;
    portENTER_CRITICAL(&g_mux);
    x->diag = d;
    portEXIT_CRITICAL(&g_mux);
    x->accumFlags = 0; x->accumRaw = 0; x->maxDepth = -1;       // ready for the next handshake
    return 0;
  }

  // intermediate / root certificates of the chain
  switch (pc.tls) {
    case TlsMode::InsecureDiag: case TlsMode::Pin: *flags = 0; break;
    case TlsMode::CaChain: default:
      if (c.allowUnsyncedClock && !g_clockSynced) *flags &= ~(uint32_t)(MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE);
      x->accumFlags |= *flags;
      break;
  }
  return 0;
}

template <int S> static esp_err_t attachSlot(void *conf) {
  mbedtls_ssl_config *c = (mbedtls_ssl_config *)conf;
  const PrinterCfg &pc = cfg().pr[S];
  g_ctx[S].slot = (Slot)S;
  // OPTIONAL in the diagnostic mode so the handshake still completes after verifyCb recorded what was presented;
  // REQUIRED otherwise (a rejected certificate aborts the handshake).
  mbedtls_ssl_conf_authmode(c, pc.tls == TlsMode::InsecureDiag ? MBEDTLS_SSL_VERIFY_OPTIONAL : MBEDTLS_SSL_VERIFY_REQUIRED);
  mbedtls_ssl_conf_ca_chain(c, &g_ca, nullptr);   // needed in every mode (REQUIRED without a chain fails before the callback)
  mbedtls_ssl_conf_verify(c, verifyCb, &g_ctx[S]);
  return ESP_OK;
}

esp_err_t (*tlsAttachFor(Slot s))(void *) {
  return s == SLOT_P2S ? attachSlot<0> : attachSlot<1>;
}

void tlsFingerprintText(const TlsDiag &d, bool full, char *out, size_t n) {
  out[0] = 0;
  if (!d.haveLeaf) { snprintf(out, n, "(none)"); return; }
  size_t o = 0;
  for (int i = 0; i < 32 && o + 4 < n; i++) {
    if (!full && i >= 4 && i < 30) { if (i == 4) o += snprintf(out + o, n - o, "..."); continue; }
    o += snprintf(out + o, n - o, "%s%02X", (full && i) ? ":" : "", d.leafSha256[i]);
  }
}

}  // namespace pm
