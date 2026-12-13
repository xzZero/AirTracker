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

### 5.1 Connect the board

The dev kits have two USB-C ports. Either one can flash and show the log:

| Port label | Shows in Device Manager as | Notes |
|---|---|---|
| **UART** | `USB-Enhanced-SERIAL CH343 (COMx)` | Separate USB chip. Stays connected while the ESP32 deep-sleeps. Best for watching logs. |
| **USB** | `USB Serial Device (COMx)` | The ESP32's own USB. Disappears from Windows while the chip deep-sleeps and comes back on each wake. |

1. Plug the board **straight into the PC** with a data cable. Some hubs and many
   "charging" cables power the board (LED on) but carry no data.
2. Open Device Manager, expand **Ports (COM & LPT)** and note the COM number. Ignore the
   `Standard Serial over Bluetooth link` entries.
3. Nothing new appears? Check in this order: another cable, another PC port, no hub. If
   the UART port shows as an unknown device, install the WCH CH343 driver.

From Git Bash you can also list the ports:

```bash
powershell -NoProfile -Command "[System.IO.Ports.SerialPort]::GetPortNames()"
```

### 5.2 Flash

```bash
tools/idf-flash.sh c6 COM13            # flash only
tools/idf-flash.sh c6 COM13 monitor    # flash, then show the live log (exit: Ctrl+])
tools/idf-flash.sh s3 COM8             # the S3 image
```

A good flash ends with three `Hash of data verified.` lines and
`Hard resetting via RTS pin...`. The board then boots the new image by itself.

What it writes: bootloader at `0x0`, partition table at `0x8000`, OTA data at `0xf000`, the
app at `0x20000`. Settings in NVS are **not** erased, so the node keeps its Wi-Fi and name.

### 5.3 When flashing fails

| Message | Cause and fix |
|---|---|
| `Could not open COM13, the port is busy or doesn't exist` | Wrong number, board unplugged, or another program (a serial monitor, the VS Code ESP-IDF monitor, Arduino IDE) holds the port. Close it and retry. |
| `Failed to connect to ESP32-C6: No serial data received` | Chip did not enter download mode. Hold **BOOT**, tap **RESET**, release **BOOT**, retry. |
| Port vanishes in the middle of flashing | Loose cable or hub. Plug straight into the PC. On the **USB** port this also happens if the chip goes to deep sleep; use download mode (above) or the **UART** port. |
| `A fatal error occurred: ... chip is ESP32-S3` (or C6) | Wrong target: flash `s3` images to the S3 and `c6` images to the C6. |
| `Detected size(8192k) larger than the size in the binary image header(4096k)` | Harmless warning. The firmware uses the first 4 MB on purpose. |

### 5.4 Wipe the board completely

Only if the node behaves strangely after many experiments. This deletes the stored settings,
the queued samples and the OTA state. Run it in an **ESP-IDF terminal** (VS Code: command
palette, `ESP-IDF: Open ESP-IDF Terminal`) from the repo root:

```bat
idf.py -C firmware -B firmware/build-c6 -DSDKCONFIG=sdkconfig.esp32c6 -p COM13 erase-flash
```

Then flash again (5.2). Without `config.json` values the node starts the setup portal. The
setup page's **Factory reset** button is the gentler option: it erases only the settings.

## 6. First boot

- Config complete: the node joins Wi-Fi, reads the sensor and uploads every
  `upload_interval_s`. The log shows `applied embedded config.json` once.
- Wi-Fi, URL or token missing: the node opens the access point `AirTracker-XXXX`. Join it
  from a phone; the setup page opens (or browse to `http://192.168.4.1`). Pick your network
  from the scanned list, enter the password, **Save**. The node restarts and joins Wi-Fi.
- The access point closes after 10 minutes. The node then keeps sampling to its buffer but
  cannot upload. Press **RESET** to reopen the access point.
- To reopen the setup page later on a configured node: fit the setup jumper (C6 GPIO2,
  S3 GPIO4, to GND) and press reset. Remove the jumper afterwards.

## 7. Debugging

### 7.1 Read the log

The firmware writes the same log to both USB ports at 115200 baud. Use the **UART** port to
follow a node across deep sleeps; the **USB** port drops out on every sleep.

Interactive (decodes crash addresses, keys: Ctrl+] exit, Ctrl+T Ctrl+R reset the chip):

```bash
tools/idf-flash.sh c6 COM13 monitor
```

Or, in an ESP-IDF terminal, monitor without flashing:

```bat
idf.py -C firmware -B firmware/build-c6 -DSDKCONFIG=sdkconfig.esp32c6 -p COM13 monitor
```

Non-interactive capture to a file (handy for long runs or sharing):

```bash
tools/serial-log.sh COM13 120 reset > logs/c6.log   # reset, then record 120 s
tools/serial-log.sh COM13 600 > logs/c6.log         # record 10 min, no reset
```

`logs/` is gitignored. Before sharing a log, check it: it shows the Wi-Fi name and the node
ID, but never the password or token.

### 7.2 A healthy cycle

Each line starts with a level (`I` info, `W` warning, `E` error), the time in ms since wake,
and a tag (`main`, `net`, `portal`, `ota`).

Power-on or reset:

```
I (312) main: boot c6-477d5c fw 1.0.0
I (330) main: applied embedded config.json        <- only once per changed config.json
I (420) main: sample t=22.41 h=48.30 p=1009.12 (buffered 1)
I (425) main: sleep 59575 ms
```

Wake with an upload due (every `upload_interval_s`):

```
I (95) main: sample t=22.43 h=48.20 p=1009.10 (buffered 5)
I (1480) net: connected, rssi -58, ch 6
I (3900) main: uploaded 5 samples
I (3910) main: sleep 56090 ms
```

Wakes in between only sample and go back to sleep within about 100 ms. The node ID
(`c6-477d5c`) is the chip type plus the end of its MAC; the dashboard shows the same ID.

### 7.3 Messages and what to do

Setup portal:

| Log | Meaning | Action |
|---|---|---|
| `setup portal (not configured)` | Wi-Fi, URL or token missing or URL not `https://`. | Use the setup page, or fill in `config.json` and reflash. |
| `setup portal (jumper)` | Jumper fitted at reset. | Remove the jumper when done. |
| `AP AirTracker-XXXX up, timeout 600 s` | Access point running. | Join it from a phone. |
| `timeout, closing portal` | 10 minutes without saving. | Press RESET to reopen. |
| `wifi AP start: ...` / `httpd start failed` | Portal could not start. | Reset; if it repeats, wipe (5.4) and reflash. |

Wi-Fi and upload:

| Log | Meaning | Action |
|---|---|---|
| `cached BSSID failed, full scan` | Router changed channel or AP. Normal after router restarts. | None. |
| `connect to '<ssid>' timed out` / `wifi connect failed` | Wrong password, 5 GHz-only network, or weak signal. The ESP32 needs **2.4 GHz**. | Check SSID and password on the setup page; move the node closer. |
| `connected, rssi -85 ...` or lower | Very weak signal; uploads take longer and use more power. | Move the node or the router. Better than -75 is good. |
| `upload failed: ESP_ERR_HTTP_CONNECT status=0` | No internet or DNS from the router. | Check the router. |
| `upload failed: ... status=404` | Wrong `script_url`, or the deployment was deleted. | Use the **ingest** URL ending in `/exec`. |
| `server rejected upload: auth` | Token wrong. | Copy the token again from the `config` tab. |
| `server rejected upload: bad_request` | Payload not understood; the script and firmware versions do not match. | Redeploy the Apps Script (new version) and update the firmware. |
| `uploaded N samples` | Success. | None. |

After a failed upload the node keeps the samples (C6: up to 800, S3: up to 400) and retries
later: after 1x, 2x, 4x... `upload_interval_s`, at most every hour. The first good upload
sends the whole backlog, and the server drops duplicates.

Sensor:

| Log | Meaning | Action |
|---|---|---|
| `sensor missing` | No BME280 at 0x76 or 0x77. The node still uploads a heartbeat; the dashboard shows "sensor missing". | Check wiring: SDA/SCL pins (see [../README.md](../README.md)), 3V3, GND. On the SparkFun board, `DA`=SDA, `CL`=SCL. |
| `sample` values freeze or jump | The glitch filter dropped readings (range, jump, stuck sensor). The node tile on the dashboard counts them as `glitches`. | Check for a loose wire or the sensor near a heat source. |

Firmware update (OTA):

| Log | Meaning | Action |
|---|---|---|
| `OTA from <url>` then `downloaded N bytes`, `OTA written, restarting` | Update installing. | Wait. |
| `new firmware verified` | New image uploaded once and is now permanent. | None. |
| `SHA-256 mismatch` | The file at the URL is not the one whose hash was entered. | Recompute: `sha256sum firmware/build-c6/airtracker.bin`. |
| `download HTTP 404` (or other code) | URL wrong, or the LAN server is not running. | Check the URL in a browser on the same Wi-Fi. |
| `new firmware failed verification, restarting to roll back` | New image could not upload after 3 tries. The old image comes back. | Read the log of the new image before it rolled back. |

Crashes and resets:

| Log | Meaning | Action |
|---|---|---|
| `cycle watchdog expired` | One wake took too long (sampling over 5 s or upload over 30 s). The node sleeps and tries again. | If it repeats: weak Wi-Fi or a slow server. |
| `Guru Meditation Error` + `Backtrace:` | Crash. | Capture with `idf-flash.sh ... monitor` (decodes the backtrace), or decode by hand (7.4). |
| `rst:0xf (BROWNOUT_RST)` | Supply voltage dipped, usually during Wi-Fi. | Use a better USB adapter or cable. |

### 7.4 Decode a crash by hand

Copy the hex addresses after `Backtrace:` or `MEPC`, then in an ESP-IDF terminal:

```bat
riscv32-esp-elf-addr2line -pfiaC -e firmware/build-c6/airtracker.elf 0x42001234 0x42005678
xtensa-esp32s3-elf-addr2line -pfiaC -e firmware/build-s3/airtracker.elf 0x42001234
```

The `.elf` must come from the same build that is on the board.

### 7.5 More detailed logs

Default level is Info. For Debug, in an ESP-IDF terminal from the repo root:

```bat
idf.py -C firmware -B firmware/build-c6 -DSDKCONFIG=sdkconfig.esp32c6 menuconfig
```

Go to **Component config > Log output > Default log verbosity**, pick **Debug**, save (`S`),
quit (`Q`), then build and flash as usual. Set it back to **Info** afterwards: extra logging
keeps the chip awake longer and costs power.

### 7.6 Check the server side

- Apps Script editor, **Executions** (left menu): every upload is listed with its result.
  An error there with a stack trace points to the script, not the node.
- Sheet tab `raw`: newest rows are at the bottom; `nodes` shows last-seen per node.

## Changing the config later

Settings live in the node's flash (NVS). A rebuilt image applies `config.json` once, the
first time it boots with a changed file. Empty fields (`""`) never overwrite stored values,
so Wi-Fi chosen in the portal survives a rebuild with empty Wi-Fi fields. To start clean,
use **Factory reset** on the setup page.

## Updating without a cable

See "Firmware update (OTA)" in [../README.md](../README.md).
