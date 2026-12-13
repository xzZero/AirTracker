#!/usr/bin/env bash
# Block publishing of private files and secrets. Runs as the git pre-push hook.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT" || exit 1
fail=0

bad_paths=$(git ls-files | grep -E '^(docs/|\.qodo/|\.claude/|\.superpowers/)|(^|/)config\.json$|build\.local\.env$|\.local\.|\.env$|\.bin$|\.csv$|(^|/)(logs|captures)/|(^|/)build-|sdkconfig\.esp32|(^|/)sdkconfig$' | grep -vx 'firmware/partitions.csv' || true)
if [ -n "$bad_paths" ]; then echo "private files tracked:"; echo "$bad_paths"; fail=1; fi

patterns='script\.google\.com/macros/s/[A-Za-z0-9_-]{20,}|gh[opsu]_[A-Za-z0-9]{20,}|[A-Za-z0-9._%+-]+@gmail\.com'
# extra private words (other project names, paths) live in the gitignored env file
[ -f tools/build.local.env ] && source tools/build.local.env
[ -n "${PRIVATE_PATTERNS:-}" ] && patterns="$patterns|$PRIVATE_PATTERNS"
[ -n "${LOCK_DIR:-}" ] && patterns="$patterns|$(printf '%s' "$LOCK_DIR" | sed 's/[][\.*^$(){}?+|/]/\\&/g')"
# values from the real config.json, if present
if [ -f firmware/config.json ]; then
  while IFS= read -r v; do
    [ ${#v} -ge 6 ] && patterns="$patterns|$(printf '%s' "$v" | sed 's/[][\.*^$(){}?+|/]/\\&/g')"
  done < <(grep -oE '"(wifi_ssid|wifi_password|token|script_url)"[[:space:]]*:[[:space:]]*"[^"]+"' firmware/config.json | sed -E 's/.*:[[:space:]]*"([^"]+)"/\1/')
fi
hits=$(git ls-files -z | xargs -0 grep -nIE "$patterns" -- 2>/dev/null | grep -v '^tools/prepush-check.sh:' || true)
if [ -n "$hits" ]; then echo "possible secrets / private names:"; echo "$hits"; fail=1; fi

[ $fail -eq 0 ] && echo "prepush-check: OK" || echo "prepush-check: BLOCKED"
exit $fail
