/*
 * ESP32-C6 Super Mini Hardware Abstraction Layer Header
 */

#ifndef ESP32C6_SUPERMINI_HAL_H
#define ESP32C6_SUPERMINI_HAL_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "esp_lcd_types.h"
#include "lvgl.h"

/* GPIO Pin Definitions (ESP32-C6) */

/* Display pins (SSD1306 / SH1106  I2C) */
#define ESP32C6_LCD_SDA_PIN      6  /* I2C SDA (GPIO6) */
#define ESP32C6_LCD_SCL_PIN      7  /* I2C SCL (GPIO7) */
#define ESP32C6_LCD_RST_PIN      4  /* Reset — tie HIGH if not connected */
#define ESP32C6_LCD_I2C_ADDR     0x3C /* 0x3C or 0x3D */
#define ESP32C6_LCD_I2C_PORT     0    /* I2C port number */

// Display Pins (I2C)
#define ESP32C6_I2C_SDA_PIN      6
#define ESP32C6_I2C_SCL_PIN      7

// Button Pins
#define ESP32C6_BTN_1_PIN        1  /* Top: Record/Shutter (BTN 1) */
#define ESP32C6_BTN_2_PIN        20 /* Middle: Pairing (BTN 2) */
#define ESP32C6_BTN_3_PIN        13 /* Bottom: QS/Mode (BTN 3) */

/* Battery Voltage Divider Pin (1S LiPo) */
#define ESP32C6_BATTERY_ADC_PIN  0  /* GPIO 0 (ADC1_CHANNEL_0) */

/* Display resolution */
#define ESP32C6_LCD_H_RES        128
#define ESP32C6_LCD_V_RES        64

/* WS2812B LED pin */
#define ESP32C6_LED_DIN_PIN      8

/* Function prototypes */
int esp32c6_supermini_init(void);
int esp32c6_supermini_power_init(void);
int esp32c6_supermini_display_init(void);
int esp32c6_supermini_buttons_init(void);
int esp32c6_supermini_battery_init(void);

uint16_t esp32c6_supermini_get_battery_mv(void);
uint8_t esp32c6_supermini_get_battery_percentage(void);
bool esp32c6_supermini_is_charging(void);

bool esp32c6_supermini_button_a_pressed(void);
bool esp32c6_supermini_button_b_pressed(void);
bool esp32c6_supermini_button_c_pressed(void);

void esp32c6_supermini_display_set_brightness(uint8_t brightness);

// Send a raw 1024-byte frame buffer directly to the OLED
void esp32c6_supermini_display_flush(const uint8_t *buffer);
void esp32c6_supermini_display_sleep(void);

esp_lcd_panel_handle_t esp32c6_supermini_get_display_handle(void);
void esp32c6_supermini_display_clear(uint16_t color);
void esp32c6_supermini_backlight_on(void);
lv_display_t *esp32c6_supermini_lvgl_init(void);

/* Monochrome color definitions */
#define ESP32C6_COLOR_BLACK      0
#define ESP32C6_COLOR_WHITE      1

#endif /* ESP32C6_SUPERMINI_HAL_H */
