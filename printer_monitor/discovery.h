// discovery - listens for the printers' own "I am here" announcements (announce.h) on the local network.
//
// Why: (1) a printer whose DHCP address changed is found again without editing monitor_config.h; (2) a printer that stops
// announcing itself AND cannot be reached is shown as "Turned off" instead of "Unreachable".
// Only listens - it never sends anything on the network. Runs in the AsyncUDP task; state is shared under a spinlock.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "pm_types.h"

namespace pm {

void discoveryTick();                            // main loop: (re)starts the listeners whenever Wi-Fi (re)connects

// The address to connect printer s to: the one it announced most recently, if any (and if the TLS policy checks the
// printer's identity), else the configured one. Returns true when the address came from an announcement.
bool discoveryHostFor(Slot s, char *out, size_t n);

// true once after printer s announced a new address or re-appeared after a silence: retry the connection now.
bool discoveryTakeKick(Slot s);

// true during the first seconds after the listener started while printer s has not announced itself yet: the first connection
// attempt waits for it, so it does not spend its 12 s timeout on an address the printer no longer has.
bool discoveryWaitFirst(Slot s);

struct DiscoveryInfo {
  bool listening = false;
  uint32_t packets = 0, bambu = 0, others = 0;   // UDP messages seen / Bambu announcements / from printers not configured here
  bool heard = false;                            // printer announced itself since the listener started
  uint32_t lastMs = 0;                           // nowMs() of its last announcement
  bool movedFromConfig = false;                  // its announced address differs from monitor_config.h
  char model[12] = {0}, connect[12] = {0};
};
DiscoveryInfo discoveryInfo(Slot s);

}  // namespace pm
