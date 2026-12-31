// pm_format.h - text formatting helpers (pure, host-tested): durations, clock times, stage names,
// masking of identifiers for logs, TLS verification flag text.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <time.h>
#include "pm_types.h"

namespace pm {

// ---- local time ----
// The UTC offset in seconds (east of Greenwich = positive) that applies at one moment. The firmware installs a function
// that follows PM_TIMEZONE, daylight saving included (net_manager.cpp); the host tests install fixed ones. nullptr = UTC.
typedef int32_t (*UtcOffsetFn)(int64_t epochUtc);
void setUtcOffsetFn(UtcOffsetFn fn);             // call once at start-up
int32_t utcOffsetAt(int64_t epochUtc);
// The offset between two broken-down times of the SAME moment (localtime_r / gmtime_r), also across midnight and New Year.
int32_t utcOffsetFromTm(const struct tm &local, const struct tm &utc);
void fmtUtcOffset(int32_t offsetS, char *out, size_t n);   // "UTC", "UTC+4", "UTC-3:30"

// "8 min", "1h 12m", "2d 3h". minutes==0 -> "<1 min".
void fmtRemaining(uint32_t minutes, char *out, size_t n);
// Age of data: "5 s", "3 min", "1h 02m".
void fmtAge(uint32_t ms, char *out, size_t n);
// Local wall-clock "HH:MM" for a UTC epoch.
void fmtClockHM(int64_t epochUtc, char *out, size_t n);
// Finish time: "14:32" today, "Tomorrow 01:30", "Tue 03:10" later. nowEpoch decides what "today" is.
void fmtEta(int64_t etaEpochUtc, int64_t nowEpochUtc, char *out, size_t n);

// Human text for print.stg_cur. nullptr when the id is not in the table (caller must show "Stage N").
const char *stageText(int stage);
bool stageIsIdleLike(int stage);                 // -1 / 255 : no stage
bool stageIsHeating(int stage);
bool stageIsPrinting(int stage);                 // 0
// A pause whose reason needs a human (runout, covers, heater faults, clog...). User pauses are NOT in here.
bool stageIsAttentionPause(int stage);

// HMS "attr/code" pair as the usual 0300_0100_0001_0007 text.
void fmtHms(const HmsItem &h, char *out, size_t n);

// Identifier masking for anything that leaves the device (serial log, diagnostics).
void maskSerial(const char *serial, char *out, size_t n);   // "22E8BJ5A1200195" -> "22E...0195"
void maskIp(const char *ip, char *out, size_t n);           // "192.168.1.55"    -> "192.168.x.x"
void maskSsid(const char *ssid, char *out, size_t n);       // "HomeWiFi"        -> "H*******"

// mbedtls X509 verification flags -> short text ("not trusted", "expired/not yet valid", "name mismatch").
void tlsFlagsText(uint32_t flags, char *out, size_t n);

// Serial-number prefix typical for a model (heuristic, used only for a soft config warning). nullptr if unknown.
const char *serialPrefixForModel(Model m);

// Is address `a` inside the network of address `b` with netmask `mask` (all dotted IPv4)? 1 yes, 0 no, -1 cannot tell (not IPv4 text).
// Used to say "this printer's address is not in the Wi-Fi network the monitor is on".
int sameSubnet(const char *a, const char *b, const char *mask);
bool parseIp4(const char *s, uint32_t &out);     // strict dotted IPv4 ("192.168.1.5"), nothing after it

int64_t localDay(int64_t epochUtc);              // local calendar day number
int weekdayLocal(int64_t epochUtc);              // 0 = Sunday

}  // namespace pm
