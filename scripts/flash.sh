#!/usr/bin/env bash
# Flash from the HOST with esptool over the ESP32-S3's native USB (the Docker image has no serial
# access, so `idf.py flash` from the container does not work).
#   scripts/flash.sh [port] [app]
#     port  serial device, default /dev/ttyACM0. The port is the FIRST argument: `flash.sh app`
#           reads "app" as the port and fails.
#     app   write only the app image at 0x10000 (after the first full flash)
#
# Finding the port:
#   Linux        ls /dev/ttyACM*   the S3 is usually /dev/ttyACM0, usb id 303a:1001.
#   macOS        ls /dev/cu.*      cu.usbmodem… is the S3. cu.usbserial… is the board's other
#                                  MCU and cannot flash. Use the cu. device, never tty.
#   Windows 11   through WSL, which is the only supported path — this script is bash and the
#                esptool build it fetches is a Linux or macOS binary. The device is invisible to
#                WSL until Windows hands it over:
#                    usbipd list                          find the busid
#                    usbipd attach --wsl --busid <id>     then ls /dev/ttyACM*
#                Detaching happens on unplug, so this is repeated after every power cycle.
# Nothing appears at all? On this board the USB-C plug orientation picks the chip, so turn the
# connector 180 degrees and look again — 303a:1001 is the S3 you want, 1a86:7523 is not. Still
# nothing: the cable is charge-only, which is common and invisible. Last resort, hold BOOT while
# tapping RESET to force the ROM loader.
# --no-stub is mandatory on this board's USB-Serial/JTAG; the flasher stub hangs. USB CDC ignores
# baud, so there is nothing to tune. The first flash must be the full set so the 16 MB partition
# table gets written.
#
# esptool is fetched as Espressif's standalone per-platform binary (github.com/espressif/esptool
# releases), cached under .cache/esptool/, and run from there — never from PATH. A host esptool
# would make the flash depend on whatever happens to be installed, which is the exact problem
# build.sh solves for the compiler by pinning the Docker image; this is the same fix for flashing.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PORT="${1:-/dev/ttyACM0}"
MODE="${2:-full}"
B="$ROOT/build"

# Bump this (and the matching sha256 below) to upgrade the pinned esptool.
ESPTOOL_VERSION="5.7.0"

# sha256 of each release tarball, as published in the GitHub release's asset metadata — Espressif
# does not ship a checksums file, so these are the digests this script observed and now pins;
# a changed binary at the same name/version will fail verification instead of flashing silently.
# A case, not an associative array: macOS ships bash 3.2, which has none.
esptool_sha256() {
  case "$1" in
    linux-amd64)   echo f35ac7ab299b1fcdcf2a583ef447705dcc2409c48ecf34178bb30587253b042b ;;
    linux-aarch64) echo fdfca2b662987d76c0c22acee8ef0f07cb57e2e3a54d374cf17409bc14778e07 ;;
    macos-amd64)   echo a4774eb68d458e8159e3035fd0c4a18542b7fca5bd06482cf258b33f587a77a9 ;;
    macos-arm64)   echo 91ed98320f1f591ba9c2895bf3b85bdda1a64542447fc314547dbd67cd43623c ;;
  esac
}

fetch_esptool() {
  local os arch plat key cache bin url tmp sum want

  os="$(uname -s)"
  arch="$(uname -m)"
  case "$os" in
    Linux) plat=linux ;;
    Darwin) plat=macos ;;
    *) echo "unsupported OS '$os' — esptool is only fetched for Linux (incl. WSL) and macOS" >&2
       exit 2 ;;
  esac
  case "$plat-$arch" in
    linux-x86_64)   key=linux-amd64 ;;
    linux-aarch64)  key=linux-aarch64 ;;
    macos-x86_64)   key=macos-amd64 ;;
    macos-arm64)    key=macos-arm64 ;;
    *) echo "unsupported CPU '$arch' on $os — esptool has no $plat/$arch release build" >&2
       exit 2 ;;
  esac

  cache="$ROOT/.cache/esptool/$ESPTOOL_VERSION/$key"
  bin="$cache/esptool-$key/esptool"
  if [ -x "$bin" ]; then
    ESPTOOL="$bin"
    return
  fi

  if ! command -v curl >/dev/null 2>&1 && ! command -v wget >/dev/null 2>&1; then
    echo "neither curl nor wget found — one of them is needed to fetch esptool" >&2
    exit 2
  fi

  mkdir -p "$cache"
  tmp="$cache/esptool-v$ESPTOOL_VERSION-$key.tar.gz"
  url="https://github.com/espressif/esptool/releases/download/v$ESPTOOL_VERSION/esptool-v$ESPTOOL_VERSION-$key.tar.gz"
  echo "fetching esptool v$ESPTOOL_VERSION ($key)..." >&2
  if command -v curl >/dev/null 2>&1; then
    curl -sL -o "$tmp" "$url"
  else
    wget -q -O "$tmp" "$url"
  fi

  sum="$(sha256sum "$tmp" 2>/dev/null | cut -d' ' -f1)"
  [ -n "$sum" ] || sum="$(shasum -a 256 "$tmp" | cut -d' ' -f1)"
  want="$(esptool_sha256 "$key")"
  if [ "$sum" != "$want" ]; then
    rm -f "$tmp"
    echo "esptool download for $key did not match the pinned sha256 — expected" \
         "$want, got $sum. Not using it." >&2
    exit 2
  fi

  tar xzf "$tmp" -C "$cache"
  rm -f "$tmp"

  if [ "$plat" = macos ]; then
    # Gatekeeper quarantines anything downloaded; clear it or every invocation prompts/blocks.
    xattr -d com.apple.quarantine "$bin" 2>/dev/null || true
  fi
  chmod +x "$bin"
  ESPTOOL="$bin"
}

fetch_esptool

if [ ! -e "$PORT" ]; then
  echo "$PORT not present. Plug a USB-C DATA cable into the knob. On the K518 the plug orientation" >&2
  echo "picks the chip: 303a:1001 (/dev/ttyACM0) is the S3 you want; 1a86:7523 (/dev/ttyUSB0) is" >&2
  echo "the Bluetooth sidecar — flip the plug. Still missing? hold BOOT while tapping RESET." >&2
  exit 2
fi
[ -f "$B/sonosknob.bin" ] || { echo "no build/sonosknob.bin — run scripts/build.sh first" >&2; exit 2; }

ARGS=(--chip esp32s3 --port "$PORT" --no-stub --before default_reset --after hard_reset
      write_flash --flash_mode dio --flash_size 16MB --flash_freq 80m)
if [ "$MODE" = "app" ]; then
  "$ESPTOOL" "${ARGS[@]}" 0x10000 "$B/sonosknob.bin"
else
  "$ESPTOOL" "${ARGS[@]}" \
    0x0     "$B/bootloader/bootloader.bin" \
    0x8000  "$B/partition_table/partition-table.bin" \
    0x10000 "$B/sonosknob.bin"
fi
echo "done — 'Hash of data verified' + 'Hard resetting' above means the knob rebooted into the new image"
