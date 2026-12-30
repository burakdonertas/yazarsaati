#pragma once
#include <Arduino.h>
#include <lvgl.h>

class HardwareBSP {
public:
  bool begin(uint8_t initialRotation = 0);
  void setBacklight(uint8_t percent);
  uint8_t getBacklight() const { return _currentBacklight; }
  void setRotation(uint8_t rot, uint16_t clearColor565 = 0xF79E);  // 0..3
  uint8_t getRotation() const { return _rotation; }
  uint16_t width() const;
  uint16_t height() const;

  bool isTouchOk() const { return _touchOk; }
  bool isImuOk() const { return _imuOk; }
  bool isSdOk() const { return _sdOk; }

  // Read accelerometer in g-units (returns false if IMU unavailable)
  bool readAccel(float &ax, float &ay, float &az);
  // Suggest rotation 0..3 based on gravity vector (returns -1 if flat/uncertain)
  int8_t detectImuRotation();

  // Read battery voltage (V)
  float readBatteryVoltage();

  // Thread safety for LVGL calls
  bool lvglLock(int timeoutMs = -1);
  void lvglUnlock();

  // Called regularly from loop() or LVGL task
  void tickLvgl();

private:
  uint8_t _rotation = 0;
  uint8_t _currentBacklight = 80;
  bool _touchOk = false;
  bool _imuOk = false;
  bool _sdOk = false;

  bool initTouch();
  bool initImu();
  void initBacklight();
};

extern HardwareBSP g_bsp;
