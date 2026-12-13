# Building and flashing the firmware

No binaries are published. Build your own image with your own `config.json`.

## 1. Install the tools (once)

- **ESP-IDF v5.2.1** (the VS Code ESP-IDF extension or the Espressif installer both work).
  Note three paths from the install:
  - `IDF_PATH`, the esp-idf folder, e.g. `C:\esp\esp-idf`
  - `IDF_TOOLS_PATH`, the tools folder, e.g. `C:\esp\tools`
  - the Python env, e.g. `C:\esp\tools\python_env\idf5.2_py3.11_env`
- **Git Bash** (comes with Git for Windows). All commands below run in Git Bash from the
  repo root.

## 2. Point the scripts at ESP-IDF (once)

```bash
cp tools/build.local.env.example tools/build.local.env
```

Edit `tools/build.local.env` and set `IDF_PATH`, `IDF_TOOLS_PATH` and `IDF_PYTHON_ENV` to the
paths above. Leave `LOCK_DIR` empty unless you share the PC with other builds. The file is
gitignored.

## 3. Create the node config

```bash
cp firmware/config.example.json firmware/config.json
```

| Key | Value |
|---|---|
| `wifi_ssid`, `wifi_password` | Your Wi-Fi. Leave both `""` to choose the network in the setup portal instead. |
| `script_url` | The **ingest** web app URL from [../apps-script/README.md](../apps-script/README.md), ending in `/exec`. |
| `token` | The token printed by `setup()`. Not the admin key. |
| `node_name` | Optional, e.g. `"Kitchen"`. Can be renamed later in the dashboard. |
| `sample_interval_s` | Seconds between readings, 10 to 3600. Default 60. |
| `upload_interval_s` | Seconds between uploads, at least the sample interval, at most 3600. Default 300. |

`config.json` is gitignored and is embedded into the image at build time. Keep it private:
anyone with the image file can read the token and the Wi-Fi password from it.

## 4. Build

```bash
tools/idf-build.sh c6     # ESP32-C6, output firmware/build-c6/airtracker.bin
tools/idf-build.sh s3     # ESP32-S3, output firmware/build-s3/airtracker.bin
```

The first build takes a few minutes; later builds only recompile what changed.

## 5. Flash

Find the board's COM port in Device Manager under **Ports (COM & LPT)**, then:

```bash
tools/idf-flash.sh c6 COM5            # flash only
tools/idf-flash.sh c6 COM5 monitor    # flash and show the log (exit with Ctrl+])
```

If flashing cannot connect, hold **BOOT**, tap **RESET**, release **BOOT**, and retry.

## 6. First boot

- Config complete: the node joins Wi-Fi, reads the sensor and uploads every
  `upload_interval_s`. The log shows `applied embedded config.json` once.
- Wi-Fi, URL or token missing: the node opens the access point `AirTracker-XXXX`. Join it
  from a phone; the setup page opens (or browse to `http://192.168.4.1`). Pick your network
  from the scanned list, enter the password, **Save**. The node restarts and joins Wi-Fi.
  The access point closes after 10 minutes; press reset to reopen it.
- To reopen the setup page later: fit the setup jumper (C6 GPIO2, S3 GPIO4, to GND) and
  press reset.

## Changing the config later

Settings live in the node's flash (NVS). A rebuilt image applies `config.json` once, the
first time it boots with a changed file. Empty fields (`""`) never overwrite stored values,
so Wi-Fi chosen in the portal survives a rebuild with empty Wi-Fi fields. To start clean,
use **Factory reset** on the setup page.

## Updating without a cable

See "Firmware update (OTA)" in [../README.md](../README.md).
