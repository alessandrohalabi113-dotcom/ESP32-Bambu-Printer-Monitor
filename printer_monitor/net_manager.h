// net_manager - Wi-Fi station + SNTP wall clock.
//  * Wi-Fi reconnects on its own with a gentle retry; its state is exposed, never blocking.
//  * The wall clock counts as "valid" only after a REAL SNTP response arrived (callback fired) - a plausible-looking
//    system time left over from somewhere else is not trusted. Used for the finish-time (ETA) display in the zone set by
//    PM_TIMEZONE and, if the mbedTLS build checks certificate dates, for TLS. Monotonic time is used for everything else.
#pragma once
#include <Arduino.h>
#include "printer_state.h"

namespace pm {

void netInit();                       // call once after cfg is loaded; sets the time zone and starts Wi-Fi if the credentials are valid
void netTick();                       // call from the main loop (cheap, non-blocking)
bool netWifiUp();                     // associated + has an IP
uint32_t netWifiUpSinceMs();          // monotonic ms when the link came up (0 if down)
int netRssi();                        // dBm of the monitor's own link, 0 if down
bool netClockValid();                 // a real SNTP sync happened since boot
WallClock netWall();                  // for ETA fixing
const char *netStatusText();          // short text for diagnostics ("connected", "connecting", "no credentials", "failed: ...")
// The monitor's own address / netmask / gateway as dotted text (empty strings while the link is down). Returns true if the link is up.
bool netAddrInfo(char *ip, size_t ipN, char *mask, size_t maskN, char *gw, size_t gwN);
uint32_t netConnectAttempts();

uint32_t nowMs();                     // monotonic milliseconds since boot (wraps after ~49 days; all ages use wrap-safe differences)

}  // namespace pm
