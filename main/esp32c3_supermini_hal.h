#ifndef ESP32C3_SUPERMINI_HAL_H
#define ESP32C3_SUPERMINI_HAL_H

#include <stdbool.h>
#include "esp_err.h"
#include "driver/gpio.h"

#define ESP32C3_LED_GPIO         GPIO_NUM_8
#define ESP32C3_BOOT_BUTTON_GPIO GPIO_NUM_9

typedef void (*boot_button_callback_t)(bool long_press);

/**
 * @brief Initialize ESP32-C3 Super Mini hardware (Status LED & BOOT button)
 */
esp_err_t esp32c3_supermini_init(void);

/**
 * @brief Set status LED state
 * @param on true to turn LED ON, false to turn OFF
 */
void esp32c3_supermini_set_led(bool on);

/**
 * @brief Toggle status LED state
 */
void esp32c3_supermini_toggle_led(void);

/**
 * @brief Register callback function for BOOT button press events
 */
void esp32c3_supermini_set_button_callback(boot_button_callback_t cb);

#endif /* ESP32C3_SUPERMINI_HAL_H */
