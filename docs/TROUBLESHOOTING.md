# Troubleshooting

Change one thing at a time, and upload again after every change to `monitor_config.h`.

The Details page usually says more than the main page. For the full picture, open the Serial Monitor at 115200 baud and send `d`. The report hides passwords, access codes, serial numbers and most of each address.

- [What the screen says](#what-the-screen-says)
- [Printer modes](#printer-modes)
- [Certificates](#certificates)
- [Finish time](#finish-time)
- [Colours and orientation](#colours-and-orientation)
- [Touch](#touch)
- [Memory](#memory)
- [Building and uploading](#building-and-uploading)
- [Serial console](#serial-console)

## What the screen says

| Text | Meaning | What to do |
| --- | --- | --- |
| **NOT SET UP** | A setting is missing or invalid. | The page names it. See the [settings guide](CONFIGURATION.md). |
| **NO WI-FI** | The monitor is not on your Wi-Fi. | Check the name and password. The network must be 2.4 GHz. |
| **CONNECTING**, **SYNCING**, **WAITING** | Normal for a few seconds after start-up. | If it stays, check the row "Transport" in Details. |
| **OFF** | The printer cannot be reached and has not announced itself on the network for at least 30 seconds. | Turn the printer on. If it *is* on, your network blocks the announcements; guest Wi-Fi often does. |
| **UNREACHABLE** | Nothing answers at the printer's address. | Compare the IP address with the one on the printer. Details says if it belongs to another network. |
| **REFUSED** | The printer answers but does not accept the connection. | See [Printer modes](#printer-modes). |
| **ACCESS CODE** | The printer rejected the access code. | Enter the current code. It changes when it is refreshed on the printer. |
| **TLS ERROR** | The printer's identity could not be confirmed. | See [Certificates](#certificates). |
| **NO DATA** | Connected, but no status arrives. | Check the serial number first. The monitor reconnects by itself after 11 minutes. See also [Printer modes](#printer-modes). |
| **LOW MEMORY** | Not enough memory for a secure connection. | See [Memory](#memory). |
| Grey page, **Stale** or **Reconnecting** | The readings are old. | Usually passes by itself. If not, treat it like UNREACHABLE. |
| **DEMO DATA** badge | This is a demo build. | Set `PM_DEMO` to `0` and upload again. |
| **TLS NOT CHECKED** badge | The identity check is switched off. | Set `PM_TLS_INSECURE_DIAGNOSTIC` to `0` and upload again. |

## Printer modes

Reading the status should not need any special mode. Bambu Lab says its authorization rules apply to commands, not to status messages, and this monitor sends no commands.

Still, printers and firmware versions differ. If a page keeps saying **REFUSED** or **NO DATA** although the address, serial number and access code are right:

1. Update nothing yet. Note the printer model and its firmware version.
2. Look in the printer's network settings for an option about local or LAN access.
3. Consider LAN-only mode last. The printer then stops using Bambu Cloud, so you lose remote monitoring in Bambu Handy and printing through the cloud.

Please [report what you found](https://github.com/alessandrohalabi113-dotcom/ESP32-Bambu-Printer-Monitor/issues/new/choose), because this is one of the open questions. The [protocol notes](PROTOCOL.md) have the background.

## Certificates

Before the monitor sends the access code, it checks that the printer's certificate was issued by Bambu Lab and carries the serial number from your settings.

1. **Check the serial number.** A wrong character gives "name mismatch".
2. **Send `d` in the serial console** and read the TLS lines. They show who issued the certificate and what did not match.
3. **If the serial number is right and the issuer is unknown**, your printer uses a certificate this firmware does not know yet. Please report the model and the issuer name.
4. **As a workaround, pin the certificate.** Send `p` to see the fingerprint and paste it into `PM_P2S_TLS_PIN_SHA256` or `PM_A1_TLS_PIN_SHA256`. The monitor then accepts exactly this certificate. Do this only on a network you trust, and keep the fingerprint private.

Do not leave `PM_TLS_INSECURE_DIAGNOSTIC` switched on. The access code could then be sent to a device that pretends to be your printer.

## Finish time

- **No finish time:** the monitor has not received the time from the internet yet, or the last report is old. "Clock" in Details shows which.
- **Wrong by whole hours:** set `PM_TIMEZONE`. The sign is reversed, so UTC+4 is written `-4`. See [Time zone](CONFIGURATION.md#time-zone).

The time left comes from the printer and is not counted down by the monitor.

## Colours and orientation

Send `c` in the serial console. The screen should turn red, green, blue, white and black, in this order. If it does not, change `printer_monitor/board_config.h`:

| What you see | Setting |
| --- | --- |
| Colours look like a photo negative | `LCD_INVERT_COLORS` to `0` |
| Red and blue are swapped | `LCD_BGR_ORDER` to `1` |
| The picture is mirrored | `LCD_MIRROR_X` or `LCD_MIRROR_Y` to `1` |

If the picture is only upside down, set `PM_SCREEN_FLIP` to `1` in `monitor_config.h`.

If the screen stays black, check that your board is version **V2**. Other versions use different parts.

## Touch

To calibrate the touch panel, restart the board and press the **BOOT** button right after it starts. Do not hold it while plugging in, or the board waits for an upload instead. The colour test comes first, then tap the four crosses.

`C` in the serial console deletes the stored calibration and restarts the board.

## Memory

Two secure connections do not fit in the internal memory. In the Arduino IDE, set **Tools > PSRAM** to **OPI PSRAM** and upload again. The row "Memory" in Details should then say "PSRAM on".

## Building and uploading

| Problem | What to do |
| --- | --- |
| `lv_conf.h` is missing, or many errors from LVGL | Install LVGL 8.3.10, not version 9. Put `lv_conf.h` next to the `lvgl` folder. |
| The sketch is too big | Choose the partition scheme **Huge APP** and 16 MB of flash. |
| No USB port | Use a USB cable that carries data. Hold **BOOT**, press **RESET**, release **BOOT** and try again. |
| The upload breaks off | Set the upload speed to 460800. |

## Serial console

| Key | What it does |
| --- | --- |
| `d` | Status report without private data |
| `m` | Memory |
| `k` | Structure of the next message from each printer. It shows field names, numbers and a few status words, and hides other text. |
| `p` | Certificate fingerprints. **Keep these private.** |
| `c` | Colour test |
| `C` | Delete the touch calibration and restart |
| `r` | Restart |
| `h` | Help |

Still stuck? [Open a bug report](https://github.com/alessandrohalabi113-dotcom/ESP32-Bambu-Printer-Monitor/issues/new/choose) with the text on the screen and the last step that worked. Leave out credentials, serial numbers, network addresses, raw logs and binaries.
