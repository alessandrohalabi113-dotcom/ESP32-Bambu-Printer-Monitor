// conn_classify - turns the raw error information of an esp-mqtt connection attempt into one FailKind.
// Pure C++ (host-tested). The numeric codes mirror esp-tls / mbedTLS / MQTT 3.1.1 CONNACK; they are written out
// here so the table can be tested on a PC.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "pm_types.h"

namespace pm {

enum class ErrSource : uint8_t { None = 0, Transport, ConnectRefused, SubscribeFailed };

struct RawConnError {
  ErrSource source = ErrSource::None;
  int32_t espTlsErr = 0;          // esp_tls_last_esp_err   (0x8001 = cannot resolve host, 0x8004 = failed to connect, ...)
  int32_t tlsStackErr = 0;        // mbedTLS error code (negative)
  uint32_t verifyFlags = 0;       // mbedTLS X509 verification flags
  int32_t connectRc = 0;          // MQTT CONNACK return code (4 = bad user/password, 5 = not authorised)
  int32_t sockErrno = 0;          // errno of the socket
};

FailKind classifyConnError(const RawConnError &e);
const char *failKindName(FailKind k);
// One plain-language hint for the diagnostics / Details page: what to check next.
const char *failKindAdvice(FailKind k);
// Buffer size that holds every advice text with its terminator (checked by the host tests), so none is cut off on screen.
constexpr size_t kAdviceCap = 160;

}  // namespace pm
