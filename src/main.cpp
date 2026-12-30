#include <Arduino.h>
#include <sys/time.h>
#include <time.h>
#include "board_pins.h"
#include "config_store.h"
#include "hardware_bsp.h"
#include "quote_db.h"
#include "ui_clock.h"
#include "web_portal.h"

// ---------------------------------------------------------------------------
// Runtime Clock State
// ---------------------------------------------------------------------------
static QuoteEntry s_currentQuote;
static int s_displayedMinute = -1;
static int s_variantIndex    = 0;
static bool s_previewMode    = false;
static int s_previewMinute   = 21 * 60 + 45;
static int s_demoIndex       = 0;        // Index inside pure Turkish-author /demo_tr.tsv
static bool s_prevDemoMode   = true;

// Fallback local clock base (initialized from compile time __TIME__ until NTP syncs)
static int s_fallbackStartSec = 21 * 3600 + 45 * 60;
static uint32_t s_fallbackEpochMs = 0;
static bool s_manualTimeOverride  = false;
static String s_serialCmdBuf;

static uint32_t s_lastStatusMs = 0;
static uint32_t s_lastImuMs    = 0;
static int8_t s_pendingImuRot  = -1;
static uint8_t s_imuStableCnt  = 0;
static bool s_nightActive      = false;
static bool s_nightManualOverride = false;
static bool s_prevAutoNight    = true;

// Deferred rotation switch (NEVER rebuild LVGL screen synchronously inside a touch callback!)
static int8_t s_deferredRotation = -1;
static bool s_bootBtnPrev        = true;
static uint32_t s_bootBtnDownMs  = 0;

static void initCompileFallbackTime() {
  // Parse __TIME__ ("HH:MM:SS") so the clock immediately displays a sensible local time
  int hh = 21, mm = 45, ss = 0;
  if (sscanf(__TIME__, "%d:%d:%d", &hh, &mm, &ss) == 3) {
    s_fallbackStartSec = hh * 3600 + mm * 60 + ss;
  }
  s_fallbackEpochMs = millis();
}

static int getRealMinuteOfDay() {
  if (g_portal.isNtpSynced() && !s_manualTimeOverride) {
    struct tm tmNow;
    if (getLocalTime(&tmNow, 10)) {
      return tmNow.tm_hour * 60 + tmNow.tm_min;
    }
  }
  uint32_t elapsedSec = (millis() - s_fallbackEpochMs) / 1000;
  uint32_t totalSec = (s_fallbackStartSec + elapsedSec) % 86400;
  return (int)(totalSec / 60);
}

static int getActiveMinute() {
  if (s_previewMode) return s_previewMinute;
  if (g_cfg.demoMode) return s_currentQuote.actualMinute;
  return getRealMinuteOfDay();
}

static bool isWithinNightHours(int minuteOfDay) {
  int hr = (minuteOfDay / 60) % 24;
  int start = g_cfg.nightStartHr;
  int end = g_cfg.nightEndHr;
  if (start > end) {
    return (hr >= start || hr < end);
  }
  return (hr >= start && hr < end);
}

static void applyEffectiveThemeAndBrightness() {
  int curMin = getRealMinuteOfDay();
  bool inNightWindow = isWithinNightHours(curMin);
  if (!inNightWindow) {
    s_nightManualOverride = false;  // Reset override automatically in the morning
  }
  bool shouldNight = g_cfg.autoNight && inNightWindow && !s_nightManualOverride;
  s_nightActive = shouldNight;

  uint8_t effTheme = shouldNight ? THEME_NIGHT : g_cfg.theme;
  uint8_t effBright = shouldNight ? g_cfg.nightBright : g_cfg.brightness;

  if (g_bsp.lvglLock(100)) {
    g_ui.applyTheme(effTheme);
    g_bsp.lvglUnlock();
  }
  g_bsp.setBacklight(effBright);
}

static void refreshQuoteDisplay(bool animate) {
  int targetMin = 0;
  if (g_cfg.demoMode && !s_previewMode) {
    g_quoteDb.getDemoQuote(s_demoIndex, s_currentQuote);
    targetMin = s_currentQuote.actualMinute;
  } else {
    targetMin = s_previewMode ? s_previewMinute : getRealMinuteOfDay();
    g_quoteDb.getQuote(targetMin, s_variantIndex, s_currentQuote);
  }
  s_displayedMinute = targetMin;

  if (g_bsp.lvglLock(200)) {
    g_ui.showQuote(s_currentQuote, animate);
    g_ui.updateStatus(targetMin,
                      g_portal.isWifiConnected(),
                      g_portal.isApMode(),
                      g_portal.isNtpSynced() && !s_manualTimeOverride,
                      g_portal.ipString(),
                      s_previewMode,
                      g_bsp.readBatteryVoltage());
    g_bsp.lvglUnlock();
  }
  Serial.printf("[Clock] %02d:%02d (%s) -> \"%s\" — %s, %s\n",
                targetMin / 60, targetMin % 60,
                s_currentQuote.isFallback ? "nearest" : "exact",
                s_currentQuote.timePhrase.c_str(),
                s_currentQuote.title.c_str(),
                s_currentQuote.author.c_str());
}

static void requestRotation(uint8_t targetRot) {
  targetRot &= 0x03;
  if (targetRot != g_bsp.getRotation()) {
    s_deferredRotation = (int8_t)targetRot;
  }
}

static void applyConfiguredRotation() {
  if (g_cfg.rotationMode == ROT_AUTO_IMU) {
    int8_t det = g_bsp.detectImuRotation();
    if (det >= 0) requestRotation((uint8_t)det);
    return;
  }
  requestRotation(g_cfg.rotationMode & 0x03);
}

static uint16_t currentThemeClearColor565() {
  uint8_t t = s_nightActive ? THEME_NIGHT : g_cfg.theme;
  if (t == THEME_NIGHT) return 0x1082;  // Matte dark charcoal
  if (t == THEME_SEPIA) return 0xEF39;  // Sepia parchment
  return 0xF79E;                        // Warm paper
}

static void processDeferredRotation() {
  if (s_deferredRotation < 0) return;
  uint8_t rot = (uint8_t)(s_deferredRotation & 0x03);
  s_deferredRotation = -1;

  if (rot == g_bsp.getRotation()) return;
  if (g_bsp.lvglLock(300)) {
    g_bsp.setRotation(rot, currentThemeClearColor565());
    g_ui.rebuildForOrientation();
    g_bsp.lvglUnlock();
  }
  refreshQuoteDisplay(false);
  if (g_bsp.lvglLock(200)) {
    lv_refr_now(nullptr);
    g_bsp.lvglUnlock();
  }
}

// ---------------------------------------------------------------------------
// Callbacks shared between Touch UI and Web Portal
// ---------------------------------------------------------------------------
static void cbNextQuote() {
  int cnt = g_quoteDb.getVariantCount(getActiveMinute());
  if (cnt > 1) {
    s_variantIndex = (s_variantIndex + 1) % cnt;
    refreshQuoteDisplay(true);
  } else {
    // If only 1 quote for this minute, gently advance preview +1 min on swipe? Keep stable unless preview mode!
    refreshQuoteDisplay(true);
  }
}

static void cbPrevQuote() {
  int cnt = g_quoteDb.getVariantCount(getActiveMinute());
  if (cnt > 1) {
    s_variantIndex = (s_variantIndex - 1 + cnt) % cnt;
    refreshQuoteDisplay(true);
  }
}

static void cbDemoStep(int dir) {
  s_previewMode = false;
  int total = g_quoteDb.getDemoCount();
  if (total > 0) {
    s_demoIndex = ((s_demoIndex + dir) % total + total) % total;
  }
  refreshQuoteDisplay(true);
}

static void cbPreviewMinute(int minuteOfDay) {
  s_previewMode = true;
  s_previewMinute = ((minuteOfDay % 1440) + 1440) % 1440;
  s_variantIndex = 0;
  refreshQuoteDisplay(true);
}

static void cbPreviewRandom() {
  s_previewMode = true;
  s_previewMinute = (int)(esp_random() % 1440);
  s_variantIndex = 0;
  refreshQuoteDisplay(true);
}

static void cbExitPreview() {
  s_previewMode = false;
  s_variantIndex = 0;
  refreshQuoteDisplay(true);
}

static void cbManualVisualOverride() {
  if (isWithinNightHours(getRealMinuteOfDay())) {
    s_nightManualOverride = true;
  }
}

static void cbConfigChanged() {
  if (g_cfg.autoNight != s_prevAutoNight) {
    s_prevAutoNight = g_cfg.autoNight;
    s_nightManualOverride = false;  // Explicitly toggling Gece Modu applies immediately
  }
  g_configStore.save(g_cfg);
  applyConfiguredRotation();
  applyEffectiveThemeAndBrightness();
  if (g_cfg.demoMode != s_prevDemoMode) {
    s_prevDemoMode = g_cfg.demoMode;
    s_previewMode = false;
    s_variantIndex = 0;
    refreshQuoteDisplay(true);
    return;
  }
  if (g_bsp.lvglLock(100)) {
    g_ui.updateStatus(getActiveMinute(),
                      g_portal.isWifiConnected(),
                      g_portal.isApMode(),
                      g_portal.isNtpSynced() && !s_manualTimeOverride,
                      g_portal.ipString(),
                      s_previewMode,
                      g_bsp.readBatteryVoltage());
    g_bsp.lvglUnlock();
  }
}

static void cbResetWifi() {
  g_cfg.wifiSsid = "";
  g_cfg.wifiPass = "";
  g_configStore.clearWifi();
  g_portal.startApPortal();
  if (g_bsp.lvglLock(100)) {
    g_ui.updateStatus(getActiveMinute(), false, true, false, g_portal.ipString(),
                      s_previewMode, g_bsp.readBatteryVoltage());
    g_bsp.lvglUnlock();
  }
}

static void cbManualTimeSet(int hour, int minute, int second) {
  s_fallbackStartSec = ((hour % 24) * 3600 + (minute % 60) * 60 + (second % 60) + 86400) % 86400;
  s_fallbackEpochMs = millis();
  // Only suppress NTP if already NTP-synced; when offline, allow NTP to take over once Wi-Fi joins
  s_manualTimeOverride = g_portal.isNtpSynced();
  s_previewMode = false;
  if (g_cfg.demoMode) {
    g_cfg.demoMode = false;
    s_prevDemoMode = false;
    g_configStore.save(g_cfg);
  }
  s_variantIndex = 0;
  refreshQuoteDisplay(true);
}

static void cbAdjustClock(int deltaMin) {
  int curMin = getRealMinuteOfDay();
  int newMin = ((curMin + deltaMin) % 1440 + 1440) % 1440;
  cbManualTimeSet(newMin / 60, newMin % 60, 0);
}

static void handleSerialCommands() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      s_serialCmdBuf.trim();
      if (s_serialCmdBuf.startsWith("TIME ")) {
        int hh = 0, mm = 0, ss = 0;
        if (sscanf(s_serialCmdBuf.c_str() + 5, "%d:%d:%d", &hh, &mm, &ss) >= 2) {
          cbManualTimeSet(constrain(hh, 0, 23), constrain(mm, 0, 59), constrain(ss, 0, 59));
          Serial.printf("[Serial] Clock synced -> %02d:%02d:%02d\n", hh, mm, ss);
        }
      } else if (s_serialCmdBuf.startsWith("WIFI ")) {
        String rest = s_serialCmdBuf.substring(5);
        int sep = rest.indexOf('|');
        if (sep > 0) {
          String ssid = rest.substring(0, sep);
          String pass = rest.substring(sep + 1);
          ssid.trim();
          g_cfg.wifiSsid = ssid;
          g_cfg.wifiPass = pass;
          g_configStore.saveWifi(ssid, pass);
          s_manualTimeOverride = false;
          Serial.printf("[Serial] Wi-Fi saved '%s', connecting...\n", ssid.c_str());
          g_portal.reconnectWifi();
        }
      }
      s_serialCmdBuf = "";
    } else if (s_serialCmdBuf.length() < 160) {
      s_serialCmdBuf += c;
    }
  }
}

// ---------------------------------------------------------------------------
// Setup & Main Loop
// ---------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(400);
  Serial.println("\n==========================================");
  Serial.println("  YAZAR SAATI — Turkce Edebiyat Saati");
  Serial.println("  Waveshare ESP32-S3-Touch-LCD-2 (240x320)");
  Serial.println("==========================================");

  initCompileFallbackTime();

  g_configStore.begin();
  g_configStore.load(g_cfg);

  pinMode(PIN_BOOT_BTN, INPUT_PULLUP);

  uint8_t bootRot = (g_cfg.rotationMode == ROT_AUTO_IMU) ? ROT_PORTRAIT : (g_cfg.rotationMode & 0x03);
  if (!g_bsp.begin(bootRot)) {
    Serial.println("[Main] Fatal: Hardware BSP init failed");
    while (true) delay(1000);
  }

  // Log initial IMU reading and adopt physical board orientation immediately if Auto mode
  if (g_bsp.isImuOk()) {
    float ax = 0, ay = 0, az = 0;
    if (g_bsp.readAccel(ax, ay, az)) {
      Serial.printf("[IMU] Boot accel: ax=%.2fg ay=%.2fg az=%.2fg\n", ax, ay, az);
    }
    if (g_cfg.rotationMode == ROT_AUTO_IMU) {
      int8_t det = g_bsp.detectImuRotation();
      if (det >= 0 && det != (int8_t)bootRot) {
        g_bsp.setRotation((uint8_t)det);
      }
    }
  }

  g_quoteDb.begin();
  s_prevDemoMode = g_cfg.demoMode;
  s_prevAutoNight = g_cfg.autoNight;
  s_demoIndex = 0;

  UiCallbacks uiCbs;
  uiCbs.onNextQuote     = cbNextQuote;
  uiCbs.onPrevQuote     = cbPrevQuote;
  uiCbs.onDemoStep      = cbDemoStep;
  uiCbs.onAdjustClock   = cbAdjustClock;
  uiCbs.onConfigChanged = cbConfigChanged;
  uiCbs.onManualVisualOverride = cbManualVisualOverride;
  uiCbs.onResetWifi     = cbResetWifi;

  if (g_bsp.lvglLock(-1)) {
    g_ui.begin(uiCbs);
    g_bsp.lvglUnlock();
  }

  PortalHooks pHooks;
  pHooks.onPreviewMinute = cbPreviewMinute;
  pHooks.onPreviewRandom = cbPreviewRandom;
  pHooks.onLiveMode      = cbExitPreview;
  pHooks.onConfigUpdated = cbConfigChanged;
  pHooks.onManualTimeSet = cbManualTimeSet;
  pHooks.getCurrentQuote = []() -> const QuoteEntry & { return s_currentQuote; };
  pHooks.getCurrentMinute = getActiveMinute;
  pHooks.isPreviewMode    = []() { return s_previewMode; };
  g_portal.begin(pHooks);

  // Render first literary quote BEFORE turning backlight on -> crisp zero-flicker reveal!
  applyEffectiveThemeAndBrightness();
  refreshQuoteDisplay(false);
  g_bsp.tickLvgl();
  delay(20);
  g_bsp.setBacklight(s_nightActive ? g_cfg.nightBright : g_cfg.brightness);

  Serial.printf("[Main] Boot complete! Free Heap=%u KB, Free PSRAM=%u KB\n",
                (unsigned)(ESP.getFreeHeap() / 1024),
                (unsigned)(ESP.getFreePsram() / 1024));
}

void loop() {
  handleSerialCommands();
  g_bsp.tickLvgl();
  processDeferredRotation();
  g_portal.loop();

  uint32_t nowMs = millis();

  // Onboard BOOT button (GPIO 0): short tap cycles 0° -> 90° -> 180° -> 270° manually!
  bool btnNow = digitalRead(PIN_BOOT_BTN);
  if (!btnNow && s_bootBtnPrev) {
    s_bootBtnDownMs = nowMs;
  } else if (btnNow && !s_bootBtnPrev && (nowMs - s_bootBtnDownMs > 40) && (nowMs - s_bootBtnDownMs < 1200)) {
    uint8_t nextRot = (g_bsp.getRotation() + 1) & 0x03;
    g_cfg.rotationMode = nextRot;
    g_configStore.save(g_cfg);
    requestRotation(nextRot);
    Serial.printf("[Btn] Manual rotate -> %u\n", nextRot);
  }
  s_bootBtnPrev = btnNow;

  // Check for minute rollover every second
  if (nowMs - s_lastStatusMs >= 1000) {
    s_lastStatusMs = nowMs;

    int activeMin = getActiveMinute();
    if (!s_previewMode && !g_cfg.demoMode && activeMin != s_displayedMinute) {
      // Pick a deterministic/fresh variant for the new minute
      int cnt = g_quoteDb.getVariantCount(activeMin);
      s_variantIndex = (cnt > 1) ? (int)(esp_random() % cnt) : 0;
      applyEffectiveThemeAndBrightness();
      refreshQuoteDisplay(true);
    } else {
      // Keep status bar & auto-night state fresh
      bool inNight = isWithinNightHours(getRealMinuteOfDay());
      if (!inNight) s_nightManualOverride = false;
      bool shouldNight = g_cfg.autoNight && inNight && !s_nightManualOverride;
      if (shouldNight != s_nightActive) {
        applyEffectiveThemeAndBrightness();
      }
      if (g_bsp.lvglLock(50)) {
        g_ui.updateStatus(activeMin,
                          g_portal.isWifiConnected(),
                          g_portal.isApMode(),
                          g_portal.isNtpSynced() && !s_manualTimeOverride,
                          g_portal.ipString(),
                          s_previewMode,
                          g_bsp.readBatteryVoltage());
        g_bsp.lvglUnlock();
      }
    }
  }

  // Automatic IMU rotation (Portrait 0°/180° & Landscape 90°/270°) with smooth debounce
  if (g_cfg.rotationMode == ROT_AUTO_IMU && g_bsp.isImuOk() && (nowMs - s_lastImuMs >= 200)) {
    s_lastImuMs = nowMs;
    int8_t det = g_bsp.detectImuRotation();
    if (det >= 0 && det != (int8_t)g_bsp.getRotation()) {
      if (det == s_pendingImuRot) {
        if (++s_imuStableCnt >= 2) {
          s_imuStableCnt = 0;
          float ax = 0, ay = 0, az = 0;
          g_bsp.readAccel(ax, ay, az);
          Serial.printf("[IMU] Auto-rotate -> rot=%d (ax=%.2f ay=%.2f az=%.2f)\n",
                        (int)det, ax, ay, az);
          requestRotation((uint8_t)det);
        }
      } else {
        s_pendingImuRot = det;
        s_imuStableCnt = 1;
      }
    } else {
      s_imuStableCnt = 0;
    }
  }

  delay(4);
}
