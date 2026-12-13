# AirTracker

Low-power indoor air monitor: ESP32-C6 or ESP32-S3 nodes with a BME280 sensor measure
temperature, humidity and pressure, deep-sleep between readings, and upload to a Google
Sheet through Google Apps Script. A private Apps Script dashboard charts current values and
years of history.

**No binaries are published.** Build the firmware yourself with your own credentials.

## Screenshots

Dashboard, last 24 hours (demo data):

![Dashboard, 24 hours](images/dashboard.png)

Dashboard, two years at daily detail with min-max bands:

![Dashboard, two years](images/dashboard-history.png)

Setup page served by the node over its own Wi-Fi access point:

<img src="images/portal.png" alt="Setup portal" width="320">

## Hardware

| Signal | ESP32-C6 | ESP32-S3 |
|---|---|---|
| BME280 SDA | GPIO6 | GPIO8 |
| BME280 SCL | GPIO7 | GPIO9 |
| BME280 VCC / GND | 3V3 / GND | 3V3 / GND |
| Setup jumper (to GND at reset) | GPIO2 | GPIO4 |

BME280 address 0x77 or 0x76 (auto-detected). 3.3 V only.

## Setup

1. Backend: follow [apps-script/README.md](apps-script/README.md). You get an ingest URL and
   a token.
2. Firmware config: copy `firmware/config.example.json` to `firmware/config.json` and fill in
   Wi-Fi, the ingest URL and the token. `config.json` is gitignored.
3. Build tools: install ESP-IDF v5.2.1, copy `tools/build.local.env.example` to
   `tools/build.local.env` and set the paths.
4. Build and flash (full guide: [firmware/README.md](firmware/README.md)):
   ```bash
   tools/idf-build.sh c6          # or s3
   tools/idf-flash.sh c6 COM5     # add "monitor" to watch the log
   ```

Without `config.json`, or with the setup jumper fitted at reset, the node opens a Wi-Fi
access point `AirTracker-XXXX` with a setup page (settings, restart, upload now, turn off,
factory reset, firmware update).

## Firmware update (OTA)

- Portal: jumper + reset, open the setup page, upload the `.bin` or give a URL.
- Remote: `tools/serve-ota.sh c6` serves the image on your LAN and prints URL + SHA-256;
  enter both in the dashboard admin panel. The node updates at its next upload and rolls
  back automatically if the new image cannot upload.

## Tests

```bash
node --test apps-script/test/*.test.mjs   # backend logic
tools/idf-build.sh test            # on-device unit tests (ESP32-C6)
tools/idf-flash.sh test COM5 monitor
```

## License

MIT
