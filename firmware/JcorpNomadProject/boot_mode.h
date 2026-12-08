// boot_mode.h
#ifndef BOOT_MODE_H
#define BOOT_MODE_H

#include <Arduino.h>
#include <Preferences.h>

// Boot modes
#define MEDIA_MODE 0
#define USB_MODE   1

// NVS namespace/key
static constexpr const char* BOOT_NS  = "boot";
static constexpr const char* BOOT_KEY = "mode";

static inline void set_boot_mode(int mode) {
  Preferences prefs;
  if (prefs.begin(BOOT_NS, false)) {
    prefs.putUChar(BOOT_KEY, static_cast<uint8_t>(mode));
    prefs.end();
  }
}

static inline int get_boot_mode() {
  Preferences prefs;
  uint8_t mode = MEDIA_MODE;
  if (prefs.begin(BOOT_NS, true)) {
    mode = prefs.getUChar(BOOT_KEY, MEDIA_MODE);
    prefs.end();
  }
  return mode;
}

static inline void clear_boot_mode() {
  set_boot_mode(MEDIA_MODE);
}

// Persist before the host can modify the card. A power cut may prevent eject.
static constexpr const char* REINDEX_KEY = "needs_reindex";

static inline bool set_needs_reindex_flag() {
  Preferences prefs;
  if (!prefs.begin(BOOT_NS, false)) return false;
  const bool stored = prefs.putBool(REINDEX_KEY, true) != 0;
  prefs.end();
  return stored;
}

static inline bool get_needs_reindex_flag() {
  Preferences prefs;
  bool needsReindex = false;
  if (prefs.begin(BOOT_NS, true)) {
    needsReindex = prefs.getBool(REINDEX_KEY, false);
    prefs.end();
  }
  return needsReindex;
}

static inline void clear_needs_reindex_flag() {
  Preferences prefs;
  if (prefs.begin(BOOT_NS, false)) {
    prefs.putBool(REINDEX_KEY, false);
    prefs.end();
  }
}

// one-shot "join home wifi on next boot" flag from the admin WiFi Mode popup.
// NVS so it survives soft restarts and crashes, but boot clears it on a
// power-on reset, so unplug/replug is always the way back to hotspot mode.
static constexpr const char* STA_ONCE_KEY = "sta_once";

static inline void set_sta_once_flag() {
  Preferences prefs;
  if (prefs.begin(BOOT_NS, false)) {
    prefs.putBool(STA_ONCE_KEY, true);
    prefs.end();
  }
}

static inline bool get_sta_once_flag() {
  Preferences prefs;
  bool staOnce = false;
  if (prefs.begin(BOOT_NS, true)) {
    staOnce = prefs.getBool(STA_ONCE_KEY, false);
    prefs.end();
  }
  return staOnce;
}

static inline void clear_sta_once_flag() {
  Preferences prefs;
  if (prefs.begin(BOOT_NS, false)) {
    prefs.putBool(STA_ONCE_KEY, false);
    prefs.end();
  }
}

#endif // BOOT_MODE_H
