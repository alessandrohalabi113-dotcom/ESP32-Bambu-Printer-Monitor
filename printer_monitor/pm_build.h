// pm_build.h - the single place that pulls in the user's monitor_config.h (if it exists) and supplies a default
// for every setting, so a missing file or a missing line never breaks the build. Include this instead of
// monitor_config.h. Keep real secrets OUT of this file.
#pragma once

// PM_NO_USER_CONFIG: defined by the host tests / PC renderer so they never read (or depend on) the user's private settings.
#if defined(__has_include) && !defined(PM_NO_USER_CONFIG)
#if __has_include("monitor_config.h")
#include "monitor_config.h"
#define PM_USER_FILE 1
#endif
#endif
#ifndef PM_USER_FILE
#define PM_USER_FILE 0
#endif

#ifndef PM_WIFI_SSID
#define PM_WIFI_SSID ""
#endif
#ifndef PM_WIFI_PASSWORD
#define PM_WIFI_PASSWORD ""
#endif
#ifndef PM_P2S_NAME
#define PM_P2S_NAME "P2S"
#endif
#ifndef PM_P2S_HOST
#define PM_P2S_HOST ""
#endif
#ifndef PM_P2S_SERIAL
#define PM_P2S_SERIAL ""
#endif
#ifndef PM_P2S_ACCESS_CODE
#define PM_P2S_ACCESS_CODE ""
#endif
#ifndef PM_P2S_TLS_PIN_SHA256
#define PM_P2S_TLS_PIN_SHA256 ""
#endif
#ifndef PM_A1_NAME
#define PM_A1_NAME "A1"
#endif
#ifndef PM_A1_HOST
#define PM_A1_HOST ""
#endif
#ifndef PM_A1_SERIAL
#define PM_A1_SERIAL ""
#endif
#ifndef PM_A1_ACCESS_CODE
#define PM_A1_ACCESS_CODE ""
#endif
#ifndef PM_A1_TLS_PIN_SHA256
#define PM_A1_TLS_PIN_SHA256 ""
#endif
#ifndef PM_DEMO
#define PM_DEMO 0
#endif
#ifndef PM_SCREEN_FLIP
#define PM_SCREEN_FLIP 0          // landscape: 0 = the wider bezel on the RIGHT, 1 = turned 180 degrees (screen_rot.h)
#endif
#ifndef PM_TIMEZONE
#define PM_TIMEZONE "GST-4"       // POSIX TZ text. UTC+4 (Dubai) is what every version before 0.4.0 used, so an older monitor_config.h keeps its times
#endif
#ifndef PM_DIAG
#define PM_DIAG 0
#endif
#ifndef PM_TLS_ALLOW_UNSYNCED_CLOCK
#define PM_TLS_ALLOW_UNSYNCED_CLOCK 0
#endif
#ifndef PM_TLS_INSECURE_DIAGNOSTIC
#define PM_TLS_INSECURE_DIAGNOSTIC 0
#endif
#ifndef PM_TLS_CN_VIA_HOSTNAME
#define PM_TLS_CN_VIA_HOSTNAME 0
#endif
#ifndef PM_NTP_SERVER_1
#define PM_NTP_SERVER_1 "pool.ntp.org"
#endif
#ifndef PM_NTP_SERVER_2
#define PM_NTP_SERVER_2 "time.google.com"
#endif
#ifndef PM_NTP_SERVER_3
#define PM_NTP_SERVER_3 "time.cloudflare.com"
#endif
