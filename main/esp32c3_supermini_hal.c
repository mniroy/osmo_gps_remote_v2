#include "esp32c3_supermini_hal.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "C3_HAL"

static bool s_led_state = false;
static boot_button_callback_t s_button_callback = NULL;

static void boot_button_task(void *pvParameters) {
    int press_ticks = 0;
    bool was_pressed = false;

    while (1) {
        // BOOT button on ESP32-C3 Super Mini (GPIO 9) is active-low (0 when pressed)
        bool is_pressed = (gpio_get_level(ESP32C3_BOOT_BUTTON_GPIO) == 0);

        if (is_pressed) {
            press_ticks++;
            was_pressed = true;
        } else {
            if (was_pressed) {
                bool is_long_press = (press_ticks >= 100); // 100 * 20ms = 2.0 seconds
                ESP_LOGI(TAG, "BOOT button released! Duration: %d ms (long_press=%d)",
                         press_ticks * 20, is_long_press);
                if (s_button_callback != NULL) {
                    s_button_callback(is_long_press);
                }
                press_ticks = 0;
                was_pressed = false;
            }
        }

        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

esp_err_t esp32c3_supermini_init(void) {
    ESP_LOGI(TAG, "Initializing ESP32-C3 Super Mini HAL (LED: GPIO %d, BOOT: GPIO %d)",
             ESP32C3_LED_GPIO, ESP32C3_BOOT_BUTTON_GPIO);

    // Configure LED
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << ESP32C3_LED_GPIO),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    esp_err_t ret = gpio_config(&io_conf);
    if (ret == ESP_OK) {
        esp32c3_supermini_set_led(false);
    } else {
        ESP_LOGE(TAG, "Failed to configure LED GPIO %d: %s", ESP32C3_LED_GPIO, esp_err_to_name(ret));
    }

    // Configure BOOT button (GPIO 9)
    gpio_config_t btn_conf = {
        .pin_bit_mask = (1ULL << ESP32C3_BOOT_BUTTON_GPIO),
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    ret = gpio_config(&btn_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure BOOT button GPIO %d: %s",
                 ESP32C3_BOOT_BUTTON_GPIO, esp_err_to_name(ret));
        return ret;
    }

    xTaskCreate(boot_button_task, "boot_btn_task", 3072, NULL, 5, NULL);
    return ESP_OK;
}

void esp32c3_supermini_set_led(bool on) {
    s_led_state = on;
    gpio_set_level(ESP32C3_LED_GPIO, on ? 0 : 1);
}

void esp32c3_supermini_toggle_led(void) {
    esp32c3_supermini_set_led(!s_led_state);
}

void esp32c3_supermini_set_button_callback(boot_button_callback_t cb) {
    s_button_callback = cb;
}
