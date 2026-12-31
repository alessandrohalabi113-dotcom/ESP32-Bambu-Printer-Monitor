# Third-party notices

The code of this project is under the [MIT License](LICENSE). It builds on the work below, which keeps its own terms.

## Used to build the firmware

These are downloaded by the Arduino IDE and are not part of this repository, but they are part of the compiled firmware.

| Project | License |
| --- | --- |
| [LVGL](https://github.com/lvgl/lvgl) 8.3.10 | MIT |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) 7.4.3 | MIT |
| [Arduino-ESP32](https://github.com/espressif/arduino-esp32) 3.3.12 | LGPL-2.1 |
| [ESP-IDF](https://github.com/espressif/esp-idf), included in Arduino-ESP32, with its own components | Mostly Apache-2.0 |
| Montserrat font, included in LVGL | SIL Open Font License 1.1 |
| Font Awesome symbols, included in LVGL | SIL Open Font License 1.1 |

## Included in this repository

- `printer_monitor/bambu_ca.cpp` contains public certificates of Bambu Lab, which are needed to recognise genuine printers. [Bambu Studio](https://github.com/bambulab/BambuStudio) and [ha-bambulab](https://github.com/greghesp/ha-bambulab) distribute the same certificates.
- The list of printing stages in `printer_monitor/pm_format.cpp` follows the numbering documented by [ha-bambulab](https://github.com/greghesp/ha-bambulab) (MIT), with different wording.

The [protocol notes](docs/PROTOCOL.md) list every source of information about the printers.

## Trademarks

Bambu Lab, P2S and A1 are names of their respective owner. This project is not affiliated with or endorsed by Bambu Lab.
