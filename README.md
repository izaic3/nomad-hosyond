# Hosyond Media

An independent port of [Jcorp Nomad 5.1](https://github.com/Jstudner/jcorp-nomad/tree/49810d076dcbb20202804670cdb5ec0f4070c14b) for the Hosyond **ES3C28P** 2.8-inch ESP32-S3 board. It hosts the full Nomad 5.1 media interface on a local Wi-Fi hotspot or your home network. The onboard screen shows status and a Wi-Fi QR code.

## Hardware

Use the capacitive 2.8-inch ES3C28P with an ESP32-S3 N16R8, a 240 × 320 ILI9341V panel, USB-C, and an onboard microSD slot. This is the [Hosyond listing with ASIN B0FKG7WRWV](https://www.amazon.com/dp/B0FKG7WRWV).

| Peripheral | GPIOs |
| --- | --- |
| ILI9341V | CS 10, DC 46, SCK 12, MOSI 11, backlight 45 |
| microSD | CLK 38, CMD 40, D0 39, D1 41, D2 48, D3 47 |
| RGB status LED | 42 |
| BOOT action button | 0 |

The ILI9341V initialization values and pin assignments are documented in the [ES3C28P hardware reference](https://github.com/delacerda-mrd/ESP32S3_NES/blob/master/docs/BOARD_REFERENCE.md) and the [module documentation](https://www.lcdwiki.com/2.8inch_ESP32-S3_Display). The firmware uses the BOOT button for local actions. The touch controller and onboard audio hardware are unused. Play media in the browser on a connected device.

## Install

1. Use a compiled Hosyond ES3C28P image or build `Hosyond-Media-ES3C28P.bin` below.
2. Connect with a USB data cable. Hold **BOOT**, tap **RESET**, and release **BOOT**. Note the serial port that appears.
3. Install esptool and write the merged image. Replace `PORT` with your serial port such as `COM5` or `/dev/ttyACM0`.

   ```sh
   python -m pip install "esptool>=5,<6"
   python -m esptool --chip esp32s3 --port PORT --baud 460800 --after watchdog-reset write-flash 0x0 Hosyond-Media-ES3C28P.bin
   ```

4. Copy the **contents** of the matching `SD_Card_Template/` to the root of an exFAT or FAT32 microSD card. Include hidden files, especially `.system-ui.json`. Add media to the corresponding folders.
5. Insert the card and restart the board. Join **Hosyond Media** with password **password**, then open [192.168.4.1](http://192.168.4.1). Open Admin to scan your media library and change the default password. Enable any additional pages you want in the Admin settings.

While the firmware is running, tap and release **BOOT** to enter USB card-reader mode. Eject the drive from your computer before unplugging. If the host does not switch the board back to media mode after ejecting, tap **BOOT** again. In Wi-Fi Mode, hold **BOOT** for three seconds, then release it to return to the hotspot.

Install port firmware updates over USB. Use the interface files packaged with the same firmware version. The upstream Waveshare images target different display and card wiring.

## Build

The build pins the ESP32-S3 to 16 MB flash, octal PSRAM, hardware USB CDC/JTAG, and Nomad’s 3 MB application partition layout.

```sh
index=https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index --additional-urls "$index"
arduino-cli core install esp32:esp32@3.3.3 --additional-urls "$index"
arduino-cli lib install "ArduinoJson@7.3.0" "Async TCP@3.6.0" "lvgl@8.3.10" "SdFat@2.3.0"
./tools/build-firmware.sh
```

The merged image is `build/Hosyond-Media-ES3C28P.bin`. It contains the bootloader, partition table, boot configuration, and application. This release has been compiled and checked as an ESP32-S3 image. It still needs a physical-board test for the display, card mount, and USB card-reader mode.

## Source and credits

Based on Jstudner’s Jcorp Nomad 5.1. This port replaces the board wiring and LCD driver, reuses the full media and card code, adapts USB card-reader handling, and supplies a board-specific build and setup guide. [License](LICENSE) and [third-party notices](THIRD-PARTY-NOTICES.md) apply.
