#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "esp_log.h"
#include "light_logic.h"
#include "esp32c3_supermini_hal.h"
#include "connect_logic.h"
#include "gps_reader.h"
#include "ble.h"

#define TAG "LIGHT_LOGIC"

static TimerHandle_t s_led_timer = NULL;
static uint8_t s_heartbeat_step = 0;

/**
 * @brief Periodic timer callback running every 50ms to manage status LED behavior:
 * - If no camera connected -> LED OFF
 * - If camera connected + no satellite lock -> Heartbeat double-pulse blink
 * - If camera connected + satellite locked -> Solid ON
 */
static void led_timer_callback(TimerHandle_t xTimer) {
    connect_state_t state = connect_logic_get_state();
    bool is_connected = (state == PROTOCOL_CONNECTED) || ble_is_camera_connected(0);

    if (!is_connected) {
        // Condition 1: No camera connected -> turn LED OFF
        esp32c3_supermini_set_led(false);
        s_heartbeat_step = 0;
        return;
    }

    bool has_gps_fix = gps_has_fix();

    if (has_gps_fix) {
        // Condition 3: Camera connected AND satellite locked -> solid ON
        esp32c3_supermini_set_led(true);
        s_heartbeat_step = 0;
    } else {
        // Condition 2: Camera connected AND no satellite locked -> heartbeat blink
        // Heartbeat pattern over a 1000ms cycle (20 steps of 50ms):
        // Step 0: ON (50ms)
        // Step 1: OFF (50ms)
        // Step 2: ON (50ms)
        // Step 3-19: OFF (850ms)
        if (s_heartbeat_step == 0 || s_heartbeat_step == 2) {
            esp32c3_supermini_set_led(true);
        } else {
            esp32c3_supermini_set_led(false);
        }

        s_heartbeat_step = (s_heartbeat_step + 1) % 20;
    }
}

int init_light_logic(void) {
    ESP_LOGI(TAG, "Initializing status LED logic...");
    esp32c3_supermini_init();

    // Create 50ms periodic timer
    s_led_timer = xTimerCreate("led_status_timer", pdMS_TO_TICKS(50), pdTRUE, NULL, led_timer_callback);
    if (s_led_timer != NULL) {
        xTimerStart(s_led_timer, 0);
        ESP_LOGI(TAG, "Status LED timer started successfully (50ms tick)");
        return 0;
    } else {
        ESP_LOGE(TAG, "Failed to create LED status timer");
        return -1;
    }
}