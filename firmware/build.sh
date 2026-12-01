#!/usr/bin/env bash
# Builds Meshtastic firmware with the GeoCollar module for the Heltec Wireless Tracker, or for the AIO collar
# board (env aio-collar or aio-collar-oled).
#
# Meshtastic (https://github.com/meshtastic/firmware, GPL-3.0) is checked out at the newest
# patch release of the series in MESHTASTIC_VERSION (e.g. 2.8 -> v2.8.2.d5f1619), and GeoCollar is dropped into src/modules/optional/, which Meshtastic's
# own build picks up automatically. For the AIO collar, its board variant also goes into variants/esp32s3/aio_collar/
# and its output driver into src/modules/optional/AioCollar/: GeoCollar's corrections go to the board's own buzzer,
# motor and shock stage there instead of a collar's data line. The Heltec build modifies no Meshtastic source file. The AIO build
# adds one small hook to src/Power.cpp, so Meshtastic's battery level comes from the collar's own battery code
# (aio_collar/add_power_hook.py says why); every build puts Power.cpp back first.
#
# Usage: firmware/build.sh [platformio env]   (default: heltec-wireless-tracker; aio-collar, aio-collar-oled)
# To build against one exact release instead: MESHTASTIC_VERSION=v2.8.2.d5f1619 firmware/build.sh
# Needs: git, python3, PlatformIO 6.2.0 (pip install platformio==6.2.0), the version Meshtastic pins.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
env_name="${1:-heltec-wireless-tracker}"
spec="${MESHTASTIC_VERSION:-$(tr -d '[:space:]' < "$here/MESHTASTIC_VERSION")}"
version="$(python3 "$here/resolve_meshtastic.py" "$spec")"
echo "Building against Meshtastic $version"
mt="$here/.meshtastic"

if [ ! -d "$mt/.git" ]; then
  git clone --depth 1 --branch "$version" --recurse-submodules --shallow-submodules \
    https://github.com/meshtastic/firmware.git "$mt"
else
  # An earlier AIO collar build added a hook to src/Power.cpp (see below): put Meshtastic's own file back first.
  git -C "$mt" checkout -q -- src/Power.cpp
  current="$(git -C "$mt" describe --tags --exact-match 2>/dev/null || true)"
  if [ "$current" != "$version" ]; then
    git -C "$mt" fetch --depth 1 origin tag "$version"
    git -C "$mt" checkout -q "$version"
    git -C "$mt" submodule update --init --depth 1
  fi
fi

# Work around pioarduino 6.2.0.post1: the ESP32 platform's second build stage runs PlatformIO from
# its own Python env ("penv"), and that post-release reports itself as 6.2.0-post.1, which the
# platform's ">=6.2.0" check rejects. Pre-seed the penv with pioarduino 6.2.0 so it is kept.
pio_python="$(head -1 "$(command -v pio)" | sed 's/^#!//')"
penv="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/penv"
if [ ! -x "$penv/bin/python" ]; then
  "$pio_python" -m venv "$penv"
fi
if ! "$penv/bin/python" -c "import importlib.metadata as m, sys; sys.exit(m.version('pioarduino') != '6.2.0')" 2>/dev/null; then
  if [ -x "$penv/bin/uv" ]; then # a penv made by the platform has uv but no pip
    "$penv/bin/uv" pip install -q --python "$penv/bin/python" "pioarduino==6.2.0"
  else
    "$penv/bin/python" -m pip install -q "pioarduino==6.2.0"
  fi
fi

# The checkout is shared between boards, so clear out what an earlier build of the other board left behind.
mkdir -p "$mt/src/modules/optional"
rm -rf "$mt/src/modules/optional/GeoCollar" "$mt/src/modules/optional/AioCollar" "$mt/variants/esp32s3/aio_collar"
cp -r "$here/GeoCollar" "$mt/src/modules/optional/GeoCollar"
case "$env_name" in
  aio-collar*)
    cp -r "$here/aio_collar/variants/esp32s3/aio_collar" "$mt/variants/esp32s3/aio_collar"
    cp -r "$here/aio_collar/src/modules" "$mt/src/modules/optional/AioCollar"
    python3 "$here/aio_collar/add_power_hook.py" "$mt" # Meshtastic's battery level comes from CollarBattery
    ;;
esac

cd "$mt"
# Each Meshtastic version names its images after itself, so an older build's would stay next to the new one and
# package.py could pick it.
rm -f ".pio/build/$env_name"/firmware-*
pio run -e "$env_name"

echo
echo "Firmware images are in $mt/.pio/build/$env_name/"
