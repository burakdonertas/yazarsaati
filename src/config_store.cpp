#include "config_store.h"
#include <Preferences.h>

ConfigStore g_configStore;
AppConfig g_cfg;

static const char *NVS_NS = "yazarsaati";

void ConfigStore::begin() {
  // Preferences opens per operation for safety
}

void ConfigStore::load(AppConfig &cfg) {
  Preferences prefs;
  if (!prefs.begin(NVS_NS, true)) {
    return;
  }
  cfg.wifiSsid         = prefs.getString("ssid", "");
  cfg.wifiPass         = prefs.getString("pass", "");
  cfg.theme            = prefs.getUChar("theme", THEME_PAPER);
  if (cfg.theme > THEME_NIGHT) cfg.theme = THEME_PAPER;
  cfg.brightness       = constrain((int)prefs.getUChar("bright", 80), 10, 100);
  cfg.autoNight        = prefs.getBool("autonight", true);
  cfg.nightStartHr     = prefs.getUChar("nstart", 23) % 24;
  cfg.nightEndHr       = prefs.getUChar("nend", 7) % 24;
  cfg.nightBright      = constrain((int)prefs.getUChar("nbright", 18), 5, 60);
  cfg.showDigitalClock = prefs.getBool("digital", true);
  // Use "demo2" key so live real-time clock activates by default cleanly
  cfg.demoMode         = prefs.getBool("demo2", false);
  // Use "rot2" key so updated Auto-IMU default activates cleanly on existing boards
  cfg.rotationMode     = prefs.getUChar("rot2", ROT_AUTO_IMU);
  if (cfg.rotationMode > ROT_AUTO_IMU) cfg.rotationMode = ROT_AUTO_IMU;
  cfg.tzOffsetMin      = prefs.getShort("tzmin", 180);
  prefs.end();
}

void ConfigStore::save(const AppConfig &cfg) {
  Preferences prefs;
  if (!prefs.begin(NVS_NS, false)) {
    return;
  }
  prefs.putUChar("theme", cfg.theme);
  prefs.putUChar("bright", cfg.brightness);
  prefs.putBool("autonight", cfg.autoNight);
  prefs.putUChar("nstart", cfg.nightStartHr);
  prefs.putUChar("nend", cfg.nightEndHr);
  prefs.putUChar("nbright", cfg.nightBright);
  prefs.putBool("digital", cfg.showDigitalClock);
  prefs.putBool("demo2", cfg.demoMode);
  prefs.putUChar("rot2", cfg.rotationMode);
  prefs.putShort("tzmin", cfg.tzOffsetMin);
  prefs.end();
}

void ConfigStore::saveWifi(const String &ssid, const String &pass) {
  Preferences prefs;
  if (!prefs.begin(NVS_NS, false)) {
    return;
  }
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
}

void ConfigStore::clearWifi() {
  Preferences prefs;
  if (!prefs.begin(NVS_NS, false)) {
    return;
  }
  prefs.remove("ssid");
  prefs.remove("pass");
  prefs.end();
}
