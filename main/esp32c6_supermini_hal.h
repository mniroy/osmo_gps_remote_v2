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

/* Display pins (SSD1306 SPI) */
#define ESP32C6_LCD_MOSI_PIN     7  /* SPI Data/MOSI (GPIO7) */
#define ESP32C6_LCD_SCLK_PIN     6  /* SPI CLK (GPIO6) */
#define ESP32C6_LCD_CS_PIN       14 /* Chip Select (GPIO14) */
#define ESP32C6_LCD_DC_PIN       5  /* Data/Command (GPIO5) */
#define ESP32C6_LCD_RST_PIN      4  /* Reset (GPIO4) */

/* Display resolution */
#define ESP32C6_LCD_H_RES        128
#define ESP32C6_LCD_V_RES        64

/* Button pins */
#define ESP32C6_BTN_1_PIN        20 /* Record/Scan (BTN 1) */
#define ESP32C6_BTN_2_PIN        1  /* QS Mode (BTN 2) */
#define ESP32C6_BTN_3_PIN        0  /* Wake/Sleep (BTN 3) */

/* WS2812B LED pin */
#define ESP32C6_LED_DIN_PIN      8

/* Function prototypes */
int esp32c6_supermini_init(void);
int esp32c6_supermini_power_init(void);
int esp32c6_supermini_display_init(void);
int esp32c6_supermini_buttons_init(void);

bool esp32c6_supermini_button_a_pressed(void);
bool esp32c6_supermini_button_b_pressed(void);
bool esp32c6_supermini_button_c_pressed(void);

void esp32c6_supermini_display_set_brightness(uint8_t brightness);
esp_lcd_panel_handle_t esp32c6_supermini_get_display_handle(void);
void esp32c6_supermini_display_clear(uint16_t color);
void esp32c6_supermini_backlight_on(void);
lv_display_t *esp32c6_supermini_lvgl_init(void);

/* Monochrome color definitions */
#define ESP32C6_COLOR_BLACK      0
#define ESP32C6_COLOR_WHITE      1

#endif /* ESP32C6_SUPERMINI_HAL_H */
