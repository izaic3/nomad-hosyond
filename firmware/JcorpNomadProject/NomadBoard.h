// Hosyond ES3C28P (ESP32-S3 N16R8, ILI9341V, four-bit SDMMC).
#pragma once

namespace NomadBoard {
constexpr int kPanelWidth = 240;
constexpr int kPanelHeight = 320;
constexpr int kLcdCs = 10;
constexpr int kLcdDc = 46;
constexpr int kLcdClock = 12;
constexpr int kLcdMosi = 11;
constexpr int kLcdBacklight = 45;
constexpr int kRgbLed = 42;
constexpr int kActionButton = 0;

constexpr int kSdClock = 38;
constexpr int kSdCommand = 40;
constexpr int kSdData0 = 39;
constexpr int kSdData1 = 41;
constexpr int kSdData2 = 48;
constexpr int kSdData3 = 47;

constexpr char kDefaultSsid[] = "Hosyond Media";
}

#define NOMAD_BOARD_ID "hosyond-es3c28p"
