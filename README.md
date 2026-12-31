# ESP32 Bambu Printer Monitor

[![Firmware and tests](https://github.com/alessandrohalabi113-dotcom/ESP32-Bambu-Printer-Monitor/actions/workflows/check.yml/badge.svg)](https://github.com/alessandrohalabi113-dotcom/ESP32-Bambu-Printer-Monitor/actions/workflows/check.yml)
[![Latest release](https://img.shields.io/github/v/release/alessandrohalabi113-dotcom/ESP32-Bambu-Printer-Monitor?include_prereleases&label=release&color=156082)](https://github.com/alessandrohalabi113-dotcom/ESP32-Bambu-Printer-Monitor/releases)
![Board: ESP32-S3](https://img.shields.io/badge/board-ESP32--S3-00695c)
[![MIT license](https://img.shields.io/badge/license-MIT-555)](LICENSE)

A small touchscreen for your desk that shows how a Bambu Lab P2S and A1 are doing, over your own Wi-Fi.

[Build it](#build-your-own) · [Settings](docs/CONFIGURATION.md) · [Troubleshooting](docs/TROUBLESHOOTING.md) · [Roadmap](ROADMAP.md) · [Contributing](CONTRIBUTING.md)

| P2S | A1 |
| --- | --- |
| ![P2S page: 64% done, 1 hour 23 minutes left](docs/screens/p2s_printing.png) | ![A1 page: 23% done, 3 hours 34 minutes left](docs/screens/a1_printing.png) |

I built this because I wanted to glance over at my desk and see how my P2S and A1 were doing without having to pull out my phone every time.

The monitor keeps both printers connected at once and gives each one the full 2.8-inch screen. Swipe or tap to switch. Once flashed, it runs on its own: no PC, no cloud login, no extra server.

**It only reads.** It cannot start, pause, stop or change a print.

## What it shows

- Progress, time left, finish time, current layer, and nozzle and bed temperatures.
- What the printer is doing: heating, printing, paused, done, or waiting for you, for example because the filament ran out.
- A banner when the printer you are *not* looking at finishes or needs attention.
- A Details page with filament slots, humidity, error codes and connection diagnostics.
- Whether a printer is switched off, unreachable or refusing the connection. Old readings are marked as old.

If your router gives a printer a new IP address, the monitor finds it again by itself.

<details>
<summary>More screens</summary>

| Heating up | Done |
| --- | --- |
| ![Heating the bed](docs/screens/heating.png) | ![Finished print](docs/screens/done.png) |

| Needs attention | Switched off |
| --- | --- |
| ![Filament ran out](docs/screens/attention.png) | ![Printer switched off](docs/screens/off.png) |

| Banner for the other printer | Details |
| --- | --- |
| ![Banner: the A1 has finished](docs/screens/banner.png) | ![Details page](docs/screens/details.png) |

</details>

The pictures are drawn by the firmware's own screen code with invented data.

## Hardware compatibility

| Hardware | Verified | Still to check |
| --- | --- | --- |
| Waveshare ESP32-S3-Touch-LCD-2.8 V2 | Display, touch and Wi-Fi | Extended uptime |
| Bambu Lab P2S | Live reports and rediscovery after an IP change | Full print cycle |
| Bambu Lab A1 | Live reports | Full print cycle and reconnect after power-off |
| Other printers or display revisions | Untested | Compatibility unknown |

These checks were made with earlier versions. Version 0.4.0 has not been checked on hardware yet. If you try something from the last column, please [report what you saw](https://github.com/alessandrohalabi113-dotcom/ESP32-Bambu-Printer-Monitor/issues/new/choose).

## Build your own

You need:

- a Waveshare ESP32-S3-Touch-LCD-2.8, version **V2** (ST7789 display, CST3530 touch);
- a USB data cable;
- a 2.4 GHz Wi-Fi network from which the printers can be reached.

### 1. Install the tools

In [Arduino IDE 2](https://www.arduino.cc/en/software), install these versions:

| What | Where | Version |
| --- | --- | --- |
| esp32 by Espressif Systems | Boards Manager | 3.3.12 |
| lvgl | Library Manager | 8.3.10 |
| ArduinoJson | Library Manager | 7.4.3 |

Then copy `libraries_extra/lv_conf.h` into your Arduino `libraries` folder, *next to* the `lvgl` folder and not inside it. If you already have an `lv_conf.h` there, keep a copy of it.

### 2. Try the demo

1. In the `printer_monitor` folder, copy `monitor_config.example.h` and name the copy `monitor_config.h`.
2. In the copy, set `PM_DEMO` to `1`.
3. Open `printer_monitor.ino`, choose the settings below under **Tools**, select the USB port and click **Upload**. This replaces the firmware on the board.

| Setting | Value |
| --- | --- |
| Board | ESP32S3 Dev Module |
| USB CDC On Boot | Enabled |
| Flash Size | 16MB (128Mb) |
| Partition Scheme | Huge APP (3MB No OTA/1MB SPIFFS) |
| PSRAM | **OPI PSRAM** |
| Flash Mode | QIO 80MHz |
| Upload Speed | 921600, or 460800 if uploading fails |

You should now see invented prints with a "DEMO DATA" badge. Do not skip OPI PSRAM: the two secure printer connections do not fit in memory without it.

### 3. Connect your printers

1. In `monitor_config.h`, set `PM_DEMO` back to `0`.
2. Enter your Wi-Fi name and password, and the IP address, serial number and access code of each printer. The [settings guide](docs/CONFIGURATION.md) says where to find them.
3. Set your time zone. Without it, finish times are shown for UTC+4.
4. Upload again.

> [!IMPORTANT]
> `monitor_config.h` and the compiled firmware contain your Wi-Fi password and access codes. Never share either of them.

## Troubleshooting

Look up the text on the screen in the [troubleshooting guide](docs/TROUBLESHOOTING.md) before you change anything on the printer. **NOT SET UP** means that a setting is missing or invalid. **LOW MEMORY** almost always means that OPI PSRAM is not selected.

## How it works

Each printer has its own encrypted MQTT connection on the local network. The monitor checks that the printer's certificate comes from Bambu Lab and carries the right serial number before it sends the access code. It sends exactly two kinds of request, both read-only: "send your status" and "send your firmware version".

- [Architecture](docs/ARCHITECTURE.md): modules, tasks and design rules
- [Protocol notes](docs/PROTOCOL.md): what the printers send, with sources and open questions
- [Firmware history](CHANGELOG.md)

## Development

The logic is separate from the hardware code, so most of it is tested on a PC with invented printer reports:

```powershell
.\test\run_tests.ps1 -Compiler g++
```

The same screen code also runs on a PC and draws the pictures above. [CONTRIBUTING.md](CONTRIBUTING.md) explains both.

## Credits

Built by [@alessandrohalabi113-dotcom](https://github.com/alessandrohalabi113-dotcom), with [Claude](https://claude.com/claude-code) as co-author since version 0.4.0.

This project would not exist without the people who documented the printers' local interface, above all [ha-bambulab](https://github.com/greghesp/ha-bambulab) and [OpenBambuAPI](https://github.com/Doridian/OpenBambuAPI). It uses [LVGL](https://lvgl.io), [ArduinoJson](https://arduinojson.org) and [Arduino-ESP32](https://github.com/espressif/arduino-esp32).

## License

[MIT](LICENSE). Libraries, fonts and certificates keep their own terms: see [third-party notices](THIRD_PARTY_NOTICES.md).

This is an independent project. It is not affiliated with or endorsed by Bambu Lab.
