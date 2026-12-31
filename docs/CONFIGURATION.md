# Settings

All settings live in one file that you create yourself: `printer_monitor/monitor_config.h`, a copy of `monitor_config.example.h`. They are compiled into the firmware, so **upload again after every change**.

The file is listed in `.gitignore`. Keep it private, and treat the compiled firmware the same way: it contains your passwords too.

## Wi-Fi

| Setting | Value |
| --- | --- |
| `PM_WIFI_SSID` | The name of your 2.4 GHz network. The ESP32-S3 cannot use 5 GHz. |
| `PM_WIFI_PASSWORD` | Its password. |

The monitor and the printers must be able to reach each other. Guest networks often prevent that.

## Printers

Page 1 is made for a P2S and page 2 for an A1. Each printer has the same settings, starting with `PM_P2S_` or `PM_A1_`.

| Setting | Value |
| --- | --- |
| `..._NAME` | The name on the screen, up to 12 characters. |
| `..._HOST` | The printer's IP address, for example `192.168.1.50`. |
| `..._SERIAL` | The 15-character serial number. The name that starts with `3DP-` is something else. |
| `..._ACCESS_CODE` | The 8-character LAN access code. |
| `..._TLS_PIN_SHA256` | Leave this empty. See [Certificates](TROUBLESHOOTING.md#certificates). |

You find all of them on the printer's own screen, in its settings: the IP address and the access code with the network or LAN settings, the serial number with the device information. The exact menu differs between models and firmware versions.

If you can, reserve a fixed IP address for each printer in your router. The monitor also follows a printer to a new address when it hears the printer announce itself on the network.

The access code changes when it is refreshed on the printer. Update it here when that happens.

## Time zone

`PM_TIMEZONE` decides which clock the finish times use. It takes a POSIX time zone text, in which **the sign is reversed**: UTC+4 is written with `-4`.

| Place | Value |
| --- | --- |
| Dubai (default) | `"GST-4"` |
| UTC | `"UTC0"` |
| London | `"GMT0BST,M3.5.0/1,M10.5.0"` |
| Paris, Berlin, Rome, Madrid | `"CET-1CEST,M3.5.0,M10.5.0/3"` |
| India | `"IST-5:30"` |
| New York | `"EST5EDT,M3.2.0,M11.1.0"` |
| Los Angeles | `"PST8PDT,M3.2.0,M11.1.0"` |

The part after the first comma describes when daylight saving starts and ends. The Details page shows the offset in use, for example "UTC+4", in the row **Clock**.

## Screen

| Setting | Default | Meaning |
| --- | --- | --- |
| `PM_SCREEN_FLIP` | `0` | `1` turns the picture by 180 degrees. |
| `PM_BRIGHTNESS_PCT` | `80` | Brightness in percent. |
| `PM_DIM_AFTER_S` | `0` | Dim after this many seconds without a touch. `0` means never. The first touch then only wakes the screen. |
| `PM_DIM_LEVEL_PCT` | `12` | Brightness while dimmed. |

The last three are not in the example file. Add a line such as `#define PM_DIM_AFTER_S 300` to use them.

## Modes

| Setting | Default | Meaning |
| --- | --- | --- |
| `PM_DEMO` | `0` | `1` shows invented data without using Wi-Fi or the printers. |
| `PM_DIAG` | `0` | `1` also writes regular status lines to the serial monitor. |

## Rarely needed

| Setting | Default | Meaning |
| --- | --- | --- |
| `PM_NTP_SERVER_1` to `_3` | public servers | Where the time comes from. |
| `PM_TLS_CN_VIA_HOSTNAME` | `0` | An alternative way to check the printer's certificate name. |
| `PM_TLS_ALLOW_UNSYNCED_CLOCK` | `0` | Has no effect with the documented version of the ESP32 core. |
| `PM_TLS_INSECURE_DIAGNOSTIC` | `0` | `1` turns off the identity check of the printers. For a short test only: your access code could then go to another device. |

Timings and memory limits are in [`pm_tunables.h`](../printer_monitor/pm_tunables.h), each with an explanation. You can override them in `monitor_config.h` too.
