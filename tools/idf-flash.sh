#!/usr/bin/env bash
# Flash a built image (no build, no lock). Usage: idf-flash.sh c6|s3|test COMx [monitor]
set -euo pipefail
source "$(dirname "$0")/_idf_env.sh"
resolve_target "${1:?usage: idf-flash.sh c6|s3|test COMx [monitor]}"
PORT="${2:?serial port, e.g. COM5}"
run_idf -C "$PROJ" -B "$BUILD_DIR" "-DSDKCONFIG=$SDKCONFIG" -p "$PORT" flash ${3:-}
