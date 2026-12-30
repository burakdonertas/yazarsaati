#pragma once
#include <Arduino.h>

enum ClockTheme : uint8_t {
  THEME_PAPER = 0,   // Kitap Sayfası (warm cream paper, black ink)
  THEME_SEPIA = 1,   // Sepya (aged parchment, espresso & burgundy ink)
  THEME_NIGHT = 2,   // Gece (matte black, warm ivory & amber ink)
};

enum RotationMode : uint8_t {
  ROT_PORTRAIT     = 0,  // 240x320 (USB bottom)
  ROT_LANDSCAPE    = 1,  // 320x240
  ROT_PORTRAIT_INV = 2,  // 240x320 inverted
  ROT_LANDSCAPE_INV= 3,  // 320x240 inverted
  ROT_AUTO_IMU     = 4,  // Automatic via QMI8658 accelerometer
};

struct AppConfig {
  String wifiSsid;
  String wifiPass;
  uint8_t theme         = THEME_PAPER;
  uint8_t brightness    = 80;     // 10..100
  bool autoNight        = true;   // Auto dim & night theme 23:00-07:00
  uint8_t nightStartHr  = 23;
  uint8_t nightEndHr    = 7;
  uint8_t nightBright   = 18;     // Brightness % during night mode
  bool showDigitalClock = true;   // Subtle digital time overlay
  bool demoMode         = false;  // Live clock by default; Demo mode toggleable in menu
  uint8_t rotationMode  = ROT_AUTO_IMU;
  int16_t tzOffsetMin   = 180;    // UTC+3 Türkiye (TRT)
};

class ConfigStore {
public:
  void begin();
  void load(AppConfig &cfg);
  void save(const AppConfig &cfg);
  void saveWifi(const String &ssid, const String &pass);
  void clearWifi();
};

extern ConfigStore g_configStore;
extern AppConfig g_cfg;
