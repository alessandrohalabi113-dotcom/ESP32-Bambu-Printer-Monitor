#include "conn_classify.h"
#include <errno.h>

namespace pm {

// esp-tls error codes (esp_tls_errors.h, base 0x8000)
static const int32_t TLS_CANNOT_RESOLVE = 0x8001;
static const int32_t TLS_CANNOT_CREATE_SOCKET = 0x8002;
static const int32_t TLS_FAILED_CONNECT_TO_HOST = 0x8004;
static const int32_t TLS_CONNECTION_TIMEOUT = 0x8006;
static const int32_t TLS_TCP_CLOSED_FIN = 0x8008;
static const int32_t TLS_HANDSHAKE_TIMEOUT = 0x8009;
static const int32_t TLS_CRT_PARSE_FAILED = 0x8015;
static const int32_t TLS_SSL_SETUP_FAILED = 0x8017;      // mbedtls_ssl_setup() failed: it only fails when it cannot allocate
static const int32_t TLS_HANDSHAKE_FAILED = 0x801A;

// mbedTLS
static const int32_t MBED_X509_CERT_VERIFY_FAILED = -0x2700;
static const int32_t MBED_SSL_ALLOC_FAILED = -0x7F00;
static const int32_t MBED_ERR_LOW = -0x7FFF;            // SSL module error range: -0x7F80 .. -0x6000
static const int32_t MBED_ERR_HIGH = -0x6000;

FailKind classifyConnError(const RawConnError &e0) {
  RawConnError e = e0;
  if (e.tlsStackErr > 0) e.tlsStackErr = -e.tlsStackErr;       // esp-tls reports some mbedTLS codes as positive magnitudes (measured: -0x7F00 arrived as 0x7F00)
  if (e.source == ErrSource::ConnectRefused) {
    if (e.connectRc == 4 || e.connectRc == 5) return FailKind::AuthRejected;     // bad user name or password / not authorised
    return FailKind::BrokerRefused;                                              // protocol version, client id, server unavailable
  }
  if (e.source == ErrSource::SubscribeFailed) return FailKind::BrokerRefused;

  if (e.espTlsErr == TLS_CANNOT_RESOLVE) return FailKind::Dns;
  if (e.espTlsErr == TLS_CANNOT_CREATE_SOCKET) return FailKind::LowMemory;
  if (e.tlsStackErr == MBED_SSL_ALLOC_FAILED || e.espTlsErr == TLS_SSL_SETUP_FAILED) return FailKind::LowMemory;
  if (e.verifyFlags != 0 || e.tlsStackErr == MBED_X509_CERT_VERIFY_FAILED) return FailKind::TlsVerify;
  if (e.espTlsErr == TLS_CRT_PARSE_FAILED) return FailKind::TlsHandshake;

  // The TCP connection itself: why did it not come up?
  if (e.sockErrno == ECONNREFUSED) return FailKind::PortClosed;
  if (e.sockErrno == ETIMEDOUT || e.sockErrno == EHOSTUNREACH || e.sockErrno == ENETUNREACH) return FailKind::Unreachable;

  if (e.espTlsErr == TLS_HANDSHAKE_FAILED || e.espTlsErr == TLS_HANDSHAKE_TIMEOUT ||
      (e.tlsStackErr <= MBED_ERR_HIGH && e.tlsStackErr >= MBED_ERR_LOW))
    return FailKind::TlsHandshake;
  if (e.espTlsErr == TLS_TCP_CLOSED_FIN) return FailKind::TlsHandshake;           // peer closed while negotiating

  if (e.espTlsErr == TLS_FAILED_CONNECT_TO_HOST || e.espTlsErr == TLS_CONNECTION_TIMEOUT || e.source == ErrSource::Transport)
    return FailKind::Unreachable;                                                 // no better evidence than "did not connect"
  return FailKind::Other;
}

const char *failKindName(FailKind k) {
  switch (k) {
    case FailKind::None: return "none"; case FailKind::NoWifi: return "no Wi-Fi"; case FailKind::ClockNotSynced: return "clock not synced";
    case FailKind::Dns: return "DNS failure"; case FailKind::Unreachable: return "TCP timeout / unreachable";
    case FailKind::PortClosed: return "port 8883 refused"; case FailKind::TlsVerify: return "TLS certificate rejected";
    case FailKind::TlsHandshake: return "TLS handshake failed"; case FailKind::AuthRejected: return "access code rejected";
    case FailKind::BrokerRefused: return "broker refused"; case FailKind::NoData: return "connected, no reports";
    case FailKind::UnsupportedData: return "unsupported payload"; case FailKind::BadConfig: return "bad configuration";
    case FailKind::LowMemory: return "low memory"; default: return "other error";
  }
}

// Keep every text shorter than kAdviceCap, and refer only to files that exist in the repository.
const char *failKindAdvice(FailKind k) {
  switch (k) {
    case FailKind::None: return "";
    case FailKind::NoWifi: return "Check the Wi-Fi name and password in monitor_config.h (2.4 GHz only).";
    case FailKind::ClockNotSynced: return "Network time (NTP) did not arrive. Check internet access, or set PM_NTP_SERVER_1 to a server you can reach.";
    case FailKind::Dns: return "The printer host name could not be resolved. Use the printer's IP address.";
    case FailKind::Unreachable: return "No answer from the printer. Check power, that it is on the same network, and its IP address.";
    case FailKind::PortClosed: return "The printer is reachable but refuses port 8883. Local MQTT may be off in this printer mode: see docs/TROUBLESHOOTING.md.";
    case FailKind::TlsVerify: return "The printer's certificate was not accepted. Check its serial number, then see docs/TROUBLESHOOTING.md.";
    case FailKind::TlsHandshake: return "The secure handshake failed before a certificate could be checked.";
    case FailKind::AuthRejected: return "The printer rejected the access code. Re-read it on the printer screen.";
    case FailKind::BrokerRefused: return "The printer's MQTT service refused the connection.";
    case FailKind::NoData: return "Connected, but no readable reports. Local status may be restricted in this printer mode: see docs/TROUBLESHOOTING.md.";
    case FailKind::UnsupportedData: return "Reports arrive in a format this firmware cannot read. Capture a key list ('k' on the serial console) and share it.";
    case FailKind::BadConfig: return "Fix monitor_config.h and re-upload.";
    case FailKind::LowMemory: return "Not enough free memory. In Arduino IDE set Tools > PSRAM > OPI PSRAM and upload again.";
    default: return "Unexpected error; see the serial log.";
  }
}

}  // namespace pm
