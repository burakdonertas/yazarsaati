#pragma once
#include <Arduino.h>
#include <lvgl.h>
#include "quote_db.h"
#include "config_store.h"

struct UiCallbacks {
  void (*onNextQuote)()          = nullptr;
  void (*onPrevQuote)()          = nullptr;
  void (*onDemoStep)(int dir)    = nullptr;
  void (*onAdjustClock)(int deltaMin) = nullptr;
  void (*onConfigChanged)()      = nullptr;
  void (*onManualVisualOverride)() = nullptr;
  void (*onResetWifi)()          = nullptr;
};

class ClockUI {
public:
  void begin(const UiCallbacks &cbs);
  void rebuildForOrientation();
  void applyTheme(uint8_t themeId);
  void showQuote(const QuoteEntry &q, bool animate = true);
  void updateStatus(int currentMinute, bool wifiConnected, bool apMode,
                    bool ntpSynced, const String &ipText, bool previewMode, float batteryV);
  void openSettings(bool animate = true);
  void closeSettings(bool animate = true);
  bool isSettingsOpen() const;

private:
  UiCallbacks _cbs;
  uint8_t _activeTheme = THEME_PAPER;
  QuoteEntry _lastQuote;
  bool _hasQuote = false;
  bool _previewMode = false;
  bool _wifiConnected = false;
  bool _apMode = false;
  bool _ntpSynced = false;
  int _lastMinute = 0;
  String _ipText;
  lv_coord_t _quoteAreaW = 208;
  lv_coord_t _quoteAreaH = 220;

  // Pull-down shade gesture & animation state
  bool _shadeOpen       = false;
  bool _draggingOpen    = false;
  bool _draggingClose   = false;
  bool _dragMoved       = false;
  lv_coord_t _dragStartY = 0;
  lv_coord_t _sheetH     = 260;

  // Main book-page objects
  lv_obj_t *_scr          = nullptr;
  lv_obj_t *_pageRoot     = nullptr;
  lv_obj_t *_topPullPill  = nullptr;
  lv_obj_t *_topBar       = nullptr;
  lv_obj_t *_lblStatus    = nullptr;
  lv_obj_t *_lblDigital   = nullptr;
  lv_obj_t *_quoteWrap    = nullptr;
  lv_obj_t *_spanGroup    = nullptr;
  lv_span_t *_spanBefore  = nullptr;
  lv_span_t *_spanTime    = nullptr;
  lv_span_t *_spanAfter   = nullptr;
  lv_obj_t *_footerWrap   = nullptr;
  lv_obj_t *_divider      = nullptr;
  lv_obj_t *_lblBook      = nullptr;
  lv_obj_t *_lblAuthor    = nullptr;
  lv_obj_t *_lblVariant   = nullptr;

  // Top pull-down settings shade
  lv_obj_t *_settingsBg    = nullptr;
  lv_obj_t *_settingsSheet = nullptr;
  lv_obj_t *_settingsBody  = nullptr;
  lv_obj_t *_sheetHandleZone = nullptr;
  lv_obj_t *_sheetHandlePill = nullptr;
  lv_obj_t *_sliderBright  = nullptr;
  lv_obj_t *_lblBrightVal  = nullptr;
  lv_obj_t *_lblClockSet   = nullptr;
  lv_obj_t *_btnClockAdj[4]= {nullptr, nullptr, nullptr, nullptr};
  lv_obj_t *_swDigital     = nullptr;
  lv_obj_t *_swAutoNight   = nullptr;
  lv_obj_t *_swDemoMode    = nullptr;
  lv_obj_t *_lblNetInfo    = nullptr;
  lv_obj_t *_btnTheme[3]   = {nullptr, nullptr, nullptr};
  lv_obj_t *_btnRot[3]     = {nullptr, nullptr, nullptr};

  void createMainPage();
  void createSettingsShade();
  void refreshSettingsControls();
  void fitQuoteTypography();
  void setShadeOffset(lv_coord_t yPos);

  static void pageEventCb(lv_event_t *e);
  static void handleCloseEventCb(lv_event_t *e);
  static void settingsEventCb(lv_event_t *e);
  static void shadeAnimExecCb(void *obj, int32_t v);
  static void shadeCloseReadyCb(lv_anim_t *a);
};

extern ClockUI g_ui;
