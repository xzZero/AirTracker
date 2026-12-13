# Shared helpers for the tools/*.sh scripts. Sourced, not run.
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
ENV_FILE="$ROOT/tools/build.local.env"
[ -f "$ENV_FILE" ] || { echo "missing $ENV_FILE (copy build.local.env.example)" >&2; exit 2; }
# shellcheck disable=SC1090
source "$ENV_FILE"

# target alias -> project dir, idf target, build dir, sdkconfig
resolve_target() {
  case "$1" in
    c6)   PROJ=firmware;             TARGET=esp32c6 ;;
    s3)   PROJ=firmware;             TARGET=esp32s3 ;;
    test) PROJ=firmware/test/target; TARGET=esp32c6 ;;
    *) echo "unknown target '$1' (c6|s3|test)" >&2; exit 2 ;;
  esac
  BUILD_DIR="$PROJ/build-$1"
  SDKCONFIG="sdkconfig.$TARGET"   # CMake resolves this against the project dir
}

# run_idf <idf.py args...> : runs idf.py inside a cmd.exe shell with the ESP-IDF env loaded
run_idf() {
  local bat
  bat="$(mktemp -d)/idf.bat"
  {
    echo "@echo off"
    echo "set MSYSTEM="
    echo "set IDF_PATH=$IDF_PATH"
    echo "set IDF_TOOLS_PATH=$IDF_TOOLS_PATH"
    echo "set PATH=$IDF_PYTHON_ENV\\Scripts;%PATH%"
    echo "call \"%IDF_PATH%\\export.bat\" >nul 2>&1 || exit /b 1"
    echo "cd /d \"$(cygpath -w "$ROOT")\""
    echo "idf.py $*"
    echo "exit /b %ERRORLEVEL%"
  } > "$bat"
  cmd //c "$(cygpath -w "$bat")"
}
