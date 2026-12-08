// ILI9341V display on the Hosyond ES3C28P. LCD reset is wired to the ESP32's EN.
#include "NomadScreen.h"
#include <SPI.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>

volatile uint32_t g_lcdFlushes = 0;

namespace {
using namespace NomadBoard;

constexpr uint32_t kSpiHz = 40'000'000;
constexpr uint32_t kBacklightHz = 20'000;
constexpr uint8_t kBacklightBits = 10;
constexpr uint16_t kBacklightMax = (1 << kBacklightBits) - 1;
constexpr uint32_t kTickMs = 5;
constexpr uint8_t kPortrait = 0x08;  // BGR, no row/column exchange.
constexpr uint8_t kPortraitFlipped = kPortrait | 0xC0;

enum DisplayCommand : uint8_t {
  kSoftwareReset = 0x01, kSleepOut = 0x11, kInvertOn = 0x21, kDisplayOn = 0x29,
  kColumnAddress = 0x2A, kPageAddress = 0x2B, kMemoryWrite = 0x2C,
  kMemoryAccessControl = 0x36, kPixelFormat = 0x3A,
};

SPIClass spi(FSPI);
lv_disp_drv_t display;
lv_disp_draw_buf_t drawBuffer;
bool panelReady = false;
bool backlightReady = false;

// The full band lives in PSRAM. The fallback lets boot/status screens function
// even if the expected PSRAM is missing or unavailable.
constexpr size_t kBandPixels = SCREEN_W * 16;
alignas(4) lv_color_t fallbackPixels[SCREEN_W];

void command(uint8_t cmd, const uint8_t *data = nullptr, size_t size = 0) {
  digitalWrite(kLcdDc, LOW);
  spi.write(cmd);
  if (size) {
    digitalWrite(kLcdDc, HIGH);
    // The core's bulk writer reads complete words even for short transfers.
    for (size_t i = 0; i < size; ++i) spi.write(data[i]);
  }
}

void writeCommand(uint8_t cmd, const uint8_t *data = nullptr, size_t size = 0) {
  spi.beginTransaction(SPISettings(kSpiHz, MSBFIRST, SPI_MODE0));
  digitalWrite(kLcdCs, LOW);
  command(cmd, data, size);
  digitalWrite(kLcdCs, HIGH);
  spi.endTransaction();
}

void address(uint8_t cmd, uint16_t first, uint16_t last) {
  const uint8_t range[] = {uint8_t(first >> 8), uint8_t(first), uint8_t(last >> 8), uint8_t(last)};
  command(cmd, range, sizeof(range));
}

void initPanel() {
  pinMode(kLcdCs, OUTPUT);
  digitalWrite(kLcdCs, HIGH);
  pinMode(kLcdDc, OUTPUT);
  pinMode(kLcdBacklight, OUTPUT);
  digitalWrite(kLcdBacklight, LOW);
  backlightReady = ledcAttach(kLcdBacklight, kBacklightHz, kBacklightBits);
  if (!spi.begin(kLcdClock, -1, kLcdMosi)) {
    Serial.println("[LCD] Could not initialize SPI");
    return;
  }

  writeCommand(kSoftwareReset);
  delay(150);

  // ES3C28P vendor panel settings. See the hardware reference in README.md.
  struct PanelSetting { uint8_t command, size, data[15]; };
  static constexpr PanelSetting settings[] = {
    {0xCF, 3, {0x00, 0xC1, 0x30}},
    {0xED, 4, {0x64, 0x03, 0x12, 0x81}},
    {0xE8, 3, {0x85, 0x00, 0x78}},
    {0xCB, 5, {0x39, 0x2C, 0x00, 0x34, 0x02}},
    {0xF7, 1, {0x20}},
    {0xEA, 2, {0x00, 0x00}},
    {0xC0, 1, {0x13}},
    {0xC1, 1, {0x13}},
    {0xC5, 2, {0x22, 0x35}},
    {0xC7, 1, {0xBD}},
    {kInvertOn, 0, {}},
    {kMemoryAccessControl, 1, {kPortrait}},
    {0xB6, 2, {0x0A, 0xA2}},
    {kPixelFormat, 1, {0x55}},
    {0xF6, 2, {0x01, 0x30}},
    {0xB1, 2, {0x00, 0x1B}},
    {0xF2, 1, {0x00}},
    {0x26, 1, {0x01}},
    {0xE0, 15, {0x0F, 0x35, 0x31, 0x0B, 0x0E, 0x06, 0x49, 0xA7,
                 0x33, 0x07, 0x0F, 0x03, 0x0C, 0x0A, 0x00}},
    {0xE1, 15, {0x00, 0x0A, 0x0F, 0x04, 0x11, 0x08, 0x36, 0x58,
                 0x4D, 0x07, 0x10, 0x0C, 0x32, 0x34, 0x0F}},
  };
  for (const auto &setting : settings) {
    writeCommand(setting.command, setting.data, setting.size);
  }
  writeCommand(kSleepOut);
  delay(120);
  writeCommand(kDisplayOn);
  delay(20);
  panelReady = true;
  screenBacklight(100);
}

void flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels) {
  if (!panelReady) {
    lv_disp_flush_ready(driver);
    return;
  }
  const size_t pixelCount = size_t(area->x2 - area->x1 + 1) * size_t(area->y2 - area->y1 + 1);
  spi.beginTransaction(SPISettings(kSpiHz, MSBFIRST, SPI_MODE0));
  digitalWrite(kLcdCs, LOW);
  address(kColumnAddress, area->x1, area->x2);
  address(kPageAddress, area->y1, area->y2);
  command(kMemoryWrite);
  digitalWrite(kLcdDc, HIGH);
  // Send complete words with the bulk helper. A final single pixel is sent
  // separately so the core never reads a word past the end of the LVGL buffer.
  static_assert(sizeof(lv_color_t) == 2, "The display expects RGB565");
  const size_t pairedPixels = pixelCount & ~size_t(1);
  if (pairedPixels) spi.writePixels(pixels, pairedPixels * sizeof(lv_color_t));
  if (pairedPixels != pixelCount) spi.write16(pixels[pairedPixels].full);
  digitalWrite(kLcdCs, HIGH);
  spi.endTransaction();
  g_lcdFlushes = g_lcdFlushes + 1;
  lv_disp_flush_ready(driver);
}

void tick(void *) { lv_tick_inc(kTickMs); }
}

void screenBegin() {
  initPanel();

  lv_init();
  auto *band = static_cast<lv_color_t *>(heap_caps_malloc(kBandPixels * sizeof(lv_color_t),
                                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  lv_disp_draw_buf_init(&drawBuffer, band ? band : fallbackPixels, nullptr,
                        band ? kBandPixels : SCREEN_W);
  lv_disp_drv_init(&display);
  display.hor_res = SCREEN_W;
  display.ver_res = SCREEN_H;
  display.flush_cb = flush;
  display.draw_buf = &drawBuffer;
  lv_disp_drv_register(&display);

  esp_timer_create_args_t args{};
  args.callback = tick;
  args.name = "lvgl_tick";
  esp_timer_handle_t timer = nullptr;
  if (esp_timer_create(&args, &timer) == ESP_OK) {
    esp_timer_start_periodic(timer, kTickMs * 1000);
  }
}

void screenFlip(bool upsideDown) {
  if (!panelReady) return;
  const uint8_t mode = upsideDown ? kPortraitFlipped : kPortrait;
  writeCommand(kMemoryAccessControl, &mode, 1);
}

void screenBacklight(uint8_t percent) {
  if (!panelReady || percent > 100) return;
  if (backlightReady) {
    ledcWrite(kLcdBacklight, uint32_t(percent) * kBacklightMax / 100);
  } else {
    digitalWrite(kLcdBacklight, percent ? HIGH : LOW);
  }
}
