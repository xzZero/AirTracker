# AirTracker backend (Google Apps Script)

Nodes POST their samples to an Apps Script web app bound to a Google Sheet. The same script
serves a private dashboard.

| File | Role |
|---|---|
| `Logic.gs` | Pure functions (validation, dedupe, aggregation, status). Tested with Node. |
| `Code.gs` | `doPost` ingest, `doGet` dashboard, RPCs, hourly rollup, raw pruning, `setup()`. |
| `Dashboard.html` | The dashboard page (uPlot). |
| `appsscript.json` | Manifest: V8 runtime, web app settings. |

Sheet tabs (created by `setup()`): `raw`, `hourly`, `nodes`, `config`. Times are stored as
milliseconds since epoch. Do not rename tabs or change their header rows.

## 1. Create the Sheet and the script

1. Create a new Google Sheet (any name).
2. **Extensions → Apps Script**. This opens a script project bound to the Sheet.
3. **Project Settings** (gear icon): tick **Show "appsscript.json" manifest file in editor**.
   Set **Time zone** to yours too (used for daily buckets; it can be changed later in the
   dashboard admin panel).
4. Back in the **Editor**, create the files and paste the content from this folder:
   - `Code.gs`: replace the content of the default `Code.gs`.
   - `Logic.gs`: **+ → Script**, name it `Logic`.
   - `Dashboard.html`: **+ → HTML**, name it `Dashboard` (exactly; `doGet` loads it by name).
   - `appsscript.json`: replace its content, but keep your own `"timeZone"` value.
5. Save (Ctrl+S).

## 2. Run `setup()` once

1. In the toolbar, select the function `setup` and click **Run**.
2. Authorize: pick your account. Google shows "Google hasn't verified this app": click
   **Advanced → Go to (project name) (unsafe)** → **Allow**. It is your own script.
3. `setup()` creates the tabs, a random **token** and **admin key**, default settings
   (`raw_retention_days` 30, `timezone` from the project), and two triggers: `rollupHourly`
   every hour and `pruneRaw` daily around 03:00.
4. Read the token and admin key in the **Execution log** at the bottom of the editor (also
   under **Executions** in the left menu), or in the `config` tab of the Sheet.

Running `setup()` again is safe: it keeps the existing token and admin key and re-creates the
triggers.

Keep the token and the admin key private. The token lets anyone write data; the admin key
allows deleting data and starting firmware updates.

## 3. Deployment 1: ingest (for the nodes)

1. **Deploy → New deployment**, type (gear) **Web app**.
2. Description `ingest`, **Execute as: Me**, **Who has access: Anyone**.
3. **Deploy** and copy the **Web app URL**. It ends in `/exec` (not `/dev`).
4. Put this URL in `firmware/config.json` as `script_url`, and the token as `token`.

Anyone with this URL can reach the script, but without the token every POST gets
`{"ok":false,"error":"auth"}`, and the dashboard and its data are refused ("Not authorized").

## 4. Deployment 2: dashboard (for you)

1. **Deploy → New deployment**, **Web app** again.
2. Description `dashboard`, **Execute as: Me**, **Who has access: Only myself**.
3. **Deploy**, open the URL (ends in `/exec`) and bookmark it.
4. The admin panel asks for the admin key (kept for the browser session only).

## 5. After editing any file: redeploy both

A deployment runs a frozen version of the code. After each change:

1. **Deploy → Manage deployments**.
2. Select `ingest`, click the pencil (**Edit**), **Version: New version**, **Deploy**.
3. Do the same for `dashboard`.

The URLs stay the same, so the nodes need no change.

## 6. Firmware update over the air (OTA)

1. Build the new firmware, then on a PC in the same LAN run `tools/serve-ota.sh c6` (or
   `s3`). It prints the image URL and its SHA-256. Any HTTPS link to the `.bin` works too.
2. In the dashboard admin panel, pick the node, paste the URL and SHA-256 (required for
   `http://`, optional for `https://`), and click **Request**. The node state shows
   `pending`.
3. On its next scheduled upload the node gets the URL in the reply, downloads and flashes the
   image, restarts, and reports back: the state becomes `ok` (with the new `fw` version), or
   `failed:<reason>` (for example `failed:sha`, `failed:download`, `failed:rollback`).
4. **Cancel** clears a pending request. Keep the image server running until the node
   reports, which can take one upload interval.

## Reply format (for reference)

`doPost` answers JSON: `{"ok":true,"n":<rows written>}`, plus
`"ota":{"url":…,"sha256":…}` while a request is pending; or `{"ok":false,"error":"auth"}` /
`{"ok":false,"error":"bad_request"}`. Server errors return no JSON; the node keeps its
samples and retries.

## Tests

```bash
node --test apps-script/test
```
