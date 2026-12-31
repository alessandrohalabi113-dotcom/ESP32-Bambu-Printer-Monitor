// =============================================================================
//  monitor_config.example.h  -  Printer Monitor settings TEMPLATE (placeholders only)
//
//  HOW TO USE
//   1. In the sketch folder (next to printer_monitor.ino) COPY this file and name the copy exactly:
//          monitor_config.h
//   2. Open monitor_config.h and fill in the values between the quotes. docs/CONFIGURATION.md says where to find
//      each value and lists the optional settings that are not shown here.
//   3. Save, then build and upload the sketch.
//
//  monitor_config.h contains your Wi-Fi password and the printers' access codes. It is listed in .gitignore.
//  NEVER share it, attach it to an issue, or paste it into a chat. The values are compiled into the firmware,
//  so treat the .bin / .elf files the same way.
//
//  If monitor_config.h does not exist, or a value is empty/invalid, the device still boots and its screen says
//  exactly what is missing - it never invents printer data.
// =============================================================================
#pragma once

// ---- Wi-Fi (2.4 GHz only; the ESP32-S3 has no 5 GHz) -------------------------------------------------------
#define PM_WIFI_SSID      ""     // your network name
#define PM_WIFI_PASSWORD  ""     // your Wi-Fi password

// ---- Printer 1 = page 1 = Bambu Lab P2S ------------------------------------------------------------------
#define PM_P2S_NAME         "P2S"   // shown on screen (max 12 characters)
#define PM_P2S_HOST         ""      // printer's IP address on your LAN, e.g. "192.168.1.50" (give it a DHCP reservation!)
#define PM_P2S_SERIAL       ""      // the printer's real serial number: 15 letters/digits, NOT the "3DP-..." name
#define PM_P2S_ACCESS_CODE  ""      // the printer's LAN access code (8 characters), from its screen
#define PM_P2S_TLS_PIN_SHA256 ""    // OPTIONAL. Leave empty to verify the printer against Bambu's CA certificates (recommended).
                                    // Only if that fails: the SHA-256 fingerprint (64 hex digits) of the printer's own certificate;
                                    // 'p' on the serial console prints it. See docs/TROUBLESHOOTING.md, "Certificates".

// ---- Printer 2 = page 2 = Bambu Lab A1 --------------------------------------------------------------------
#define PM_A1_NAME          "A1"
#define PM_A1_HOST          ""
#define PM_A1_SERIAL        ""
#define PM_A1_ACCESS_CODE   ""
#define PM_A1_TLS_PIN_SHA256 ""

// ---- Time zone, for the "done ~17:12" finish time ----------------------------------------------------------
// POSIX TZ text. Careful: the sign is reversed, so UTC+4 is written -4. Examples:
//   "GST-4"                          Dubai (no daylight saving)
//   "UTC0"                           UTC
//   "GMT0BST,M3.5.0/1,M10.5.0"       London
//   "CET-1CEST,M3.5.0,M10.5.0/3"     Paris, Berlin, Rome, Madrid
//   "IST-5:30"                       India
//   "EST5EDT,M3.2.0,M11.1.0"         New York
//   "PST8PDT,M3.2.0,M11.1.0"         Los Angeles
#define PM_TIMEZONE "GST-4"

// ---- Modes (leave at 0 for normal use) -------------------------------------------------------------------
#define PM_DEMO   0              // 1 = offline DEMO build: fake data, "DEMO DATA" badge on every page, no Wi-Fi, no printers
#define PM_DIAG   0              // 1 = diagnostic build: normal screens, plus sanitized status reports on the serial monitor

// ---- Screen ------------------------------------------------------------------------------------------------
#define PM_SCREEN_FLIP 0         // landscape: 0 = the board's wider bezel on the RIGHT, 1 = turned 180 degrees (bezel on the left)

// ---- Optional TLS policy (read docs/TROUBLESHOOTING.md, "Certificates", before touching these) -----------
#define PM_TLS_ALLOW_UNSYNCED_CLOCK  0   // 1 = if network time (NTP) is unavailable, still connect and ignore ONLY the certificate
                                         //     validity dates (chain and name are still checked). Default 0 = wait for NTP. No effect
                                         //     with the documented esp32 core, whose TLS library does not compare dates at all.
#define PM_TLS_INSECURE_DIAGNOSTIC   0   // 1 = DIAGNOSTIC ONLY: do not verify the printer's identity at all. The screen shows
                                         //     "TLS NOT CHECKED" while this is on. Never leave it on.
#define PM_TLS_CN_VIA_HOSTNAME       0   // 1 = let mbedTLS itself match the certificate name against the printer's serial number (sent as the
                                         //     TLS server name) instead of the built-in "name == serial" check. Try this only if the default fails
                                         //     with "name mismatch" although the serial is right.
