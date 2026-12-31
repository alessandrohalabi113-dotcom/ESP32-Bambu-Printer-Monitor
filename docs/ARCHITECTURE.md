# Architecture and data flow

```
 Wi-Fi / SNTP (net_manager)                     two printers, two independent TLS+MQTT sessions
        |                                         ┌────────────────────────────────────────────┐
        | wall clock (ETA only)                   │ esp-mqtt task "P2S"    esp-mqtt task "A1"  │  (own stack, own TLS session)
        v                                         │  DATA chunks            DATA chunks          │
  printer_client  ◄── supervisor task (100 ms poll: start / back-off / probes / timeouts)
        │   msg_assembler  (re-assemble chunks, check topic == device/<this serial>/report, size cap)
        │   telemetry_parser (ArduinoJson filter -> pm::Delta, validated; no shared state)
        v
  printer_hub  ── mutex ──  PrinterState[2]  (merge, per-field provenance, job lifecycle, freshness)
        │                   EventDetector[2] (finish / failed / attention / unreachable, de-duplicated)
        │                   NotifCenter      (banner + dot for the printer that is NOT on screen)
        │  copies only (PrinterView, Banner)
        v
  ui_driver (LVGL task = Arduino loop) ── ui_pages (all widgets, hit-testing, transitions)
        ^                                        ^
  gesture (tap / swipe, one action per press)    board_hal (ST7789) + board_touch (CST3530)
```

## Modules

| File | Role | Host-tested |
|---|---|---|
| `pm_types.h` | plain types: `Field<T>` (value + known + seen/changed time), `Delta`, `ConnInfo`, `Counters`, UTF-8-safe `Str<N>` | yes |
| `pm_tunables.h` | every threshold / size in one place (staleness, probe rates, back-off, buffers, swipe) | yes |
| `pm_format.*` | "1h 12m", local clock and finish time, UTC offsets, stage names, masking of serial/IP/SSID, TLS flag text | yes |
| `telemetry_parser.*` | one JSON payload -> `Delta`; type/range validation; flat **and** packed temperature layouts | yes (+ fixtures) |
| `printer_state.*` | merge model for one printer, job change rules, staleness, probe schedule, silent-session check | yes |
| `printer_view.*` | what the UI may show: phase, link, time, temps, AMS, capability map; text for states | yes |
| `notifications.*` | event detection, de-duplication, banner/dot state | yes |
| `gesture.*` | tap / swipe classification | yes |
| `msg_assembler.*` | chunk re-assembly + topic check | yes |
| `conn_classify.*` | esp-mqtt error -> `FailKind` (DNS / timeout / refused / TLS / credentials ...) and advice | yes |
| `announce.*` | parses a printer's network announcement (serial, address, model, cloud/LAN) | yes |
| `job_title.*` | long job / file name -> short title for the main screen (rule-based, only words from the name) | yes |
| `screen_rot.h` | landscape 320x240 <-> native portrait panel: pixel strips (flush) and touch points use the same formulas | yes |
| `discovery.*` | listens for announcements (AsyncUDP, UDP 2021 + SSDP 1990): current address per printer, presence for "Turned off", retry kicks | no (on-device) |
| `pm_config.*`, `pm_build.h`, `monitor_config.example.h` | settings and validation | yes |
| `tls_trust.*`, `bambu_ca.*` | mbedTLS verification policy, embedded Bambu CAs | no (on-device) |
| `printer_client.*` | esp-mqtt clients + supervisor | no (on-device) |
| `net_manager.*` | Wi-Fi, SNTP, time zone, monotonic `nowMs()` | no |
| `printer_hub.*` | mutex-protected state, the only bridge between tasks | no |
| `ui_pages.*` | all screens (LVGL 8 only), landscape 320x240, comic "sticker" style | **rendered on the PC with the real LVGL** (`test/preview`) |
| `ui_driver.*` | LVGL display/touch drivers (software rotation: LVGL draws a strip into PSRAM, it is turned into an internal DMA buffer and sent), refresh timer, dimming, calibration screen | no |
| `board_hal.*`, `board_touch.*` | ST7789 and CST3530 drivers, from an earlier project for the same board | no |
| `settings_store.*` | NVS namespace `prmon` (touch calibration only) | no |
| `diag.*` | sanitized report, key-tree capture, serial console | no |
| `demo_data.*` | demo mode, compiled only with `PM_DEMO 1` | no |

## Tasks and threads

| Task | Count | Does | Never does |
|---|---|---|---|
| Arduino `loop()` (priority 1) | 1 | LVGL (`lv_timer_handler`), touch polling, gesture -> action queue, UI refresh every 250 ms, serial console | network I/O, waiting on a printer |
| esp-mqtt task (priority 3, 10 KB stack) | 1 per printer | DNS, TCP, TLS handshake, MQTT, **and** parsing/merging that printer's messages | touch LVGL |
| supervisor (`pm_sup`, priority 2, 4 KB) | 1 | create/destroy clients, back-off timer, probe publishing, connect timeout, silent sessions | block (all waits are timers) |
| Wi-Fi / lwIP / SNTP | IDF | | |

A missing, slow or rejecting printer only affects its own esp-mqtt task and its own `PrinterState`; the other printer and the UI keep running.
A destroyed client frees its task, TLS session and buffers while it backs off.

## Rules that the design enforces

* **Identity.** Each printer has its own pre-built LVGL page. A page switch moves already-populated widgets; no widget is ever re-bound to another
  printer, so a value can never appear under the wrong name. Messages are tied to a printer by the MQTT topic (serial) before they are parsed.
* **Partial reports.** `Delta` carries only keys that were present *and* valid. `PrinterState::applyDelta` only writes those. Unknown != 0 != stale:
  every `Field` has `known`, `seenMs`, `changedMs`. The exception is the AMS: a full snapshot describes every slot, so slots it lists without a spool are cleared.
* **Freshness.** "Report age" is the time since the last *status report that carried telemetry* (`lastTelemetryMs`). PINGs, SUBACKs, `get_version`
  replies, events and command acknowledgements never refresh it. Thresholds: 30 s while a job is active, 330 s while quiet (just above the 5-minute
  probe). Nozzle/bed readings that should be moving but were not re-reported for 90 s are marked "old" individually.
* **Silent sessions.** A session that stays connected without a status report for 11 minutes, longer than two periodic probes, is closed and opened again.
* **After a reconnect** the link is *Syncing* (values dimmed) until a full snapshot arrives (`pushall` is requested right after connecting) or, for
  printers that only send deltas, 8 s of live deltas.
* **Job change.** A new job is recognised by a state transition from idle/finished/failed into an active state, or by a different non-empty
  task/subtask/project/file/name while active. Then job-specific fields (name, file, ids, layers, percent, remaining time, ETA) are cleared unless they
  changed in the last 15 s (the printer sometimes announces the file just before flipping state) or arrive in the same message; unrelated telemetry
  (temperatures, AMS, Wi-Fi) is kept. A snapshot is requested to fill in late metadata.
* **Remaining time** is minutes as reported; the ETA clock time is fixed when the value is received (needs an NTP-synced clock) and is hidden when data
  is stale. It is never counted down locally.
* **Local time.** Everything is stored in UTC. `pm_format` asks one function for the UTC offset at a given moment; on the device it follows `PM_TIMEZONE`
  through the C library, so a print that runs across a daylight-saving change still shows the right finish time.
* **Events.** First state after boot = baseline (an old "Finished" is not news). Finish / failure / unexpected pause / error code are announced once
  per occurrence (ids = printer + kind + job + code + episode, ring of the last 12). Cancelled-by-user is not a failure. Connectivity loss (90 s) is a
  separate, calmer notice. Banners are shown only for the printer that is *not* on screen; dismissing keeps the page; opening the page clears them.
* **Gestures.** `GestureDetector` yields at most one result per press. Buttons are hit-tested by `ui_pages` (they are not LVGL-clickable), so a press
  that became a swipe or scroll can never also fire a button. The Details list is the one LVGL-scrolled object; swipes are disabled there.
* **Redraw economy.** Every label/style update compares before writing. The screen preview fails if unchanged data repaints even one pixel.
* **Plain text by default.** Names come from the printer and may contain anything. LVGL's colour markup is switched on only for the rows that draw a
  filament colour.
* **Turned off vs unreachable.** A switched-on printer announces itself about every 5 s (`docs/PROTOCOL.md` 6b). `Link::PoweredOff` ("Turned off") needs both: the
  printer-side link is down (or stale) **and** no announcement for 30 s (or 4 x its own measured gap, max 5 min) while the listener runs. Without the listener nothing is ever
  called "Turned off". A printer that announces itself but refuses the connection stays "Unreachable". A live connection is never overruled by missing announcements.
  While retrying, the page keeps the last failure (no "Connecting" flicker).
* **Changed addresses.** The client connects to the address the printer last announced (else the configured one); the first attempt waits up to 6 s for an announcement;
  a printer that moves or re-appears is retried at once. The TLS identity check is unchanged, so an announced address is only a hint.
* **Flash.** Only the touch calibration is ever written (namespace `prmon`). The namespace `sttrk` of the earlier project is only *read*, to import its calibration.

## Memory (first numbers measured on the board, 2026-10-24)

Internal RAM must hold Wi-Fi/lwIP, the LVGL draw buffers (2 x 15 KB) and objects, task stacks - and, without PSRAM, also two TLS sessions (mbedTLS record buffers are 16 KB in + 16 KB out each in this
core) and two message re-assembly buffers. **That did not fit.** Measured with both printers configured (`d` report):

| | PSRAM disabled | OPI PSRAM |
|---|---|---|
| internal RAM free before the UI is built | 231 KB | 237 KB |
| ... after the pages are built | 178 KB | 185 KB |
| ... after start-up (Wi-Fi, CA bundle, buffers, tasks) | 49 KB | 122 KB |
| ... about 80 s later, lowest ever / largest block | 22 KB / 18 KB | 81 KB / 41 KB |
| outcome | refused to start a TLS session ("Low memory") for both printers | both clients start and try to connect |

The 24 KB per-printer message buffers alone took 49 KB of internal RAM at start-up without PSRAM. With OPI PSRAM the buffers (64 KB each) and the large TLS allocations go to PSRAM, and the Wi-Fi/lwIP buffers
are allocated there as well (`CONFIG_SPIRAM_USE_MALLOC`, `SPIRAM_TRY_ALLOCATE_WIFI_LWIP`, allocations over 4 KB). The supervisor still refuses to open a connection when the largest free block is below 24 KB and reports `Low memory`
with the instruction to enable PSRAM. **Not recorded yet:** heap and MQTT-task stack with two *established* TLS sessions and a job running.
