#!/usr/bin/env bash
# Build the Hosyond ES3C28P firmware and export an offset-0 flash image.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
sketch="$root/firmware/JcorpNomadProject"
output=${1:-"$root/build"}
cli=${ARDUINO_CLI:-arduino-cli}
board=esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB

mkdir -p "$output"
"$cli" compile --fqbn "$board" --output-dir "$output" \
  --build-property "compiler.cpp.extra_flags=-DLV_CONF_INCLUDE_SIMPLE -I\"$sketch\"" \
  --build-property "compiler.c.extra_flags=-DLV_CONF_INCLUDE_SIMPLE -I\"$sketch\"" \
  "$sketch"

# The Arduino core pads its merged image to 16 MB. Keep only through the actual app.
app_size=$(wc -c < "$output/JcorpNomadProject.ino.bin")
head -c "$((0x10000 + app_size))" "$output/JcorpNomadProject.ino.merged.bin" > "$output/Hosyond-Media-ES3C28P.bin"
