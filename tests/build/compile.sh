#!/usr/bin/env bash
# Compile the BSB-LAN sketch for one board with arduino-cli.
#
# The sketch is compiled from a copy, so BSB_LAN_config.h and
# BSB_LAN_custom_defs.h (created from their .default files) never land in the
# repository tree.
#
# Usage: compile.sh <fqbn> [--src <sketch-dir>] [--build-dir <dir>]
#                   [--config <file>] [--custom-defs <file>]
#   --src        sketch directory to compile (default: <repo>/BSB_LAN)
#   --config     BSB_LAN_config.h to use, e.g. a device's own configuration
#                (default: BSB_LAN_config.h.default)
#   --custom-defs  BSB_LAN_custom_defs.h to use
#                (default: BSB_LAN_custom_defs.h.default)
#   --build-dir  work directory; the sketch is copied to <dir>/BSB_LAN and the
#                build output goes to <dir>/build
#                (default: ${TMPDIR:-/tmp}/bsb-build/<fqbn, ':' and '=' -> '_'>)
#
# Target FQBNs:
#   esp32:esp32:esp32-poe-iso:PartitionScheme=min_spiffs
#   esp32:esp32:esp32-evb:PartitionScheme=min_spiffs
#   esp32:esp32:esp32:PartitionScheme=min_spiffs
#   arduino:sam:arduino_due_x
# Optional Olimex RISC-V boards offered by the esp32 3.3.13 core (not required):
#   esp32:esp32:esp32c3-devkitlipo
#   esp32:esp32:esp32c6-evb
#
# Prerequisites (esp32 core from
# https://espressif.github.io/arduino-esp32/package_esp32_index.json):
#   arduino-cli core install esp32:esp32@3.3.13 arduino:sam
#   arduino-cli lib install Ethernet
#
# On success, the last line is:
#   SIZE <fqbn> program=<bytes>/<max> ram=<bytes>/<max>
set -euo pipefail

usage() {
  echo "Usage: $0 <fqbn> [--src <sketch-dir>] [--build-dir <dir>] [--config <file>] [--custom-defs <file>]" >&2
  exit 2
}

repo_root=$(realpath "$(dirname "$0")/../..")
fqbn=""
src="$repo_root/BSB_LAN"
build_dir=""
config=""
custom_defs=""

while [ $# -gt 0 ]; do
  case "$1" in
    --src) [ $# -ge 2 ] || usage; src=$2; shift 2 ;;
    --build-dir) [ $# -ge 2 ] || usage; build_dir=$2; shift 2 ;;
    --config) [ $# -ge 2 ] || usage; config=$2; shift 2 ;;
    --custom-defs) [ $# -ge 2 ] || usage; custom_defs=$2; shift 2 ;;
    -h|--help) usage ;;
    -*) usage ;;
    *) [ -z "$fqbn" ] || usage; fqbn=$1; shift ;;
  esac
done
[ -n "$fqbn" ] || usage
[ -f "$src/BSB_LAN.ino" ] || { echo "error: $src/BSB_LAN.ino not found" >&2; exit 2; }
src=$(realpath "$src")
for f in "$config" "$custom_defs"; do
  [ -z "$f" ] || [ -f "$f" ] || { echo "error: $f not found" >&2; exit 2; }
done

if [ -z "$build_dir" ]; then
  build_dir="${TMPDIR:-/tmp}/bsb-build/${fqbn//[:=]/_}"
fi
build_dir=$(realpath -m "$build_dir")
case "$build_dir/" in
  "$repo_root"/*)
    echo "error: build dir $build_dir is inside the repository" >&2
    exit 2
    ;;
esac
mkdir -p "$build_dir"

# The sketch directory must be named after its main .ino file.
sketch="$build_dir/BSB_LAN"
[ "$src" != "$sketch" ] || { echo "error: --src is the build copy itself" >&2; exit 2; }
rm -rf "$sketch"
cp -a "$src" "$sketch"
cp "${config:-$sketch/BSB_LAN_config.h.default}" "$sketch/BSB_LAN_config.h"
cp "${custom_defs:-$sketch/BSB_LAN_custom_defs.h.default}" "$sketch/BSB_LAN_custom_defs.h"

args=(--fqbn "$fqbn" --build-path "$build_dir/build")
if [ -d "$sketch/libraries" ]; then
  args+=(--libraries "$sketch/libraries")
fi
case "$fqbn" in
  arduino:sam:*)
    # The SAM core reports flash only; also report RAM (.relocate, which
    # holds .data, plus .bss, against the 96 KB of SRAM of the SAM3X8E).
    args+=(--build-property 'recipe.size.regex.data=^(?:\.relocate|\.bss)\s+([0-9]+).*'
           --build-property 'upload.maximum_data_size=98304')
    ;;
esac

log="$build_dir/compile.log"
echo "Compiling $src for $fqbn in $build_dir"
arduino-cli compile "${args[@]}" "$sketch" 2>&1 | tee "$log"

# "Sketch uses N bytes (P%) of program storage space. Maximum is M bytes."
# "Global variables use N bytes (P%) of dynamic memory, ... Maximum is M bytes."
prog=$(sed -n 's/^Sketch uses \([0-9]*\) bytes.*Maximum is \([0-9]*\) bytes.*/\1\/\2/p' "$log")
ram=$(sed -n 's/^Global variables use \([0-9]*\) bytes.*Maximum is \([0-9]*\) bytes.*/\1\/\2/p' "$log")
echo "SIZE $fqbn program=${prog:-?} ram=${ram:-?}"
