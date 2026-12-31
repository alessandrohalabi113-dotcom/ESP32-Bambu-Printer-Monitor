# Protocol notes, sources and open questions

Bambu Lab does not publish an official, stable local API. Everything here is reverse-engineered knowledge that can change with a firmware update. It was collected from public
sources on **2026-10-19**, before a printer was available. Where a statement comes from a maintained integration rather than from Bambu Lab, it says so.

What real printers have shown since then:

* A **P2S** and an **A1** have delivered live status reports to this firmware, so the connection described in section 2 works with both.
* The announcements of the **P2S** were captured on 2026-10-31 (section 6b).
* The exact message layouts were *not* recorded. Section 7 lists what is still open.

## 1. Sources and what each one was used for

All were retrieved on 2026-10-19.

| Source | Used for |
|---|---|
| Bambu Lab wiki, *Third-party Integration with Bambu Lab Products* - https://wiki.bambulab.com/en/software/third-party-integration | Authorization rules; "MQTT status pushes ... are not affected"; Developer Mode lives under LAN mode and disconnects the printer from Bambu Cloud |
| Bambu Lab blog, *Firmware update introducing new authorization control system* (Jan 2025) - https://blog.bambulab.com/firmware-update-introducing-new-authorization-control-system-2/ | Same; first for X-series, P/A-series "later" (no dates given) |
| Bambu Lab blog, *Updates and third-party integration with Bambu Connect* (20 Jan 2025) - https://blog.bambulab.com/updates-and-third-party-integration-with-bambu-connect/ | Developer Mode (X1, P1, A1 / A1 mini): "leaves the MQTT channel, live stream and FTP open". **The P2S is not mentioned.** Whether read-only MQTT works outside Developer Mode is *not* addressed directly |
| ha-bambulab docs - https://docs.page/greghesp/ha-bambulab (+ /setup) | "Read functionality is unaffected on all versions"; write needs LAN mode + Developer mode; hybrid mode (cloud + local read) described for older P1 firmware; **P2S not mentioned**; where to find serial / IP / access code |
| ha-bambulab (MIT) `pybambu/bambu_client.py`, `models.py`, `const.py`, `commands.py`, `utils.py` - https://github.com/greghesp/ha-bambulab (`main`; the fetch tool did not show a commit id) | Port 8883, user `bblp`, topics, keep-alive 30 s, backoff 1-30 s, 60 s watchdog, `pushall` / `get_version`, temperature packing, enum tables, humidity semantics, cancel code, capability map, **P2S TLS 1.3 problem** (issue #2072 / PR #2073, TLS capped at 1.2) |
| OpenBambuAPI `mqtt.md` - https://github.com/Doridian/OpenBambuAPI | Field names, `pushall` payload, "P1 sends only changes", "do not pushall more often than every 5 minutes on a P1P" |
| Bambu Studio `resources/cert/printer.cer` - https://github.com/bambulab/BambuStudio | CA certificates (cross-checked byte for byte with ha-bambulab, see section 6) |
| ha-bambulab issue #1596 (P2S certificate verification) | The P2S printer certificate is issued by `BBL Device CA N7-V2`, which the printer does not send, so that intermediate must be trusted explicitly |

No code was copied from these projects. Facts (field names, enum values, protocol constants) were re-implemented; the stage-id list in
`pm_format.cpp` follows ha-bambulab's `CURRENT_STAGE_IDS` (MIT licence) with our own wording.

## 2. Connection

| Item | Value | Evidence |
|---|---|---|
| Host / port | printer LAN IP, TCP **8883**, MQTT over TLS | OpenBambuAPI, ha-bambulab |
| User / password | `bblp` / the printer's **LAN access code** | same |
| Subscribe | `device/<serial>/report` (QoS 0) | same |
| Publish (read-only requests, see section 3) | `device/<serial>/request` | same |
| TLS version | TLS 1.2 only. ha-bambulab caps at 1.2 because **P2S firmware 01.02.00.00 never answered a TLS 1.3 ClientHello**. The prebuilt Arduino-ESP32 3.3.12 mbedTLS has TLS 1.3 disabled (`# CONFIG_MBEDTLS_SSL_PROTO_TLS1_3 is not set` in its `sdkconfig`), so this firmware cannot trigger that problem | ha-bambulab #2072 / #2073; core `sdkconfig` |
| Keep-alive | 30 s | ha-bambulab (`keepalive=30`) |
| Client id | `pmon-<6 hex of the ESP32's MAC>-<slot>` - unique per device and per printer connection | this firmware |
| Messages | JSON; a status message can be several KB (AMS) | OpenBambuAPI |

The firmware validates the **topic** of every message against the configured serial number (`msg_assembler.cpp`) and drops anything else,
so data can never be attributed to the wrong printer.

## 3. What the firmware sends (complete list)

1. MQTT CONNECT (user `bblp`, access code), SUBSCRIBE to `device/<serial>/report`, PINGREQ (keep-alive).
2. On `device/<serial>/request`, **only these two read-only requests** (constants `kReqGetVersion`, `kReqPushAll` in `printer_client.cpp`;
   there is no function that publishes anything else):
   ```json
   {"info":{"sequence_id":"0","command":"get_version"}}
   {"pushing":{"sequence_id":"0","command":"pushall","version":1,"push_target":1}}
   ```
   * `get_version` - once per connection. Reply: firmware version of the printer's modules (shown in Details).
   * `pushall` - asks the printer to send one **full** status snapshot. Needed because P1-class printers send only changes
     (OpenBambuAPI); the A1 belongs to that family, the P2S is unknown. Rate limits (`pm_tunables.h`): once after every (re)connect
     (never twice within 10 s), every 5 minutes at most, one extra when an *active* printer has been silent for 20 s (never twice within
     60 s), and once after a detected new job (same 60 s floor). OpenBambuAPI warns that pushall more often than every 5 minutes can make a
     P1P lag - the 20 s / 60 s probes are a deliberate, bounded exception when data has stopped.
   * Neither request moves, heats, starts or stops anything; neither changes any printer setting.
3. Nothing else: no control commands, no G-code, no FTP, no camera, no cloud login.

## 4. What the printers may require (printer modes)

Bambu's own wiki says the new authorization applies to *commands* (movement, temperatures, fans, AMS settings, starting prints ...) in cloud
mode and normal LAN mode, and that "sending printer status updates, such as MQTT status pushes for tools like Home Assistant" is **not affected**.
ha-bambulab says "Read functionality is unaffected on all versions" and describes reading from a printer that is still cloud-connected
("hybrid mode"). From that, **this project does not assume Developer Mode or LAN-only mode is needed to read status**.

What is *not* known:
* For which firmware versions and modes a P2S or A1 accepts local MQTT connections. The sources above are about X1/P1/A1 in early 2025 and do
  not mention the P2S. A community report (Home Assistant forum, P1P) said local MQTT seemed to work only in LAN-only mode on some firmware; that
  is older, single-source and about a different model.
* Whether the local broker needs LAN access to be enabled in some other way on the P2S.

How the firmware tells you ([troubleshooting](TROUBLESHOOTING.md#printer-modes)): `PortClosed` (TCP refused on 8883) or `NoData` (connected, nothing readable) are
reported *as such* with advice, never as success. **Only if** your own printers show that symptom does a mode change become the recommendation:

| Change | What it does (per Bambu's wiki) | What you lose |
|---|---|---|
| LAN-only mode | printer stops using Bambu Cloud | Bambu Handy remote monitoring, cloud print sending, cloud-only features |
| Developer Mode (needs LAN-only first) | opens MQTT / FTP / live view without authorization checks; "will not allow the printer to be connected to Bambu Cloud" | everything above, plus you are responsible for network security |

This firmware never changes printer settings or firmware.

## 5. Telemetry fields used

Units and meanings below are from the sources; **the P2S layout in particular is unconfirmed** (see section 7).

| Field (under `print`) | Meaning / unit | Notes |
|---|---|---|
| `gcode_state` | `IDLE INIT SLICING PREPARE RUNNING PAUSE FINISH FAILED` | anything else is shown as "unknown state" with the raw text |
| `stg_cur` | stage id; `-1` / `255` = none | table in `pm_format.cpp`; unknown id -> "Stage N" |
| `mc_percent` | job progress 0-100 | used as given (never derived from layers); 100 is **not** treated as "finished" |
| `mc_remaining_time` | **minutes** | ha-bambulab converts it with `timedelta(minutes=...)`. 0 while running = "no estimate yet" |
| `layer_num`, `total_layer_num` | layers | |
| `nozzle_temper`, `nozzle_target_temper`, `bed_temper`, `bed_target_temper`, `chamber_temper` | degrees C | flat (older / A1 style) |
| `device.extruder.info[0].temp`, `device.bed.info.temp`, `device.ctc.info.temp` | packed: low 16 bits current, high 16 bits target, degrees C | newer firmware (ha-bambulab); preferred when both layouts are present |
| `spd_lvl` | 1 silent, 2 standard, 3 sport, 4 ludicrous | |
| `wifi_signal` | string like `"-53dBm"` | the **printer's** signal; the monitor's own is shown separately |
| `subtask_name`, `gcode_file`, `task_id`, `subtask_id`, `project_id` | job identity | `"0"`/empty are not identities |
| `print_error` | error code; **50348044 (0x0300400C) = cancelled by user** (ha-bambulab) | reset to 0 a few seconds later; other codes are shown as hex, not interpreted |
| `hms[]` | `{attr, code}` pairs; shown as `AAAA_BBBB_CCCC_DDDD` | count + first four shown in Details only |
| `ams.tray_now` | `255` none, `254` external spool, else `unit*4 + tray` | |
| `ams.ams[].humidity` | **category 1-5, not a percentage** | `humidity_raw` (newer firmware) is a percentage; the two are never mixed |
| `ams.ams[].tray[]` | `tray_type`, `tray_color` (`RRGGBBAA`), `remain` (-1 = unknown, e.g. non-RFID spool) | `remain` is shown as "~NN %", never as a weight. A slot that a full report lists with only its `id` counts as empty |
| `vt_tray` | external spool | |

Capability map (`printer_view.cpp`, from ha-bambulab `models.py`): chamber temperature **P2S yes, A1 no**; AMS family P2S, AMS Lite A1. An absent
chamber value is "unknown", never 0 C, and the A1 never shows one even if a payload contains `chamber_temper`.

## 6. TLS trust

The printers use certificates issued by Bambu's private CAs; there is no public CA path.

* Default (`CaChain`): the chain must end in one of **six embedded Bambu CA certificates** *and* the certificate's common name must equal the
  printer's serial number. SHA-256 of each DER certificate:

  | # | Subject | Issuer | Valid | SHA-256 (DER) |
  |---|---|---|---|---|
  | 1 | BBL CA2 RSA | self | 2025 - 2050 | `e98f19578b3f124ace6b8a247ffeda52dc99c89fd4e7d20c82829977b7f33502` |
  | 2 | BBL CA2 ECC | self | 2025 - 2050 | `1f99d846718c8d333ac319cb8e70919ab63236090fbadde909ba4a6f0867a683` |
  | 3 | BBL CA2 RSA | BBL CA | 2025 - 2035 | `3d13019b45a4fa8a6cb8dc0fd7becbb19bb2bf0c2fcb9434a9345fa58680da0b` |
  | 4 | BBL CA2 ECC | BBL CA | 2025 - 2035 | `e898483224f9092f575d627433bb21ed9d125a77e3635b0da6fc18fe850a02d7` |
  | 5 | BBL CA | self | 2022 - 2032 | `030bca81cece18b7eff3cfd2b75d09d3efca893bc069609e37fa04257fe4d840` |
  | 6 | BBL Device CA N7-V2 | BBL CA2 RSA | 2025-06-26 - 2040 | `6a854d546ed6e3ce7a2112657e53f4555374413e6f5cb55f995d1ddd7c06dc69` |

  Certificates 1-5 are identical in Bambu Studio's `printer.cer` and in ha-bambulab's `bambu.cert`; 6 comes from ha-bambulab's
  `bambu_p2s_250626.cert` (checked 2026-10-19 by hashing the three files in a browser and the embedded copy in PowerShell).
* **Not recorded:** which intermediate signs an **A1** certificate and whether the A1 sends it in the handshake. If verification fails, the
  firmware reports `TlsVerify`, prints the verdict flags, the presented chain length, the issuer name and a (masked) fingerprint. The
  documented fall-back is **pinning**: put the leaf certificate's SHA-256 fingerprint (`p` on the serial console) into `PM_A1_TLS_PIN_SHA256`.
* **Name check.** The printers are reached by IP address, and a Bambu certificate's name is the printer's serial number, so mbedTLS's own "name equals the host" test can never
  succeed. The firmware still has to *set* a TLS hostname (this core's esp-tls documents that skipping it also disables SNI, and mbedTLS then refuses to verify at all:
  `MBEDTLS_ERR_SSL_CERTIFICATE_VERIFICATION_WITHOUT_HOSTNAME`, because `CONFIG_MBEDTLS_ALLOW_WEAK_CERTIFICATE_VERIFICATION` is off), so it sets the hostname to the printer's address
  and replaces the library's name verdict by "certificate name == this printer's serial" in the verify callback (`tls_trust.cpp`). `PM_TLS_CN_VIA_HOSTNAME 1` instead sends the serial as
  the TLS server name and lets mbedTLS match it.
* **Certificate validity dates are not checked.** The prebuilt Arduino-ESP32 3.3.12 libraries are built without `MBEDTLS_HAVE_TIME_DATE`
  (ESP-IDF default), so mbedTLS ignores "valid from / valid to". Chain and name checks are real; expiry is not. The firmware reports this on
  every boot, and it also means NTP is not needed for the TLS step. (If a future core enables it, the code waits for NTP first - `tlsChecksDates()`.)
* `PM_TLS_INSECURE_DIAGNOSTIC 1` disables identity checking completely, shows a red "TLS NOT CHECKED" badge on every screen, and exists only to
  separate "trust problem" from "network problem".

## 6b. Printer announcements (presence and current address) - *captured from the real P2S, 2026-10-31*

A switched-on printer sends an SSDP-style announcement to **UDP port 2021** about every **5 s** (6 messages in 30 s, captured on the PC from the P2S while it was printing).
Layout (serial, name and address replaced):

```
NOTIFY * HTTP/1.1
Host: 239.255.255.250:1990
Server: UPnP/1.0
Location: <printer IPv4 address>
NT: urn:bambulab-com:device:3dprinter:1
NTS: ssdp:alive
USN: <serial number>
Cache-Control: max-age=1800
DevModel.bambu.com: N7            (P2S)
DevName.bambu.com: <printer name>
DevConnect.bambu.com: cloud
DevBind.bambu.com: occupied
Devseclink.bambu.com: secure
DevInf.bambu.com: wlan0
DevVersion.bambu.com: <firmware>
DevCap.bambu.com: 1
```

The firmware (`announce.cpp`, `discovery.cpp`) only **listens** (UDP 2021 and the SSDP group 239.255.255.250:1990); it never sends a search. It uses `USN` to pick the printer, `Location`
(or the sender address) as the printer's current address, and the arrival itself as proof that the printer is switched on. The message is unauthenticated: the address is only used as a hint,
the TLS identity check still has to pass before the access code is sent, and with `PM_TLS_INSECURE_DIAGNOSTIC 1` announced addresses are ignored.
**Not recorded yet:** the A1's announcement (it was switched off during the capture). Bambu Studio discovers A1 printers the same way, but that is not a measurement.

## 7. Open questions that need a live capture

Send `d` and then `k` in the serial monitor. `k` prints the structure of the next message: field names, numbers and a few status words, with other text hidden. Read it before you share it.

1. Does the **P2S** report temperatures flat (`nozzle_temper`) or packed (`device.*`)? The parser handles both; a capture settles which is real.
2. Does the P2S push complete status regularly (X1-style) or only changes (P1-style)? Determines whether the 5-minute probe matters.
3. Do P2S / A1 answer `pushall` and `get_version` on their current firmware, and how large is a full snapshot (`largest message` in the report)?
4. Real reporting cadence while printing / idle (the 30 s / 330 s staleness thresholds are *chosen*, not measured).
5. Which CA signs the A1 certificate; is the chain presented?
6. Which printer modes and firmware versions allow local reading (section 4)?
7. AMS 2 Pro (P2S) and AMS Lite (A1) payload shapes, `humidity_raw` presence, external-spool encoding.
8. Does `mc_remaining_time` behave as minutes on both models (expected yes)?
