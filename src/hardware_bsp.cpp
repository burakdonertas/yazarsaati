#include "hardware_bsp.h"
#include "board_pins.h"
#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include "esp_timer.h"

HardwareBSP g_bsp;

// Hardware objects
static Arduino_DataBus *s_bus = nullptr;
static Arduino_GFX *s_gfx = nullptr;

static SemaphoreHandle_t s_i2cMux = nullptr;
static SemaphoreHandle_t s_spiMux = nullptr;
static SemaphoreHandle_t s_lvglMux = nullptr;

static lv_disp_draw_buf_t s_drawBuf;
static lv_color_t *s_buf1 = nullptr;
static lv_color_t *s_buf2 = nullptr;
static lv_disp_drv_t s_dispDrv;
static lv_indev_drv_t s_indevDrv;
static lv_disp_t *s_disp = nullptr;

static uint8_t s_activeRotation = 0;

// ---------------------------------------------------------------------------
// I2C Helpers (protected by mutex for shared CST816D + QMI8658 bus)
// ---------------------------------------------------------------------------
static bool i2cReadRegs(uint8_t addr, uint8_t reg, uint8_t *buf, size_t len) {
  if (s_i2cMux && xSemaphoreTake(s_i2cMux, pdMS_TO_TICKS(50)) != pdTRUE) {
    return false;
  }
  Wire.beginTransmission(addr);
  Wire.write(reg);
  uint8_t err = Wire.endTransmission(false);
  if (err != 0) {
    Wire.endTransmission(true);
    if (s_i2cMux) xSemaphoreGive(s_i2cMux);
    return false;
  }
  size_t got = Wire.requestFrom(addr, (uint8_t)len);
  for (size_t i = 0; i < got && i < len; i++) {
    buf[i] = Wire.read();
  }
  if (s_i2cMux) xSemaphoreGive(s_i2cMux);
  return got == len;
}

static bool i2cWriteReg(uint8_t addr, uint8_t reg, uint8_t val) {
  if (s_i2cMux && xSemaphoreTake(s_i2cMux, pdMS_TO_TICKS(50)) != pdTRUE) {
    return false;
  }
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(val);
  uint8_t err = Wire.endTransmission(true);
  if (s_i2cMux) xSemaphoreGive(s_i2cMux);
  return err == 0;
}

// ---------------------------------------------------------------------------
// LVGL Callbacks
// ---------------------------------------------------------------------------
static void lvglFlushCb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_map) {
  uint32_t w = (uint32_t)(area->x2 - area->x1 + 1);
  uint32_t h = (uint32_t)(area->y2 - area->y1 + 1);

  if (s_spiMux) xSemaphoreTake(s_spiMux, portMAX_DELAY);
#if (LV_COLOR_16_SWAP != 0)
  s_gfx->draw16bitBeRGBBitmap(area->x1, area->y1, (uint16_t *)&color_map->full, w, h);
#else
  s_gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t *)&color_map->full, w, h);
#endif
  if (s_spiMux) xSemaphoreGive(s_spiMux);

  lv_disp_flush_ready(drv);
}

static void lvglTouchReadCb(lv_indev_drv_t *drv, lv_indev_data_t *data) {
  if (!g_bsp.isTouchOk()) {
    data->state = LV_INDEV_STATE_RELEASED;
    return;
  }

  // Read registers 0x02..0x06 in a single fast burst (touchNum, XH, XL, YH, YL)
  uint8_t raw[5] = {0};
  if (!i2cReadRegs(I2C_ADDR_CST816, 0x02, raw, 5) || raw[0] == 0) {
    data->state = LV_INDEV_STATE_RELEASED;
    return;
  }

  uint16_t rx = ((uint16_t)(raw[1] & 0x0F) << 8) | raw[2];
  uint16_t ry = ((uint16_t)(raw[3] & 0x0F) << 8) | raw[4];

  uint16_t w = g_bsp.width();
  uint16_t h = g_bsp.height();
  uint16_t tx = rx;
  uint16_t ty = ry;

  // Match Waveshare bsp_cst816.cpp coordinate transforms
  switch (s_activeRotation & 0x03) {
    case 1:
      tx = ry;
      ty = (rx < h) ? (h - 1 - rx) : 0;
      break;
    case 2:
      tx = (rx < w) ? (w - 1 - rx) : 0;
      ty = (ry < h) ? (h - 1 - ry) : 0;
      break;
    case 3:
      tx = (ry < w) ? (w - 1 - ry) : 0;
      ty = rx;
      break;
    default:
      tx = rx;
      ty = ry;
      break;
  }

  if (tx >= w) tx = w - 1;
  if (ty >= h) ty = h - 1;

  data->point.x = tx;
  data->point.y = ty;
  data->state = LV_INDEV_STATE_PRESSED;
}

static void lvglTickCb(void *arg) {
  (void)arg;
  lv_tick_inc(2);
}

// ---------------------------------------------------------------------------
// HardwareBSP Implementation
// ---------------------------------------------------------------------------
void HardwareBSP::initBacklight() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_LCD_BL, LCD_BL_LEDC_FREQ, LCD_BL_LEDC_BITS);
#else
  ledcSetup(LCD_BL_LEDC_CH, LCD_BL_LEDC_FREQ, LCD_BL_LEDC_BITS);
  ledcAttachPin(PIN_LCD_BL, LCD_BL_LEDC_CH);
#endif
  setBacklight(0);  // Keep off until first UI frame is ready (zero flash!)
}

void HardwareBSP::setBacklight(uint8_t percent) {
  percent = constrain((int)percent, 0, 100);
  _currentBacklight = percent;
  // Subtle gamma curve so low night brightness looks smooth and dim
  float norm = percent / 100.0f;
  uint32_t maxDuty = (1U << LCD_BL_LEDC_BITS) - 1;
  uint32_t duty = (percent == 0) ? 0 : (uint32_t)(powf(norm, 1.8f) * maxDuty);
  if (percent > 0 && duty < 6) duty = 6;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_LCD_BL, duty);
#else
  ledcWrite(LCD_BL_LEDC_CH, duty);
#endif
}

bool HardwareBSP::initTouch() {
  if (PIN_TP_RST != -1) {
    pinMode(PIN_TP_RST, OUTPUT);
    digitalWrite(PIN_TP_RST, LOW);
    delay(20);
    digitalWrite(PIN_TP_RST, HIGH);
    delay(50);
  }
  uint8_t id = 0;
  for (int attempt = 0; attempt < 3; attempt++) {
    if (i2cReadRegs(I2C_ADDR_CST816, 0xA7, &id, 1) && id != 0 && id != 0xFF) {
      Serial.printf("[BSP] CST816D touch detected (chip ID: 0x%02X)\n", id);
      // Disable auto-sleep on CST816D so taps always wake immediately
      i2cWriteReg(I2C_ADDR_CST816, 0xFE, 0xFF);
      return true;
    }
    delay(50);
  }
  Serial.println("[BSP] Warning: CST816D touch did not respond on I2C 0x15");
  return false;
}

bool HardwareBSP::initImu() {
  uint8_t whoAmI = 0;
  if (!i2cReadRegs(I2C_ADDR_QMI8658, 0x00, &whoAmI, 1) || whoAmI != 0x05) {
    Serial.printf("[BSP] QMI8658 IMU not found (WHO_AM_I=0x%02X)\n", whoAmI);
    return false;
  }
  // Soft reset QMI8658 (matches Waveshare FastIMU / bsp_qmi8658 timing)
  i2cWriteReg(I2C_ADDR_QMI8658, 0x60, 0xB0);
  delay(80);
  // CTRL1 (0x02): 0x40 = ADDR_AI=1 (auto-increment), BE=0 (little-endian)
  i2cWriteReg(I2C_ADDR_QMI8658, 0x02, 0x40);
  // CTRL2 (0x03): Accel ±4g (0x10) | ODR 250Hz (0x05) -> 0x15
  i2cWriteReg(I2C_ADDR_QMI8658, 0x03, 0x15);
  // CTRL5 (0x06): Enable low-pass filter on Accel for steady gravity vector
  i2cWriteReg(I2C_ADDR_QMI8658, 0x06, 0x55);
  // CTRL7 (0x08): Enable Accelerometer (bit 0 = 1)
  i2cWriteReg(I2C_ADDR_QMI8658, 0x08, 0x01);
  delay(60);
  Serial.println("[BSP] QMI8658 6-axis IMU initialized (0x6B, little-endian, LPF)");
  return true;
}

bool HardwareBSP::begin(uint8_t initialRotation) {
  _rotation = initialRotation & 0x03;
  s_activeRotation = _rotation;

  s_i2cMux = xSemaphoreCreateMutex();
  s_spiMux = xSemaphoreCreateMutex();
  s_lvglMux = xSemaphoreCreateRecursiveMutex();

  initBacklight();

  // I2C for CST816D + QMI8658
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(400000);

  // Display ST7789T3 over FSPI at 40 MHz (within ST7789T3 62.5 MHz datasheet spec)
  s_bus = new Arduino_ESP32SPI(
    PIN_LCD_DC, PIN_LCD_CS, PIN_LCD_SCLK, PIN_LCD_MOSI, PIN_LCD_MISO, FSPI, true
  );
  s_gfx = new Arduino_ST7789(
    s_bus, PIN_LCD_RST, _rotation, true /* IPS */, LCD_NATIVE_W, LCD_NATIVE_H
  );

  if (!s_gfx->begin(40000000)) {
    Serial.println("[BSP] ERROR: ST7789 display begin() failed!");
    return false;
  }
  s_gfx->fillScreen(0xF79E);  // Warm paper tone during startup

  _touchOk = initTouch();
  _imuOk = initImu();

  // Optional battery ADC setup
  analogReadResolution(12);
  pinMode(PIN_BAT_ADC, INPUT);

  // Initialize LVGL
  lv_init();

  // Allocate generous double draw buffers in PSRAM (320 x 80 pixels each)
  const uint32_t bufPixels = 320 * 80;
  s_buf1 = (lv_color_t *)heap_caps_malloc(bufPixels * sizeof(lv_color_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  s_buf2 = (lv_color_t *)heap_caps_malloc(bufPixels * sizeof(lv_color_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!s_buf1) {
    Serial.println("[BSP] PSRAM alloc failed, falling back to internal RAM");
    s_buf1 = (lv_color_t *)malloc((320 * 40) * sizeof(lv_color_t));
    s_buf2 = nullptr;
    lv_disp_draw_buf_init(&s_drawBuf, s_buf1, nullptr, 320 * 40);
  } else {
    lv_disp_draw_buf_init(&s_drawBuf, s_buf1, s_buf2, bufPixels);
  }

  lv_disp_drv_init(&s_dispDrv);
  s_dispDrv.hor_res = width();
  s_dispDrv.ver_res = height();
  s_dispDrv.flush_cb = lvglFlushCb;
  s_dispDrv.draw_buf = &s_drawBuf;
  s_disp = lv_disp_drv_register(&s_dispDrv);

  lv_indev_drv_init(&s_indevDrv);
  s_indevDrv.type = LV_INDEV_TYPE_POINTER;
  s_indevDrv.read_cb = lvglTouchReadCb;
  lv_indev_drv_register(&s_indevDrv);

  // Start 2ms high-resolution tick timer for LVGL
  const esp_timer_create_args_t tickArgs = {
    .callback = &lvglTickCb,
    .arg = nullptr,
    .dispatch_method = ESP_TIMER_TASK,
    .name = "lvgl_tick",
    .skip_unhandled_events = true
  };
  esp_timer_handle_t tickTimer = nullptr;
  esp_timer_create(&tickArgs, &tickTimer);
  esp_timer_start_periodic(tickTimer, 2000);

  Serial.printf("[BSP] Display ready %ux%u (rot=%u, PSRAM=%u KB)\n",
                width(), height(), _rotation, (unsigned)(ESP.getFreePsram() / 1024));
  return true;
}

uint16_t HardwareBSP::width() const {
  return (_rotation % 2 == 0) ? LCD_NATIVE_W : LCD_NATIVE_H;
}

uint16_t HardwareBSP::height() const {
  return (_rotation % 2 == 0) ? LCD_NATIVE_H : LCD_NATIVE_W;
}

void HardwareBSP::setRotation(uint8_t rot, uint16_t clearColor565) {
  rot &= 0x03;
  if (rot == _rotation) return;
  _rotation = rot;
  s_activeRotation = rot;

  if (s_spiMux) xSemaphoreTake(s_spiMux, portMAX_DELAY);
  s_gfx->setRotation(rot);
  delay(2);
  s_gfx->fillScreen(clearColor565);
  if (s_spiMux) xSemaphoreGive(s_spiMux);

  if (s_disp) {
    s_dispDrv.hor_res = width();
    s_dispDrv.ver_res = height();
    lv_disp_drv_update(s_disp, &s_dispDrv);
    lv_obj_set_size(lv_layer_top(), width(), height());
    lv_obj_set_size(lv_layer_sys(), width(), height());
  }
  Serial.printf("[BSP] Orientation changed -> rot=%u (%ux%u, gfx=%dx%d)\n",
                _rotation, width(), height(), s_gfx->width(), s_gfx->height());
}

bool HardwareBSP::readAccel(float &ax, float &ay, float &az) {
  if (!_imuOk) return false;
  uint8_t raw[6] = {0};
  if (!i2cReadRegs(I2C_ADDR_QMI8658, 0x35, raw, 6)) {
    return false;
  }
  int16_t rx = (int16_t)((raw[1] << 8) | raw[0]);
  int16_t ry = (int16_t)((raw[3] << 8) | raw[2]);
  int16_t rz = (int16_t)((raw[5] << 8) | raw[4]);
  // ±4g scale -> 8192 LSB/g
  ax = rx / 8192.0f;
  ay = ry / 8192.0f;
  az = rz / 8192.0f;
  return true;
}

int8_t HardwareBSP::detectImuRotation() {
  float ax, ay, az;
  if (!readAccel(ax, ay, az)) return -1;
  // Require at least ~20° tilt from completely flat on a table
  float inPlane = hypotf(ax, ay);
  if (inPlane < 0.36f) return -1;

  // Verified from Waveshare ESP32-S3-Touch-LCD-2 PCB silkscreen + live accel logs:
  //   +X points to TOP edge of Portrait rot=0 (away from USB-C)
  //   +Y points to RIGHT edge of front screen (LEFT on rear view)
  //   ax > 0 -> Portrait  0°   (rot=0, USB-C bottom)
  //   ax < 0 -> Portrait  180° (rot=2, USB-C top)
  //   ay > 0 -> Landscape 90°  (rot=1, USB-C right)
  //   ay < 0 -> Landscape 270° (rot=3, USB-C left)
  float absX = fabsf(ax);
  float absY = fabsf(ay);
  if (absX > absY * 1.45f) {
    return (ax > 0.0f) ? 0 : 2;
  }
  if (absY > absX * 1.45f) {
    return (ay > 0.0f) ? 1 : 3;
  }
  return -1;
}

float HardwareBSP::readBatteryVoltage() {
  uint32_t sumMv = 0;
  for (int i = 0; i < 8; i++) {
    sumMv += analogReadMilliVolts(PIN_BAT_ADC);
  }
  // Waveshare voltage divider: 200k / 100k -> factor 3.0
  return (sumMv / 8.0f) * 3.0f / 1000.0f;
}

bool HardwareBSP::lvglLock(int timeoutMs) {
  if (!s_lvglMux) return true;
  TickType_t ticks = (timeoutMs < 0) ? portMAX_DELAY : pdMS_TO_TICKS(timeoutMs);
  return xSemaphoreTakeRecursive(s_lvglMux, ticks) == pdTRUE;
}

void HardwareBSP::lvglUnlock() {
  if (s_lvglMux) xSemaphoreGiveRecursive(s_lvglMux);
}

void HardwareBSP::tickLvgl() {
  if (lvglLock(20)) {
    lv_timer_handler();
    lvglUnlock();
  }
}
