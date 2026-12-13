#!/usr/bin/env bash
# Build firmware. If LOCK_DIR is set in build.local.env, follow the shared build lock:
# wait while LANE1.lock exists or qemu runs, require 30 s without cl/MSBuild/cargo,
# create BUILD.lock + owner.txt, build, remove only that folder.
set -euo pipefail
source "$(dirname "$0")/_idf_env.sh"
resolve_target "${1:?usage: idf-build.sh c6|s3|test}"

proc_running() { tasklist //FO CSV //NH 2>/dev/null | grep -qiE "^\"($1)\""; }

LOCK_HELD=""
release_lock() { [ -n "$LOCK_HELD" ] && rm -rf "$LOCK_HELD" && echo "[lock] released"; LOCK_HELD=""; }
trap release_lock EXIT INT TERM

acquire_lock() {
  local lock_root deadline
  lock_root=$(cygpath -u "$LOCK_DIR")
  deadline=$(( $(date +%s) + 6*3600 ))
  while :; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "[lock] gave up after 6 h" >&2; exit 3; }
    if [ -d "$lock_root/LANE1.lock" ] || proc_running 'qemu-system-x86_64\.exe'; then
      echo "[lock] VM lane busy, waiting 60 s"; sleep 60; continue
    fi
    # 30 s quiet window, checked every 5 s
    local busy="" i
    for i in 1 2 3 4 5 6; do
      if proc_running 'cl\.exe|MSBuild\.exe|cargo\.exe'; then busy=1; break; fi
      sleep 5
    done
    if [ -n "$busy" ]; then echo "[lock] other build active, waiting 60 s"; sleep 60; continue; fi
    if ! mkdir "$lock_root/BUILD.lock" 2>/dev/null; then
      echo "[lock] BUILD.lock held by someone else, waiting 60 s"; sleep 60; continue
    fi
    LOCK_HELD="$lock_root/BUILD.lock"
    if ! printf '%s\n%s\ntarget=%s\n' "$LOCK_OWNER" "$(date -Iseconds)" "$1" > "$LOCK_HELD/owner.txt"; then
      release_lock; sleep 5; continue
    fi
    # a VM may have claimed the lane between our checks
    if [ -d "$lock_root/LANE1.lock" ] || proc_running 'qemu-system-x86_64\.exe'; then release_lock; sleep 60; continue; fi
    echo "[lock] acquired $LOCK_HELD"
    return 0
  done
}

[ -n "${LOCK_DIR:-}" ] && acquire_lock "$1"
run_idf -C "$PROJ" -B "$BUILD_DIR" "-DSDKCONFIG=$SDKCONFIG" "-DIDF_TARGET=$TARGET" build
