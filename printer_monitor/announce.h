// announce - reads the "I am here" message that Bambu printers send on the local network: an SSDP-style NOTIFY on UDP
// port 2021 (also defined for the SSDP group 239.255.255.250:1990), about every 5 s while the printer is switched on
// (measured on the P2S, 2026-10-31). Pure C++ (host-tested).
//
// It is used for two things:
//  * the printer's CURRENT address, so a printer whose DHCP address changed is followed automatically;
//  * evidence that the printer is switched on: the announcements stop when it is switched off.
// The message is not authenticated. The address is therefore only a hint: the TLS check (Bambu CA chain + certificate name
// == this printer's serial) still decides whether the device at that address is really this printer, and the access code is
// only sent after that check has passed.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace pm {

struct Announce {
  char serial[32] = {0};                         // USN: the printer's serial number
  char ip[16] = {0};                             // Location (dotted IPv4); the sender's address if Location is missing / not IPv4
  char model[12] = {0};                          // DevModel.bambu.com, e.g. "N7" (P2S)
  char connect[12] = {0};                        // DevConnect.bambu.com: "cloud" / "lan"
};

// true when buf is a Bambu printer announcement (NOTIFY or a search reply) with a plausible serial number.
// srcIp (may be null) is the UDP sender's address, used only when the message has no usable Location.
bool parseAnnounce(const char *buf, size_t len, const char *srcIp, Announce &out);

}  // namespace pm
