#include "ui_clock.h"
#include "hardware_bsp.h"
#include "fonts/yazar_fonts.h"

ClockUI g_ui;

struct ThemePalette {
  uint32_t bg;
  uint32_t bodyText;
  uint32_t timeText;
  uint32_t mutedText;
  uint32_t ruleColor;
  uint32_t cardBg;
  uint32_t cardBorder;
  uint32_t accent;
  uint32_t btnBg;
};

static const ThemePalette PALETTES[3] = {
  // 0: Kâğıt (Author Clock warm book paper + crisp black ink)
  {
    .bg         = 0xF5F0E6,
    .bodyText   = 0x2F2C28,
    .timeText   = 0x0B0A09,
    .mutedText  = 0x7A7267,
    .ruleColor  = 0xCFC6B8,
    .cardBg     = 0xFBF8F2,
    .cardBorder = 0xD8CFC0,
    .accent     = 0x2C2620,
    .btnBg      = 0xEAE2D3,
  },
  // 1: Sepya (Aged literary parchment + deep literary burgundy bold time)
  {
    .bg         = 0xEFE4CE,
    .bodyText   = 0x3D2E1E,
    .timeText   = 0x7D1E1E,
    .mutedText  = 0x7C6750,
    .ruleColor  = 0xC9B79A,
    .cardBg     = 0xF6EDD9,
    .cardBorder = 0xCDBB9E,
    .accent     = 0x7D1E1E,
    .btnBg      = 0xE2D3B7,
  },
  // 2: Gece (Matte dark charcoal + warm ivory + soft amber time)
  {
    .bg         = 0x111215,
    .bodyText   = 0xC8C0B4,
    .timeText   = 0xF0C674,
    .mutedText  = 0x78726A,
    .ruleColor  = 0x2F3036,
    .cardBg     = 0x1A1C21,
    .cardBorder = 0x32353E,
    .accent     = 0xD8A752,
    .btnBg      = 0x262930,
  },
};

struct FontTier {
  const lv_font_t *reg;
  const lv_font_t *bold;
  int8_t lineSpace;
};

static const FontTier FONT_TIERS[] = {
  { &font_literata_reg_22, &font_literata_bold_22, 4 },
  { &font_literata_reg_18, &font_literata_bold_18, 3 },
  { &font_literata_reg_15, &font_literata_bold_15, 2 },
  { &font_literata_reg_13, &font_literata_bold_13, 2 },
};

static void fadeOpaCb(void *obj, int32_t v) {
  lv_obj_set_style_opa((lv_obj_t *)obj, (lv_opa_t)v, 0);
}

void ClockUI::begin(const UiCallbacks &cbs) {
  _cbs = cbs;
  _activeTheme = g_cfg.theme;
  _shadeOpen = false;
  _draggingOpen = false;
  _draggingClose = false;

  _scr = lv_scr_act();
  lv_obj_clear_flag(_scr, LV_OBJ_FLAG_SCROLLABLE);

  createMainPage();
  createSettingsShade();
  applyTheme(_activeTheme);
}

void ClockUI::createMainPage() {
  uint16_t W = g_bsp.width();
  uint16_t H = g_bsp.height();
  bool landscape = (W > H);
  int padX = landscape ? 22 : 16;

  _pageRoot = lv_obj_create(_scr);
  lv_obj_remove_style_all(_pageRoot);
  lv_obj_set_size(_pageRoot, W, H);
  lv_obj_set_pos(_pageRoot, 0, 0);
  lv_obj_add_flag(_pageRoot, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(_pageRoot, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_opa(_pageRoot, LV_OPA_COVER, 0);
  lv_obj_add_event_cb(_pageRoot, pageEventCb, LV_EVENT_PRESSED, this);
  lv_obj_add_event_cb(_pageRoot, pageEventCb, LV_EVENT_PRESSING, this);
  lv_obj_add_event_cb(_pageRoot, pageEventCb, LV_EVENT_RELEASED, this);
  lv_obj_add_event_cb(_pageRoot, pageEventCb, LV_EVENT_SHORT_CLICKED, this);
  lv_obj_add_event_cb(_pageRoot, pageEventCb, LV_EVENT_GESTURE, this);

  // Subtle pull-down handle indicator centered at the very top edge
  _topPullPill = lv_obj_create(_pageRoot);
  lv_obj_remove_style_all(_topPullPill);
  lv_obj_set_size(_topPullPill, 32, 3);
  lv_obj_set_style_radius(_topPullPill, 2, 0);
  lv_obj_set_style_bg_opa(_topPullPill, LV_OPA_70, 0);
  lv_obj_align(_topPullPill, LV_ALIGN_TOP_MID, 0, 4);
  lv_obj_clear_flag(_topPullPill, LV_OBJ_FLAG_CLICKABLE);

  // Quiet top status bar
  _topBar = lv_obj_create(_pageRoot);
  lv_obj_remove_style_all(_topBar);
  lv_obj_set_size(_topBar, W - 2 * padX, 18);
  lv_obj_align(_topBar, LV_ALIGN_TOP_MID, 0, 10);
  lv_obj_clear_flag(_topBar, LV_OBJ_FLAG_CLICKABLE);

  _lblStatus = lv_label_create(_topBar);
  lv_obj_set_style_text_font(_lblStatus, &font_literata_med_12, 0);
  lv_label_set_text(_lblStatus, "•");
  lv_obj_align(_lblStatus, LV_ALIGN_LEFT_MID, 0, 0);

  _lblDigital = lv_label_create(_topBar);
  lv_obj_set_style_text_font(_lblDigital, &font_literata_med_12, 0);
  lv_label_set_text(_lblDigital, "");
  lv_obj_align(_lblDigital, LV_ALIGN_RIGHT_MID, 0, 0);

  // Footer attribution area (pure book page footer, never obscured)
  int footerH = landscape ? 40 : 52;
  _footerWrap = lv_obj_create(_pageRoot);
  lv_obj_remove_style_all(_footerWrap);
  lv_obj_set_size(_footerWrap, W - 2 * padX, footerH);
  lv_obj_align(_footerWrap, LV_ALIGN_BOTTOM_MID, 0, landscape ? -7 : -10);
  lv_obj_clear_flag(_footerWrap, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(_footerWrap, LV_OBJ_FLAG_SCROLLABLE);

  _divider = lv_obj_create(_footerWrap);
  lv_obj_remove_style_all(_divider);
  lv_obj_set_size(_divider, landscape ? 44 : 38, 1);
  lv_obj_set_style_bg_opa(_divider, LV_OPA_COVER, 0);
  lv_obj_align(_divider, LV_ALIGN_TOP_LEFT, 0, 0);

  _lblBook = lv_label_create(_footerWrap);
  lv_obj_set_style_text_font(_lblBook, &font_literata_italic_13, 0);
  lv_label_set_long_mode(_lblBook, LV_LABEL_LONG_DOT);
  lv_obj_set_width(_lblBook, W - 2 * padX - 36);
  lv_obj_align(_lblBook, LV_ALIGN_TOP_LEFT, 0, landscape ? 5 : 7);
  lv_label_set_text(_lblBook, "");

  _lblAuthor = lv_label_create(_footerWrap);
  lv_obj_set_style_text_font(_lblAuthor, &font_literata_med_12, 0);
  lv_label_set_long_mode(_lblAuthor, LV_LABEL_LONG_DOT);
  lv_obj_set_width(_lblAuthor, W - 2 * padX - 44);
  lv_obj_align(_lblAuthor, LV_ALIGN_TOP_LEFT, 0, landscape ? 22 : 26);
  lv_label_set_text(_lblAuthor, "");

  _lblVariant = lv_label_create(_footerWrap);
  lv_obj_set_style_text_font(_lblVariant, &font_literata_med_12, 0);
  lv_obj_align(_lblVariant, LV_ALIGN_BOTTOM_RIGHT, 0, -2);
  lv_label_set_text(_lblVariant, "");

  // Quote canvas (vertically centered between topBar and footerWrap)
  int quoteTop = landscape ? 30 : 34;
  int quoteBottom = footerH + (landscape ? 10 : 16);
  int quoteH = H - quoteTop - quoteBottom;
  _quoteAreaW = (lv_coord_t)(W - 2 * padX);
  _quoteAreaH = (lv_coord_t)quoteH;

  _quoteWrap = lv_obj_create(_pageRoot);
  lv_obj_remove_style_all(_quoteWrap);
  lv_obj_set_size(_quoteWrap, _quoteAreaW, _quoteAreaH);
  lv_obj_set_pos(_quoteWrap, padX, quoteTop);
  lv_obj_clear_flag(_quoteWrap, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(_quoteWrap, LV_OBJ_FLAG_SCROLLABLE);

  _spanGroup = lv_spangroup_create(_quoteWrap);
  lv_obj_set_width(_spanGroup, _quoteAreaW);
  lv_spangroup_set_align(_spanGroup, LV_TEXT_ALIGN_LEFT);
  lv_spangroup_set_mode(_spanGroup, LV_SPAN_MODE_BREAK);
  lv_spangroup_set_overflow(_spanGroup, LV_SPAN_OVERFLOW_CLIP);
  lv_obj_clear_flag(_spanGroup, LV_OBJ_FLAG_CLICKABLE);

  // Create 3 reusable spans once (zero heap fragmentation)
  _spanBefore = lv_spangroup_new_span(_spanGroup);
  _spanTime   = lv_spangroup_new_span(_spanGroup);
  _spanAfter  = lv_spangroup_new_span(_spanGroup);
}

void ClockUI::createSettingsShade() {
  uint16_t W = g_bsp.width();
  uint16_t H = g_bsp.height();
  bool landscape = (W > H);

  // Leave a subtle bottom peek of the book page so it clearly reads as a top pull-down shade
  _sheetH = landscape ? (H - 18) : (H - 28);
  const lv_coord_t topFlush = 14;  // Hides top rounded corners flush above screen edge
  const lv_coord_t handleZoneH = 22;

  // Dimmed backdrop covering screen; tapping below the shade closes it
  _settingsBg = lv_obj_create(_scr);
  lv_obj_remove_style_all(_settingsBg);
  lv_obj_set_size(_settingsBg, W, H);
  lv_obj_set_pos(_settingsBg, 0, 0);
  lv_obj_set_style_bg_color(_settingsBg, lv_color_hex(0x000000), 0);
  lv_obj_set_style_bg_opa(_settingsBg, LV_OPA_0, 0);
  lv_obj_add_flag(_settingsBg, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(_settingsBg, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(_settingsBg, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_user_data(_settingsBg, (void *)100);
  lv_obj_add_event_cb(_settingsBg, settingsEventCb, LV_EVENT_CLICKED, this);

  // Top-anchored pull-down sheet (top corners tucked flush at y=-topFlush when open)
  _settingsSheet = lv_obj_create(_settingsBg);
  lv_obj_remove_style_all(_settingsSheet);
  lv_obj_set_size(_settingsSheet, W, _sheetH + topFlush);
  lv_obj_set_pos(_settingsSheet, 0, -(_sheetH + topFlush));
  lv_obj_set_style_bg_opa(_settingsSheet, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(_settingsSheet, topFlush, 0);
  lv_obj_set_style_border_width(_settingsSheet, 1, 0);
  lv_obj_set_style_border_side(_settingsSheet, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_shadow_width(_settingsSheet, 16, 0);
  lv_obj_set_style_shadow_opa(_settingsSheet, LV_OPA_30, 0);
  lv_obj_set_style_shadow_ofs_y(_settingsSheet, 4, 0);
  lv_obj_clear_flag(_settingsSheet, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(_settingsSheet, LV_OBJ_FLAG_CLICKABLE);

  // Scrollable inner settings body above the bottom drag-up handle
  _settingsBody = lv_obj_create(_settingsSheet);
  lv_obj_remove_style_all(_settingsBody);
  lv_obj_set_size(_settingsBody, W, _sheetH - handleZoneH);
  lv_obj_set_pos(_settingsBody, 0, topFlush);
  lv_obj_set_style_pad_left(_settingsBody, landscape ? 14 : 12, 0);
  lv_obj_set_style_pad_right(_settingsBody, landscape ? 14 : 12, 0);
  lv_obj_set_style_pad_top(_settingsBody, landscape ? 8 : 10, 0);
  lv_obj_set_style_pad_bottom(_settingsBody, 6, 0);
  lv_obj_set_style_pad_row(_settingsBody, landscape ? 7 : 9, 0);
  lv_obj_set_flex_flow(_settingsBody, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_scroll_dir(_settingsBody, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(_settingsBody, LV_SCROLLBAR_MODE_AUTO);

  // 1. Brightness Control (prominent, thumb-friendly pill slider right at the top!)
  lv_obj_t *rowBrHdr = lv_obj_create(_settingsBody);
  lv_obj_remove_style_all(rowBrHdr);
  lv_obj_set_size(rowBrHdr, lv_pct(100), 18);
  lv_obj_t *lblBr = lv_label_create(rowBrHdr);
  lv_obj_set_style_text_font(lblBr, &font_literata_bold_13, 0);
  lv_label_set_text(lblBr, "Ekran Parlaklığı");
  lv_obj_align(lblBr, LV_ALIGN_LEFT_MID, 0, 0);
  _lblBrightVal = lv_label_create(rowBrHdr);
  lv_obj_set_style_text_font(_lblBrightVal, &font_literata_bold_13, 0);
  lv_obj_align(_lblBrightVal, LV_ALIGN_RIGHT_MID, 0, 0);

  _sliderBright = lv_slider_create(_settingsBody);
  lv_obj_set_width(_sliderBright, lv_pct(100));
  lv_obj_set_height(_sliderBright, 22);
  lv_slider_set_range(_sliderBright, 10, 100);
  lv_obj_set_style_radius(_sliderBright, 11, LV_PART_MAIN);
  lv_obj_set_style_radius(_sliderBright, 11, LV_PART_INDICATOR);
  lv_obj_set_style_pad_all(_sliderBright, 0, LV_PART_KNOB);
  lv_obj_set_style_opa(_sliderBright, LV_OPA_0, LV_PART_KNOB);  // Clean iOS-style bar slider
  lv_obj_set_user_data(_sliderBright, (void *)20);
  lv_obj_add_event_cb(_sliderBright, settingsEventCb, LV_EVENT_VALUE_CHANGED, this);
  lv_obj_add_event_cb(_sliderBright, settingsEventCb, LV_EVENT_RELEASED, this);

  // 2. Theme quick pills (Kâğıt / Sepya / Gece)
  lv_obj_t *rowTh = lv_obj_create(_settingsBody);
  lv_obj_remove_style_all(rowTh);
  lv_obj_set_size(rowTh, lv_pct(100), 30);
  lv_obj_set_flex_flow(rowTh, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(rowTh, 6, 0);

  const char *themeNames[3] = { "Kâğıt", "Sepya", "Gece" };
  for (int i = 0; i < 3; i++) {
    lv_obj_t *b = lv_btn_create(rowTh);
    lv_obj_set_height(b, 28);
    lv_obj_set_flex_grow(b, 1);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_user_data(b, (void *)(intptr_t)(10 + i));
    lv_obj_add_event_cb(b, settingsEventCb, LV_EVENT_CLICKED, this);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &font_literata_med_12, 0);
    lv_label_set_text(l, themeNames[i]);
    lv_obj_center(l);
    _btnTheme[i] = b;
  }

  // 3. Orientation quick pills (Dikey / Yatay / Oto)
  lv_obj_t *rowRo = lv_obj_create(_settingsBody);
  lv_obj_remove_style_all(rowRo);
  lv_obj_set_size(rowRo, lv_pct(100), 30);
  lv_obj_set_flex_flow(rowRo, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(rowRo, 6, 0);

  const char *rotNames[3] = { "Dikey", "Yatay", "Oto" };
  const intptr_t rotIds[3] = { 30, 31, 32 };
  for (int i = 0; i < 3; i++) {
    lv_obj_t *b = lv_btn_create(rowRo);
    lv_obj_set_height(b, 28);
    lv_obj_set_flex_grow(b, 1);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_user_data(b, (void *)rotIds[i]);
    lv_obj_add_event_cb(b, settingsEventCb, LV_EVENT_CLICKED, this);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &font_literata_med_12, 0);
    lv_label_set_text(l, rotNames[i]);
    lv_obj_center(l);
    _btnRot[i] = b;
  }

  // 3b. Manual Clock Setting row (Saat Ayarı: -1 sa / +1 sa / -1 dk / +1 dk)
  lv_obj_t *rowClkHdr = lv_obj_create(_settingsBody);
  lv_obj_remove_style_all(rowClkHdr);
  lv_obj_set_size(rowClkHdr, lv_pct(100), 18);
  _lblClockSet = lv_label_create(rowClkHdr);
  lv_obj_set_style_text_font(_lblClockSet, &font_literata_bold_13, 0);
  lv_label_set_text(_lblClockSet, "Saat Ayarı: --:--");
  lv_obj_align(_lblClockSet, LV_ALIGN_LEFT_MID, 0, 0);

  lv_obj_t *rowClkBtns = lv_obj_create(_settingsBody);
  lv_obj_remove_style_all(rowClkBtns);
  lv_obj_set_size(rowClkBtns, lv_pct(100), 28);
  lv_obj_set_flex_flow(rowClkBtns, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(rowClkBtns, 5, 0);

  const char *clkTxt[4] = { "-1 sa", "+1 sa", "-1 dk", "+1 dk" };
  const intptr_t clkIds[4] = { 60, 61, 62, 63 };
  for (int i = 0; i < 4; i++) {
    lv_obj_t *b = lv_btn_create(rowClkBtns);
    lv_obj_set_height(b, 26);
    lv_obj_set_flex_grow(b, 1);
    lv_obj_set_style_radius(b, 7, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_user_data(b, (void *)clkIds[i]);
    lv_obj_add_event_cb(b, settingsEventCb, LV_EVENT_CLICKED, this);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &font_literata_med_12, 0);
    lv_label_set_text(l, clkTxt[i]);
    lv_obj_center(l);
    _btnClockAdj[i] = b;
  }

  // 4. Demo Mode switch (Türk Yazarlar)
  lv_obj_t *rowDemo = lv_obj_create(_settingsBody);
  lv_obj_remove_style_all(rowDemo);
  lv_obj_set_size(rowDemo, lv_pct(100), 26);
  lv_obj_t *lDemo = lv_label_create(rowDemo);
  lv_obj_set_style_text_font(lDemo, &font_literata_med_12, 0);
  lv_label_set_text(lDemo, "Demo Modu (Türk Yazarlar)");
  lv_obj_align(lDemo, LV_ALIGN_LEFT_MID, 0, 0);
  _swDemoMode = lv_switch_create(rowDemo);
  lv_obj_set_size(_swDemoMode, 42, 22);
  lv_obj_align(_swDemoMode, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_set_user_data(_swDemoMode, (void *)42);
  lv_obj_add_event_cb(_swDemoMode, settingsEventCb, LV_EVENT_VALUE_CHANGED, this);

  // 5. Digital Clock switch
  lv_obj_t *rowDig = lv_obj_create(_settingsBody);
  lv_obj_remove_style_all(rowDig);
  lv_obj_set_size(rowDig, lv_pct(100), 26);
  lv_obj_t *lDig = lv_label_create(rowDig);
  lv_obj_set_style_text_font(lDig, &font_literata_med_12, 0);
  lv_label_set_text(lDig, "Dijital Saat");
  lv_obj_align(lDig, LV_ALIGN_LEFT_MID, 0, 0);
  _swDigital = lv_switch_create(rowDig);
  lv_obj_set_size(_swDigital, 42, 22);
  lv_obj_align(_swDigital, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_set_user_data(_swDigital, (void *)40);
  lv_obj_add_event_cb(_swDigital, settingsEventCb, LV_EVENT_VALUE_CHANGED, this);

  // 6. Auto Night Mode switch
  lv_obj_t *rowNight = lv_obj_create(_settingsBody);
  lv_obj_remove_style_all(rowNight);
  lv_obj_set_size(rowNight, lv_pct(100), 26);
  lv_obj_t *lNight = lv_label_create(rowNight);
  lv_obj_set_style_text_font(lNight, &font_literata_med_12, 0);
  lv_label_set_text(lNight, "Gece Modu (23–07)");
  lv_obj_align(lNight, LV_ALIGN_LEFT_MID, 0, 0);
  _swAutoNight = lv_switch_create(rowNight);
  lv_obj_set_size(_swAutoNight, 42, 22);
  lv_obj_align(_swAutoNight, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_set_user_data(_swAutoNight, (void *)41);
  lv_obj_add_event_cb(_swAutoNight, settingsEventCb, LV_EVENT_VALUE_CHANGED, this);

  // 7. Wi-Fi Reset + Network Info
  lv_obj_t *btnWifi = lv_btn_create(_settingsBody);
  lv_obj_set_size(btnWifi, lv_pct(100), 28);
  lv_obj_set_style_radius(btnWifi, 8, 0);
  lv_obj_set_style_shadow_width(btnWifi, 0, 0);
  lv_obj_set_user_data(btnWifi, (void *)51);
  lv_obj_add_event_cb(btnWifi, settingsEventCb, LV_EVENT_CLICKED, this);
  lv_obj_t *lw = lv_label_create(btnWifi);
  lv_obj_set_style_text_font(lw, &font_literata_med_12, 0);
  lv_label_set_text(lw, "Wi-Fi Sıfırla");
  lv_obj_center(lw);

  _lblNetInfo = lv_label_create(_settingsBody);
  lv_obj_set_style_text_font(_lblNetInfo, &font_literata_med_12, 0);
  lv_obj_set_width(_lblNetInfo, lv_pct(100));
  lv_label_set_long_mode(_lblNetInfo, LV_LABEL_LONG_WRAP);
  lv_label_set_text(_lblNetInfo, "Ağ: Bağlanıyor...");

  // Bottom grab-up handle bar pinned to bottom of the pull-down sheet
  _sheetHandleZone = lv_obj_create(_settingsSheet);
  lv_obj_remove_style_all(_sheetHandleZone);
  lv_obj_set_size(_sheetHandleZone, W, handleZoneH);
  lv_obj_set_pos(_sheetHandleZone, 0, _sheetH + topFlush - handleZoneH);
  lv_obj_add_flag(_sheetHandleZone, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(_sheetHandleZone, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(_sheetHandleZone, handleCloseEventCb, LV_EVENT_PRESSED, this);
  lv_obj_add_event_cb(_sheetHandleZone, handleCloseEventCb, LV_EVENT_PRESSING, this);
  lv_obj_add_event_cb(_sheetHandleZone, handleCloseEventCb, LV_EVENT_RELEASED, this);
  lv_obj_add_event_cb(_sheetHandleZone, handleCloseEventCb, LV_EVENT_SHORT_CLICKED, this);

  _sheetHandlePill = lv_obj_create(_sheetHandleZone);
  lv_obj_remove_style_all(_sheetHandlePill);
  lv_obj_set_size(_sheetHandlePill, 42, 4);
  lv_obj_set_style_radius(_sheetHandlePill, 2, 0);
  lv_obj_set_style_bg_opa(_sheetHandlePill, LV_OPA_80, 0);
  lv_obj_center(_sheetHandlePill);
  lv_obj_clear_flag(_sheetHandlePill, LV_OBJ_FLAG_CLICKABLE);
}

void ClockUI::rebuildForOrientation() {
  _shadeOpen = false;
  _draggingOpen = false;
  _draggingClose = false;

  lv_obj_t *newScr = lv_obj_create(nullptr);
  lv_obj_clear_flag(newScr, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(newScr, g_bsp.width(), g_bsp.height());
  _scr = newScr;

  createMainPage();
  createSettingsShade();
  applyTheme(_activeTheme);

  lv_scr_load_anim(newScr, LV_SCR_LOAD_ANIM_NONE, 0, 0, true);
  lv_obj_update_layout(_scr);

  if (_hasQuote) {
    showQuote(_lastQuote, false);
  }
  lv_obj_invalidate(_scr);
}

void ClockUI::applyTheme(uint8_t themeId) {
  if (themeId > THEME_NIGHT) themeId = THEME_PAPER;
  _activeTheme = themeId;
  const ThemePalette &p = PALETTES[themeId];

  lv_obj_set_style_bg_color(_pageRoot, lv_color_hex(p.bg), 0);
  lv_obj_set_style_bg_color(_topPullPill, lv_color_hex(p.ruleColor), 0);
  lv_obj_set_style_text_color(_lblStatus, lv_color_hex(p.mutedText), 0);
  lv_obj_set_style_text_color(_lblDigital, lv_color_hex(p.mutedText), 0);
  lv_obj_set_style_bg_color(_divider, lv_color_hex(p.ruleColor), 0);
  lv_obj_set_style_text_color(_lblBook, lv_color_hex(p.bodyText), 0);
  lv_obj_set_style_text_color(_lblAuthor, lv_color_hex(p.mutedText), 0);
  lv_obj_set_style_text_color(_lblVariant, lv_color_hex(p.mutedText), 0);

  // Update inline quote span colors
  lv_style_set_text_color(&_spanBefore->style, lv_color_hex(p.bodyText));
  lv_style_set_text_color(&_spanTime->style, lv_color_hex(p.timeText));
  lv_style_set_text_color(&_spanAfter->style, lv_color_hex(p.bodyText));
  lv_spangroup_refr_mode(_spanGroup);

  // Pull-down shade colors
  lv_obj_set_style_bg_color(_settingsSheet, lv_color_hex(p.cardBg), 0);
  lv_obj_set_style_border_color(_settingsSheet, lv_color_hex(p.cardBorder), 0);
  lv_obj_set_style_text_color(_settingsBody, lv_color_hex(p.bodyText), 0);
  lv_obj_set_style_bg_color(_sheetHandlePill, lv_color_hex(p.ruleColor), 0);
  lv_obj_set_style_text_color(_lblNetInfo, lv_color_hex(p.mutedText), 0);

  // Brightness bar slider styling
  lv_obj_set_style_bg_color(_sliderBright, lv_color_hex(p.btnBg), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(_sliderBright, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(_sliderBright, lv_color_hex(p.accent), LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(_sliderBright, LV_OPA_COVER, LV_PART_INDICATOR);

  refreshSettingsControls();
}

void ClockUI::refreshSettingsControls() {
  const ThemePalette &p = PALETTES[_activeTheme];
  lv_slider_set_value(_sliderBright, g_cfg.brightness, LV_ANIM_OFF);
  lv_label_set_text_fmt(_lblBrightVal, "%u%%", g_cfg.brightness);

  if (g_cfg.demoMode) lv_obj_add_state(_swDemoMode, LV_STATE_CHECKED);
  else lv_obj_clear_state(_swDemoMode, LV_STATE_CHECKED);

  if (g_cfg.showDigitalClock) lv_obj_add_state(_swDigital, LV_STATE_CHECKED);
  else lv_obj_clear_state(_swDigital, LV_STATE_CHECKED);

  if (g_cfg.autoNight) lv_obj_add_state(_swAutoNight, LV_STATE_CHECKED);
  else lv_obj_clear_state(_swAutoNight, LV_STATE_CHECKED);

  for (int i = 0; i < 3; i++) {
    bool sel = (g_cfg.theme == i);
    lv_obj_set_style_bg_color(_btnTheme[i], lv_color_hex(sel ? p.accent : p.btnBg), 0);
    lv_obj_set_style_text_color(_btnTheme[i], lv_color_hex(sel ? 0xFFFFFF : p.bodyText), 0);
  }

  int activeRotBtn = (g_cfg.rotationMode == ROT_AUTO_IMU) ? 2 :
                     ((g_cfg.rotationMode % 2 == 1) ? 1 : 0);
  const char *dikeyTxt = (g_cfg.rotationMode == ROT_PORTRAIT_INV) ? "Dikey 180°" : "Dikey";
  const char *yatayTxt = (g_cfg.rotationMode == ROT_LANDSCAPE_INV) ? "Yatay 270°" : "Yatay";
  lv_label_set_text(lv_obj_get_child(_btnRot[0], 0), dikeyTxt);
  lv_label_set_text(lv_obj_get_child(_btnRot[1], 0), yatayTxt);
  for (int i = 0; i < 3; i++) {
    bool sel = (activeRotBtn == i);
    lv_obj_set_style_bg_color(_btnRot[i], lv_color_hex(sel ? p.accent : p.btnBg), 0);
    lv_obj_set_style_text_color(_btnRot[i], lv_color_hex(sel ? 0xFFFFFF : p.bodyText), 0);
  }

  for (int i = 0; i < 4; i++) {
    if (_btnClockAdj[i]) {
      lv_obj_set_style_bg_color(_btnClockAdj[i], lv_color_hex(p.btnBg), 0);
      lv_obj_set_style_text_color(_btnClockAdj[i], lv_color_hex(p.bodyText), 0);
    }
  }

  int m = ((_lastMinute % 1440) + 1440) % 1440;
  const char *srcTxt = _ntpSynced ? "NTP" : "Manuel";
  lv_label_set_text_fmt(_lblClockSet, "Saat: %02d:%02d (%s)", m / 60, m % 60, srcTxt);

  if (_apMode) {
    lv_label_set_text_fmt(_lblNetInfo, "Wi-Fi yok -> Telefondan 'YazarSaati-Kurulum' ağına bağlan (%s)", _ipText.c_str());
  } else if (_wifiConnected) {
    lv_label_set_text_fmt(_lblNetInfo, "Wi-Fi: %s • %s (http://%s)",
                          g_cfg.wifiSsid.c_str(), _ntpSynced ? "NTP OK" : "NTP...", _ipText.c_str());
  } else {
    lv_label_set_text(_lblNetInfo, "Çevrimdışı (AP: YazarSaati-Kurulum)");
  }
}

void ClockUI::fitQuoteTypography() {
  lv_coord_t availW = _quoteAreaW;
  lv_coord_t availH = _quoteAreaH - 6;

  const int numTiers = (int)(sizeof(FONT_TIERS) / sizeof(FONT_TIERS[0]));
  int chosen = numTiers - 1;

  for (int i = 0; i < numTiers; i++) {
    lv_style_set_text_font(&_spanBefore->style, FONT_TIERS[i].reg);
    lv_style_set_text_font(&_spanTime->style, FONT_TIERS[i].bold);
    lv_style_set_text_font(&_spanAfter->style, FONT_TIERS[i].reg);
    lv_obj_set_style_text_line_space(_spanGroup, FONT_TIERS[i].lineSpace, 0);
    lv_obj_set_width(_spanGroup, availW);
    lv_spangroup_refr_mode(_spanGroup);

    lv_coord_t h = lv_spangroup_get_expand_height(_spanGroup, availW);
    if (h <= availH) {
      chosen = i;
      break;
    }
  }

  lv_style_set_text_font(&_spanBefore->style, FONT_TIERS[chosen].reg);
  lv_style_set_text_font(&_spanTime->style, FONT_TIERS[chosen].bold);
  lv_style_set_text_font(&_spanAfter->style, FONT_TIERS[chosen].reg);
  lv_obj_set_style_text_line_space(_spanGroup, FONT_TIERS[chosen].lineSpace, 0);
  lv_obj_set_width(_spanGroup, availW);
  lv_spangroup_refr_mode(_spanGroup);

  lv_coord_t finalH = lv_spangroup_get_expand_height(_spanGroup, availW);
  if (finalH > availH) finalH = availH;
  if (finalH < 24) finalH = 24;
  lv_obj_set_size(_spanGroup, availW, finalH);

  lv_coord_t topOffset = (availH - finalH) / 2;
  if (topOffset < 0) topOffset = 0;
  lv_obj_set_pos(_spanGroup, 0, topOffset);
  Serial.printf("[UI] Fit quote: box=%dx%d tier=%d finalH=%d top=%d\n",
                (int)availW, (int)availH, chosen, (int)finalH, (int)topOffset);
}

void ClockUI::showQuote(const QuoteEntry &q, bool animate) {
  _lastQuote = q;
  _hasQuote = true;

  const ThemePalette &p = PALETTES[_activeTheme];
  lv_span_set_text(_spanBefore, q.before.c_str());
  lv_span_set_text(_spanTime, q.timePhrase.c_str());
  lv_span_set_text(_spanAfter, q.after.c_str());

  lv_style_set_text_color(&_spanBefore->style, lv_color_hex(p.bodyText));
  lv_style_set_text_color(&_spanTime->style, lv_color_hex(p.timeText));
  lv_style_set_text_color(&_spanAfter->style, lv_color_hex(p.bodyText));

  fitQuoteTypography();

  lv_label_set_text(_lblBook, q.title.c_str());
  lv_label_set_text(_lblAuthor, q.author.c_str());

  if (q.variantCount > 1) {
    lv_label_set_text_fmt(_lblVariant, "%u/%u", q.variantIndex + 1, q.variantCount);
  } else {
    lv_label_set_text(_lblVariant, "");
  }

  if (animate) {
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, _quoteWrap);
    lv_anim_set_values(&a, LV_OPA_20, LV_OPA_COVER);
    lv_anim_set_time(&a, 260);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, fadeOpaCb);
    lv_anim_start(&a);
  } else {
    lv_obj_set_style_opa(_quoteWrap, LV_OPA_COVER, 0);
  }
}

void ClockUI::updateStatus(int currentMinute, bool wifiConnected, bool apMode,
                           bool ntpSynced, const String &ipText, bool previewMode, float batteryV) {
  _wifiConnected = wifiConnected;
  _apMode = apMode;
  _ntpSynced = ntpSynced;
  _lastMinute = currentMinute;
  _ipText = ipText;
  _previewMode = previewMode;

  if (previewMode) {
    lv_label_set_text(_lblStatus, "Önizleme");
  } else if (g_cfg.demoMode) {
    lv_label_set_text(_lblStatus, "Demo");
  } else if (apMode) {
    lv_label_set_text(_lblStatus, "AP Kurulum");
  } else if (wifiConnected) {
    if (batteryV > 2.8f && batteryV < 4.35f) {
      int pct = constrain((int)((batteryV - 3.3f) / (4.15f - 3.3f) * 100.0f), 0, 100);
      lv_label_set_text_fmt(_lblStatus, "• %d%%", pct);
    } else {
      lv_label_set_text(_lblStatus, "•");
    }
  } else {
    lv_label_set_text(_lblStatus, "◦");
  }

  if (g_cfg.showDigitalClock || previewMode || g_cfg.demoMode) {
    int m = ((currentMinute % 1440) + 1440) % 1440;
    if (_hasQuote && _lastQuote.isFallback) {
      lv_label_set_text_fmt(_lblDigital, "~%02d:%02d", m / 60, m % 60);
    } else {
      lv_label_set_text_fmt(_lblDigital, "%02d:%02d", m / 60, m % 60);
    }
  } else {
    lv_label_set_text(_lblDigital, "");
  }

  if (_shadeOpen) {
    refreshSettingsControls();
  }
}

// ---------------------------------------------------------------------------
// Pull-Down Shade Positioning & Smooth Slide Animations
// yOffset: 0 = fully open, -_sheetH = fully tucked above top edge
// ---------------------------------------------------------------------------
static constexpr lv_coord_t SHADE_TOP_FLUSH = 14;

void ClockUI::setShadeOffset(lv_coord_t yPos) {
  if (yPos > 0) yPos = 0;
  if (yPos < -_sheetH) yPos = -_sheetH;
  lv_obj_set_y(_settingsSheet, yPos - SHADE_TOP_FLUSH);

  // Proportionally fade dimmed backdrop (0 when tucked, 145 when fully pulled down)
  float progress = (float)(yPos + _sheetH) / (float)_sheetH;
  lv_opa_t bgOpa = (lv_opa_t)constrain((int)(progress * 145.0f), 0, 145);
  lv_obj_set_style_bg_opa(_settingsBg, bgOpa, 0);
}

void ClockUI::shadeAnimExecCb(void *obj, int32_t v) {
  ClockUI *self = (ClockUI *)obj;
  self->setShadeOffset((lv_coord_t)v);
}

void ClockUI::shadeCloseReadyCb(lv_anim_t *a) {
  ClockUI *self = (ClockUI *)a->var;
  self->_shadeOpen = false;
  lv_obj_add_flag(self->_settingsBg, LV_OBJ_FLAG_HIDDEN);
}

void ClockUI::openSettings(bool animate) {
  lv_anim_del(this, shadeAnimExecCb);
  refreshSettingsControls();
  lv_obj_clear_flag(_settingsBg, LV_OBJ_FLAG_HIDDEN);
  _shadeOpen = true;

  lv_coord_t startY = lv_obj_get_y(_settingsSheet) + SHADE_TOP_FLUSH;
  if (!animate || startY >= 0) {
    setShadeOffset(0);
    return;
  }

  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, this);
  lv_anim_set_values(&a, startY, 0);
  lv_anim_set_time(&a, 220);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_set_exec_cb(&a, shadeAnimExecCb);
  lv_anim_start(&a);
}

void ClockUI::closeSettings(bool animate) {
  lv_anim_del(this, shadeAnimExecCb);
  if (!animate) {
    _shadeOpen = false;
    setShadeOffset(-_sheetH);
    lv_obj_add_flag(_settingsBg, LV_OBJ_FLAG_HIDDEN);
    return;
  }

  lv_coord_t startY = lv_obj_get_y(_settingsSheet) + SHADE_TOP_FLUSH;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, this);
  lv_anim_set_values(&a, startY, -_sheetH);
  lv_anim_set_time(&a, 190);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
  lv_anim_set_exec_cb(&a, shadeAnimExecCb);
  lv_anim_set_ready_cb(&a, shadeCloseReadyCb);
  lv_anim_start(&a);
}

bool ClockUI::isSettingsOpen() const {
  return _shadeOpen;
}

// ---------------------------------------------------------------------------
// LVGL Event Handlers (Live Finger Pull-Down + Tap/Swipe Book Navigation)
// ---------------------------------------------------------------------------
void ClockUI::pageEventCb(lv_event_t *e) {
  ClockUI *self = (ClockUI *)lv_event_get_user_data(e);
  lv_event_code_t code = lv_event_get_code(e);

  if (code == LV_EVENT_PRESSED) {
    lv_point_t pt;
    lv_indev_get_point(lv_indev_get_act(), &pt);
    self->_dragStartY = pt.y;
    self->_dragMoved = false;
    // Allow interactive live pull-down whenever finger starts in the top 72px strip
    self->_draggingOpen = (pt.y <= 72);
    return;
  }

  if (code == LV_EVENT_PRESSING && self->_draggingOpen) {
    lv_point_t pt;
    lv_indev_get_point(lv_indev_get_act(), &pt);
    lv_coord_t dy = pt.y - self->_dragStartY;
    if (dy > 10) {
      if (!self->_dragMoved) {
        self->_dragMoved = true;
        lv_anim_del(self, shadeAnimExecCb);
        self->refreshSettingsControls();
        lv_obj_clear_flag(self->_settingsBg, LV_OBJ_FLAG_HIDDEN);
      }
      self->setShadeOffset(-self->_sheetH + dy);
    }
    return;
  }

  if (code == LV_EVENT_RELEASED && self->_draggingOpen) {
    bool didMove = self->_dragMoved;
    self->_draggingOpen = false;
    if (didMove) {
      lv_point_t pt;
      lv_indev_get_point(lv_indev_get_act(), &pt);
      lv_coord_t dy = pt.y - self->_dragStartY;
      if (dy >= 42) {
        self->openSettings(true);
      } else {
        self->closeSettings(true);
      }
      return;
    }
  }

  if (code == LV_EVENT_GESTURE) {
    if (self->_dragMoved) return;
    lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_get_act());
    lv_indev_wait_release(lv_indev_get_act());
    if (dir == LV_DIR_BOTTOM) {
      // Quick pull-down gesture from anywhere on screen slides settings shade open!
      self->openSettings(true);
    } else if (dir == LV_DIR_LEFT) {
      if ((g_cfg.demoMode || self->_previewMode) && self->_cbs.onDemoStep) self->_cbs.onDemoStep(1);
      else if (self->_cbs.onNextQuote) self->_cbs.onNextQuote();
    } else if (dir == LV_DIR_RIGHT) {
      if ((g_cfg.demoMode || self->_previewMode) && self->_cbs.onDemoStep) self->_cbs.onDemoStep(-1);
      else if (self->_cbs.onPrevQuote) self->_cbs.onPrevQuote();
    }
    return;
  }

  if (code == LV_EVENT_SHORT_CLICKED) {
    if (self->_dragMoved) {
      self->_dragMoved = false;
      return;
    }
    lv_point_t pt;
    lv_indev_get_point(lv_indev_get_act(), &pt);
    uint16_t W = g_bsp.width();

    // Tapping top handle bar also slides down settings shade
    if (pt.y < 36) {
      self->openSettings(true);
      return;
    }

    // Demo mode: tap anywhere on quote body for next Turkish author quote + time!
    if (g_cfg.demoMode || self->_previewMode) {
      if (pt.x < (W * 22) / 100) {
        if (self->_cbs.onDemoStep) self->_cbs.onDemoStep(-1);
      } else {
        if (self->_cbs.onDemoStep) self->_cbs.onDemoStep(1);
      }
      return;
    }

    // Live clock mode: right/left edge cycles alternative quotes for current minute
    if (pt.x > (W * 72) / 100) {
      if (self->_cbs.onNextQuote) self->_cbs.onNextQuote();
    } else if (pt.x < (W * 28) / 100) {
      if (self->_cbs.onPrevQuote) self->_cbs.onPrevQuote();
    }
  }
}

void ClockUI::handleCloseEventCb(lv_event_t *e) {
  ClockUI *self = (ClockUI *)lv_event_get_user_data(e);
  lv_event_code_t code = lv_event_get_code(e);

  if (code == LV_EVENT_PRESSED) {
    lv_point_t pt;
    lv_indev_get_point(lv_indev_get_act(), &pt);
    self->_dragStartY = pt.y;
    self->_draggingClose = true;
    self->_dragMoved = false;
    return;
  }

  if (code == LV_EVENT_PRESSING && self->_draggingClose) {
    lv_point_t pt;
    lv_indev_get_point(lv_indev_get_act(), &pt);
    lv_coord_t dy = pt.y - self->_dragStartY;  // Negative when pulling UP
    if (dy < -6) {
      self->_dragMoved = true;
      lv_anim_del(self, shadeAnimExecCb);
      self->setShadeOffset(dy);
    }
    return;
  }

  if (code == LV_EVENT_RELEASED && self->_draggingClose) {
    bool didMove = self->_dragMoved;
    self->_draggingClose = false;
    if (didMove) {
      lv_point_t pt;
      lv_indev_get_point(lv_indev_get_act(), &pt);
      lv_coord_t dy = pt.y - self->_dragStartY;
      if (dy <= -36) {
        self->closeSettings(true);
      } else {
        self->openSettings(true);
      }
      return;
    }
  }

  if (code == LV_EVENT_SHORT_CLICKED && !self->_dragMoved) {
    self->closeSettings(true);
  }
}

void ClockUI::settingsEventCb(lv_event_t *e) {
  ClockUI *self = (ClockUI *)lv_event_get_user_data(e);
  lv_obj_t *target = lv_event_get_target(e);
  lv_event_code_t code = lv_event_get_code(e);
  intptr_t id = (intptr_t)lv_obj_get_user_data(target);

  if (id == 100 && code == LV_EVENT_CLICKED) {
    // Tapping the dimmed backdrop below the shade closes it smoothly
    if (target == self->_settingsBg) {
      self->closeSettings(true);
    }
    return;
  }

  if (id >= 10 && id <= 12 && code == LV_EVENT_CLICKED) {
    g_cfg.theme = (uint8_t)(id - 10);
    self->applyTheme(g_cfg.theme);
    if (self->_cbs.onManualVisualOverride) self->_cbs.onManualVisualOverride();
    if (self->_cbs.onConfigChanged) self->_cbs.onConfigChanged();
    return;
  }

  if (id == 20) {
    uint8_t val = (uint8_t)lv_slider_get_value(target);
    g_cfg.brightness = constrain((int)val, 10, 100);
    lv_label_set_text_fmt(self->_lblBrightVal, "%u%%", g_cfg.brightness);
    g_bsp.setBacklight(g_cfg.brightness);
    if (self->_cbs.onManualVisualOverride) self->_cbs.onManualVisualOverride();
    if (code == LV_EVENT_RELEASED && self->_cbs.onConfigChanged) {
      self->_cbs.onConfigChanged();
    }
    return;
  }

  if (id >= 30 && id <= 32 && code == LV_EVENT_CLICKED) {
    if (id == 30) {
      g_cfg.rotationMode = (g_cfg.rotationMode == ROT_PORTRAIT) ? ROT_PORTRAIT_INV : ROT_PORTRAIT;
    } else if (id == 31) {
      g_cfg.rotationMode = (g_cfg.rotationMode == ROT_LANDSCAPE) ? ROT_LANDSCAPE_INV : ROT_LANDSCAPE;
    } else {
      g_cfg.rotationMode = ROT_AUTO_IMU;
    }
    self->closeSettings(false);
    if (self->_cbs.onConfigChanged) self->_cbs.onConfigChanged();
    return;
  }

  if (id == 40 && code == LV_EVENT_VALUE_CHANGED) {
    g_cfg.showDigitalClock = lv_obj_has_state(target, LV_STATE_CHECKED);
    if (self->_cbs.onConfigChanged) self->_cbs.onConfigChanged();
    return;
  }

  if (id == 41 && code == LV_EVENT_VALUE_CHANGED) {
    g_cfg.autoNight = lv_obj_has_state(target, LV_STATE_CHECKED);
    if (self->_cbs.onConfigChanged) self->_cbs.onConfigChanged();
    return;
  }

  if (id == 42 && code == LV_EVENT_VALUE_CHANGED) {
    g_cfg.demoMode = lv_obj_has_state(target, LV_STATE_CHECKED);
    if (self->_cbs.onConfigChanged) self->_cbs.onConfigChanged();
    return;
  }

  if (id == 51 && code == LV_EVENT_CLICKED) {
    self->closeSettings(true);
    if (self->_cbs.onResetWifi) self->_cbs.onResetWifi();
    return;
  }

  if (id >= 60 && id <= 63 && code == LV_EVENT_CLICKED) {
    const int deltas[4] = { -60, +60, -1, +1 };
    if (self->_cbs.onAdjustClock) self->_cbs.onAdjustClock(deltas[id - 60]);
    self->refreshSettingsControls();
    return;
  }
}
