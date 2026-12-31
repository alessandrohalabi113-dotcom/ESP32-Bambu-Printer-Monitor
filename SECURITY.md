# Security

## Reporting a problem

Please do not describe a security problem in a public issue. Use **Report a vulnerability** on the [Security page](https://github.com/alessandrohalabi113-dotcom/ESP32-Bambu-Printer-Monitor/security). If the button is not there, open an issue that only asks for a private way to get in touch.

Only the latest version receives fixes.

## What the monitor protects

- It confirms a printer's identity before it sends the access code: the certificate must come from Bambu Lab and carry the serial number from your settings.
- It sends two read-only requests and has no code that could control a printer.
- Serial reports hide passwords, access codes, serial numbers and most of each address. The command `p` shows certificate fingerprints in full.

## What it does not protect

- **The firmware contains your Wi-Fi password and access codes in readable form.** Anyone who has the board or the compiled file can read them. Before you give the board away, erase it: in the Arduino IDE, set **Tools > Erase All Flash Before Sketch Upload** to **Enabled** and upload the demo.
- **Expired certificates are accepted**, because the TLS library in the documented ESP32 core does not compare dates.
- With `PM_TLS_INSECURE_DIAGNOSTIC` set to `1`, nothing is checked. The screen then says "TLS NOT CHECKED".

If an access code or password has become public, change it on the printer or router. Deleting the file or the commit is not enough.
