#pragma once
#include <Arduino.h>
#include "quote_db.h"

struct PortalHooks {
  void (*onPreviewMinute)(int minuteOfDay) = nullptr;
  void (*onPreviewRandom)() = nullptr;
  void (*onLiveMode)() = nullptr;
  void (*onConfigUpdated)() = nullptr;
  void (*onManualTimeSet)(int hour, int minute, int second) = nullptr;
  const QuoteEntry &(*getCurrentQuote)() = nullptr;
  int (*getCurrentMinute)() = nullptr;
  bool (*isPreviewMode)() = nullptr;
};

class WebPortal {
public:
  void begin(const PortalHooks &hooks);
  void loop();
  void startApPortal();
  void reconnectWifi();

  bool isWifiConnected() const;
  bool isApMode() const { return _apMode; }
  bool isNtpSynced() const { return _ntpSynced; }
  String ipString() const;

private:
  PortalHooks _hooks;
  bool _apMode = false;
  bool _connecting = false;
  bool _ntpSynced = false;
  bool _mdnsStarted = false;
  uint32_t _connectStartMs = 0;
  uint32_t _lastNtpCheckMs = 0;

  void setupRoutes();
  void configureNtp();
  void handleRoot();
  void handleGetState();
  void handlePostPreview();
  void handlePostConfig();
  void handlePostQuote();
  void handleGetScan();
  void handlePostWifi();
  void handlePostTime();
};

extern WebPortal g_portal;
