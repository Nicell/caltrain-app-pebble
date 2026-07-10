#!/bin/sh
set -eu

PEBBLE_BIN="${PEBBLE_BIN:-$(command -v pebble)}"
PEBBLE_PYTHON=$(sed -n '1s/^#!//p' "$PEBBLE_BIN")

if [ -z "$PEBBLE_PYTHON" ] || [ ! -x "$PEBBLE_PYTHON" ]; then
  echo "Unable to locate pebble-tool's Python interpreter." >&2
  exit 1
fi

exec "$PEBBLE_PYTHON" "$(dirname "$0")/emulator_control.py" "$@"
