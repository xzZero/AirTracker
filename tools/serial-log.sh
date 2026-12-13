#!/usr/bin/env bash
# Print serial output for N seconds without an interactive terminal.
# Usage: serial-log.sh COMx [seconds=30] [reset]   (reset pulses EN via RTS)
set -euo pipefail
source "$(dirname "$0")/_idf_env.sh"
"$(cygpath -u "$IDF_PYTHON_ENV")/Scripts/python.exe" - "$@" <<'PY'
import sys, time, serial
port = sys.argv[1]; secs = float(sys.argv[2]) if len(sys.argv) > 2 else 30
s = serial.Serial(port, 115200, timeout=0.2)
if len(sys.argv) > 3 and sys.argv[3] == "reset":
    s.dtr = False; s.rts = True; time.sleep(0.1); s.rts = False
end = time.time() + secs
while time.time() < end:
    data = s.read(4096)
    if data:
        sys.stdout.write(data.decode("utf-8", "replace")); sys.stdout.flush()
PY
