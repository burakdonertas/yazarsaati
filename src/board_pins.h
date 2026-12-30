#pragma once

// ============================================================================
// Waveshare ESP32-S3-Touch-LCD-2 (2.0" 240x320 IPS, ST7789T3 + CST816D)
// Verified against official Waveshare ESP32-S3-Touch-LCD-2 Demo BSP
// ============================================================================

// Display SPI (ST7789T3, IPS = true)
#define PIN_LCD_SCLK     39
#define PIN_LCD_MOSI     38
#define PIN_LCD_MISO     40
#define PIN_LCD_DC       42
#define PIN_LCD_CS       45
#define PIN_LCD_RST      -1
#define PIN_LCD_BL        1

#define LCD_NATIVE_W    240
#define LCD_NATIVE_H    320

// Backlight LEDC PWM
#define LCD_BL_LEDC_CH    0
#define LCD_BL_LEDC_FREQ  5000
#define LCD_BL_LEDC_BITS  10

// Shared I2C Bus (CST816D Capacitive Touch + QMI8658 6-Axis IMU)
#define PIN_I2C_SDA      48
#define PIN_I2C_SCL      47
#define PIN_TP_INT       46
#define PIN_TP_RST       -1

#define I2C_ADDR_CST816  0x15
#define I2C_ADDR_QMI8658 0x6B

// MicroSD Card (shares SPI bus with LCD)
#define PIN_SD_CS        41

// Battery Voltage Divider ADC
#define PIN_BAT_ADC       5

// Onboard BOOT button
#define PIN_BOOT_BTN      0
