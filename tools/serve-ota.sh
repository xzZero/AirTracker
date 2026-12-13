#!/usr/bin/env bash
# Serve a built image on the LAN for OTA. Usage: serve-ota.sh c6|s3 [port=8070]
# Paste the printed URL and SHA-256 into the dashboard (or the portal OTA form).
set -euo pipefail
source "$(dirname "$0")/_idf_env.sh"
resolve_target "${1:?usage: serve-ota.sh c6|s3 [port]}"
PORT="${2:-8070}"
BIN="$ROOT/$BUILD_DIR/airtracker.bin"
[ -f "$BIN" ] || { echo "no image at $BIN, build first" >&2; exit 2; }
IP=$(ipconfig | grep -a "IPv4" | grep -oE '[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+' | grep -vE '^(127|169\.254)\.' | head -1)
echo "URL:    http://$IP:$PORT/airtracker.bin"
echo "SHA256: $(sha256sum "$BIN" | cut -d' ' -f1)"
echo "Ctrl+C to stop."
"$(cygpath -u "$IDF_PYTHON_ENV")/Scripts/python.exe" -m http.server "$PORT" --directory "$ROOT/$BUILD_DIR"
