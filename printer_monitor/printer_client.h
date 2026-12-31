// printer_client - the read-only transport: one esp-mqtt client (own FreeRTOS task, own TLS session) per printer, plus one
// light supervisor task that starts/stops them with bounded exponential back-off. Nothing here can stall the UI: all
// blocking network work (DNS, TCP, TLS handshake, reads) happens inside the esp-mqtt tasks, and the supervisor only
// polls state.
//
// What this module may ever SEND (see docs/PROTOCOL.md): MQTT CONNECT with user "bblp" + the access code, one SUBSCRIBE to
// device/<serial>/report, and two read-only PUBLISH requests on device/<serial>/request:
//     {"info":{"sequence_id":"0","command":"get_version"}}                                   (once per connection)
//     {"pushing":{"sequence_id":"0","command":"pushall","version":1,"push_target":1}}        (bounded rate, see pm_tunables.h)
// There is deliberately no API for any other payload.
#pragma once
#include <Arduino.h>
#include "pm_types.h"

namespace pm {

void clientsStart();                              // creates the supervisor; call after hubInit(), tlsTrustInit(), netInit()
void clientsStop();                               // (tests / diagnostics) stop everything
// Diagnostics (thread-safe snapshots of small text/number fields)
void clientStatusText(Slot s, char *out, size_t n);   // sanitized one-liner: phase, attempts, last failure
uint32_t clientRxBufferBytes(Slot s);                  // size of the message re-assembly buffer
bool clientRxInPsram(Slot s);
// Ask for the next complete message of printer `s` to be dumped as a key/type tree (no values) to Serial.
void clientRequestCapture(Slot s);

}  // namespace pm
