// pm_tunables.h - every timing / size limit in one place. Pure constants, no includes beyond <stdint.h>.
// All of these can be overridden from monitor_config.h by defining the macro BEFORE this header is included
// (monitor_config.h is included first by the firmware).
#pragma once
#include <stdint.h>
#include "pm_build.h"          // user overrides from monitor_config.h are read first

// ---- staleness ---------------------------------------------------------------------------------
// Staleness is judged from the age of the last *status report that carried telemetry* - never from MQTT
// PINGs, SUBACKs, get_version replies or events.  Thresholds depend on what the printer is doing because a
// printer that is IDLE with nothing changing may legitimately say nothing for minutes (P1/A1-style printers
// report changes only).  The quiet threshold is larger than the periodic probe interval below, so a healthy
// quiet printer is refreshed by our own probe before it can look stale.
// These values are CHOSEN, not measured: confirm against the real reporting cadence (ROADMAP.md, hardware checks).
#ifndef PM_STALE_ACTIVE_MS
#define PM_STALE_ACTIVE_MS        30000UL     // printing / preparing / paused: expect reports every few seconds
#endif
#ifndef PM_STALE_QUIET_MS
#define PM_STALE_QUIET_MS         330000UL    // idle / finished / failed: probe interval + margin
#endif
#ifndef PM_TEMP_MAX_AGE_ACTIVE_MS
#define PM_TEMP_MAX_AGE_ACTIVE_MS 90000UL     // heaters on / printing: a temperature not re-reported for this long is "old"
#endif
// A switched-on printer announces itself on the network about every 5 s (measured on the P2S). Silent for this long (and at
// least 4 of its own measured announcement gaps) while it cannot be reached = it is switched off.
#ifndef PM_PRESENCE_LOST_MS
#define PM_PRESENCE_LOST_MS       30000UL
#endif
#ifndef PM_SYNC_FALLBACK_MS
#define PM_SYNC_FALLBACK_MS       8000UL      // no full snapshot after connecting: accept the delta stream as live after this
#endif

// ---- read-only probes (pushing.pushall, info.get_version) ----------------------------------------
#ifndef PM_PROBE_PERIOD_MS
#define PM_PROBE_PERIOD_MS        300000UL    // periodic pushall; Bambu advises no more often than every 5 min on P1-class printers
#endif
#ifndef PM_PROBE_SILENT_ACTIVE_MS
#define PM_PROBE_SILENT_ACTIVE_MS 20000UL     // an active printer silent this long gets one extra probe...
#endif
#ifndef PM_PROBE_MIN_GAP_MS
#define PM_PROBE_MIN_GAP_MS       60000UL     // ...but never more often than this
#endif

// ---- connection / retry --------------------------------------------------------------------------
#ifndef PM_BACKOFF_MIN_MS
#define PM_BACKOFF_MIN_MS         2000UL
#endif
#ifndef PM_BACKOFF_MAX_MS
#define PM_BACKOFF_MAX_MS         60000UL
#endif
#ifndef PM_CONNECT_TIMEOUT_MS
#define PM_CONNECT_TIMEOUT_MS     12000UL     // TCP + TLS + CONNACK budget per attempt
#endif
#ifndef PM_NO_DATA_TIMEOUT_MS
#define PM_NO_DATA_TIMEOUT_MS     20000UL     // connected + subscribed but no usable report -> NoData diagnosis
#endif
// Still connected, but not one report although at least two periodic probes went out: the session is alive and useless
// (a lost subscription, a stuck printer service). Closing it and connecting again is the only cure.
#ifndef PM_SILENT_RECONNECT_MS
#define PM_SILENT_RECONNECT_MS    660000UL    // 2 x PM_PROBE_PERIOD_MS + 1 min
#endif
#ifndef PM_MQTT_KEEPALIVE_S
#define PM_MQTT_KEEPALIVE_S       30
#endif
#ifndef PM_CLOCK_WAIT_MS
#define PM_CLOCK_WAIT_MS          45000UL     // how long to wait for SNTP before reporting ClockNotSynced
#endif

// ---- message buffers -----------------------------------------------------------------------------
#ifndef PM_MQTT_CHUNK_BYTES
#define PM_MQTT_CHUNK_BYTES       4096        // esp-mqtt read buffer; bigger messages arrive in several chunks and are re-assembled
#endif
#ifndef PM_MAX_MSG_BYTES_INTERNAL
#define PM_MAX_MSG_BYTES_INTERNAL 24576       // per printer, used when the buffer has to live in internal RAM
#endif
#ifndef PM_MAX_MSG_BYTES_PSRAM
#define PM_MAX_MSG_BYTES_PSRAM    65536       // per printer, used when PSRAM is available
#endif

// ---- events ----------------------------------------------------------------------------------------
#ifndef PM_JOB_META_GRACE_MS
#define PM_JOB_META_GRACE_MS      15000UL     // job-name style fields changed this recently before a job start belong to the NEW job
#endif
#ifndef PM_PAUSE_CLASSIFY_MS
#define PM_PAUSE_CLASSIFY_MS      2500UL      // wait this long after a pause begins before deciding whether it is "unexpected"
#endif
#ifndef PM_CONN_LOST_NOTICE_MS
#define PM_CONN_LOST_NOTICE_MS    90000UL     // hidden printer unreachable this long -> connectivity notice (not an error)
#endif
#ifndef PM_DEDUPE_RING
#define PM_DEDUPE_RING            12          // remembered event ids per printer
#endif

// ---- UI --------------------------------------------------------------------------------------------
#ifndef PM_SWIPE_MIN_PX
#define PM_SWIPE_MIN_PX           44          // horizontal travel needed for a page swipe
#endif
#ifndef PM_SWIPE_MAX_MS
#define PM_SWIPE_MAX_MS           700
#endif
#ifndef PM_TAP_SLOP_PX
#define PM_TAP_SLOP_PX            14          // movement below this is still a tap
#endif
#ifndef PM_PAGE_ANIM_MS
#define PM_PAGE_ANIM_MS           190
#endif
#ifndef PM_DIM_AFTER_S
#define PM_DIM_AFTER_S            0           // 0 = never dim. If set, the first touch only wakes the screen.
#endif
#ifndef PM_DIM_LEVEL_PCT
#define PM_DIM_LEVEL_PCT          12
#endif
#ifndef PM_BRIGHTNESS_PCT
#define PM_BRIGHTNESS_PCT         80
#endif
