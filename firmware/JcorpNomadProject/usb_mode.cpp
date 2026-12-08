// usb_mode.cpp
#include "boot_mode.h"      // for set_boot_mode()/MEDIA_MODE
#include <USB.h>
#include <USBMSC.h>
#include "NomadSD.h"
#include <esp_heap_caps.h>
#include "soc/rtc_cntl_reg.h"
#include "NomadBoard.h"
#include "NomadBootButton.h"
#include <atomic>

// TinyUSB soft connect/disconnect (compiled into the prebuilt core lib).
// Used to re-enumerate once the disk is actually ready, see usb_setup().
extern "C" {
  bool tud_disconnect(void);
  bool tud_connect(void);
}

// USB Mass Storage Class (MSC) object
USBMSC msc;

// The write callback runs on TinyUSB's task. Read-only sessions do not mark the card.
static bool s_reindexStored = false;
static bool s_usbStarted = false;

// Callbacks.
// The host moves data in chunks of CFG_TUD_MSC_BUFSIZE (4 KB = 8 sectors, fixed in the core's
// prebuilt TinyUSB). Each chunk is one multi-sector SD command. 8 single-sector commands would
// spend more time on command overhead than on data.
//
// Reads: a card command costs about as much to start as 4 KB costs to move, and the next chunk
// isn't asked for until this one has gone out over USB (12 Mbit/s here). So a read that carries on
// where the last one ended (a file copy) reads 64 KB at once and the next chunks come from RAM.
// A read anywhere else (the FAT, a directory, the bitmap) reads exactly what was asked. Any write
// drops the read-ahead, so a sector is never served older than the card.
#ifndef NOMAD_USB_READ_AHEAD
#define NOMAD_USB_READ_AHEAD 128                  // sectors: 64 KB
#endif
static const uint32_t READ_AHEAD_SECTORS = NOMAD_USB_READ_AHEAD;
static uint8_t *s_ra = nullptr;                   // DMA-capable, allocated in usb_setup()
static uint32_t s_raLba = 0, s_raCount = 0;       // what it holds
static uint32_t s_nextLba = UINT32_MAX;           // where a sequential read would carry on
static uint32_t s_numSectors = 0;
// The computer ejected the drive (SCSI START STOP UNIT with LoEj): back to Media once the
// reply has gone. Windows' "Eject", macOS's Eject and Linux's eject all send it.
static std::atomic<bool> s_ejectRequested{false};

static bool validTransfer(uint32_t lba, uint32_t offset, uint32_t bytes, uint32_t sectorBytes) {
  return offset == 0 && sectorBytes && bytes && (bytes % sectorBytes) == 0 &&
         lba < s_numSectors && bytes / sectorBytes <= s_numSectors - lba;
}

static int32_t onWrite(uint32_t lba, uint32_t offset, uint8_t *buffer, uint32_t bufsize) {
  const uint32_t secSize = NomadSD.sectorSize();
  if (!validTransfer(lba, offset, bufsize, secSize)) return -1;

  if (!s_reindexStored) {
    s_reindexStored = set_needs_reindex_flag();
    if (!s_reindexStored) return -1;
  }
  s_raCount = 0;
  s_nextLba = UINT32_MAX;
  if (!NomadSD.writeRAWMulti(buffer, lba, bufsize / secSize)) {
    return -1;
  }
  return bufsize;
}

static int32_t onRead(uint32_t lba, uint32_t offset, void *buffer, uint32_t bufsize) {
  const uint32_t secSize = NomadSD.sectorSize();
  if (!validTransfer(lba, offset, bufsize, secSize)) return -1;
  const uint32_t ns = bufsize / secSize;
  const bool sequential = lba == s_nextLba;
  s_nextLba = lba + ns;
  if (s_raCount && lba >= s_raLba && lba + ns <= s_raLba + s_raCount) {
    memcpy(buffer, s_ra + (size_t)(lba - s_raLba) * secSize, bufsize);
    return bufsize;
  }
  if (sequential && s_ra && secSize == 512 && lba < s_numSectors) {
    const uint32_t available = s_numSectors - lba;
    const uint32_t n = available < READ_AHEAD_SECTORS ? available : READ_AHEAD_SECTORS;
    if (n >= ns && NomadSD.readRAWMulti(s_ra, lba, n)) {
      s_raLba = lba;
      s_raCount = n;
      memcpy(buffer, s_ra, bufsize);
      return bufsize;
    }
    s_raCount = 0;   // fall back to reading just this chunk
  }
  if (!NomadSD.readRAWMulti((uint8_t *)buffer, lba, ns)) {
    return -1;
  }
  return bufsize;
}

static bool onStartStop(uint8_t power_condition, bool start, bool load_eject) {
  log_i("Start/Stop power: %u\tstart: %d\teject: %d",
        power_condition, start, load_eject);
  if (load_eject && !start) {
    msc.mediaPresent(false);
    s_ejectRequested.store(true);
  }
  return true;
}

// Back to Media mode. USB mode moved the S3's USB pins to the OTG controller (TinyUSB), and that
// choice sits in RTC_CNTL_USB_CONF_REG, which a restart doesn't clear: a plain esp_restart() left
// the built-in USB serial/JTAG port disconnected until the board lost power, so nothing could
// flash or log over USB after USB mode. This hands the pins back the way the core does before
// download mode (usb_switch_to_cdc_jtag, esp32-hal-tinyusb.c) and restarts.
static void usbExitToMedia() {
  set_boot_mode(MEDIA_MODE);
  if (s_usbStarted) {
    tud_disconnect();
    delay(20);
    CLEAR_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, (RTC_CNTL_SW_HW_USB_PHY_SEL | RTC_CNTL_SW_USB_PHY_SEL | RTC_CNTL_USB_PAD_ENABLE));
  }
  esp_restart();
}

// USB mode entry points

bool usb_setup() {
  using namespace NomadBoard;
  Serial.println(">>> USB mode: mounting SD & starting MSC");

  if (!NomadSD.setPins(kSdClock, kSdCommand, kSdData0, kSdData1, kSdData2, kSdData3)) {
    return false;
  }
  // Mass storage forwards raw sectors. The host interprets the filesystem.
  if (!NomadSD.beginRaw(false, SDMMC_FREQ_DEFAULT) &&
      !NomadSD.beginRaw(true, SDMMC_FREQ_DEFAULT)) {
    Serial.println("ERROR: SD card init failed!");
    return false;
  }

  s_numSectors = NomadSD.numSectors();
  s_ra = READ_AHEAD_SECTORS ? (uint8_t *)heap_caps_malloc(READ_AHEAD_SECTORS * 512, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL) : nullptr;
  if (READ_AHEAD_SECTORS && !s_ra) Serial.println("USB mode: no RAM for read-ahead, reading chunk by chunk");

  // What the computer shows: the drive's SCSI name (8 + 16 characters) and the USB device's
  msc.vendorID("ESP32");
  msc.productID("Media SD Reader");
  msc.productRevision("1.0");
  USB.productName("Hosyond Media SD Reader");
  msc.onRead(onRead);
  msc.onWrite(onWrite);
  msc.onStartStop(onStartStop);
  s_usbStarted = msc.begin(s_numSectors, NomadSD.sectorSize()) && USB.begin();
  if (!s_usbStarted) {
    Serial.println("ERROR: USB Mass Storage initialization failed!");
    msc.end();
    heap_caps_free(s_ra);
    s_ra = nullptr;
    NomadSD.end();
    return false;
  }

  // With CDC-on-boot the USB stack enumerates before setup() runs, when this LUN has no
  // media, geometry or callbacks yet. The host sees an empty card reader and takes its
  // time re-polling, so drop off the bus and come back now that the disk is real.
  tud_disconnect();
  delay(150);
  msc.mediaPresent(true);
  tud_connect();

  Serial.println("USB Mass Storage ready, waiting for the host.");
  return true;
}

void usb_loop() {
  delay(25);  // feed WDT; button poll needs no more than this

  static NomadBootButton button;
  static bool ejectPending = false;
  static uint32_t ejectAt = 0;
  const uint32_t now = millis();
  if (s_ejectRequested.exchange(false) && !ejectPending) {
    ejectAt = now;
    ejectPending = true;
  }
  if (ejectPending) {
    if (now - ejectAt >= 500) usbExitToMedia();
    return;
  }

  if (button.update(digitalRead(NomadBoard::kActionButton) == LOW, now) != NomadBootButton::Action::None) {
    usbExitToMedia();
  }
}
