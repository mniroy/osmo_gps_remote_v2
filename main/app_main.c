#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "esp32c3_supermini_hal.h"
#include "light_logic.h"
#include "connect_logic.h"
#include "gps_reader.h"
#include "command_logic.h"
#include "dji_protocol_data_structures.h"
#include "log_config.h"
#include "ui.h"
#include "ble.h"

static const char *TAG = "MAIN";

/* Configuration constants for GPS data transmission */
#define MAX_HORIZONTAL_ACCURACY 30.0f
#define MAX_VERTICAL_ACCURACY 50.0f
#define GPS_SEND_INTERVAL_MS 100

/**
 * @brief GPS data transmission task (runs at 10Hz when connected)
 */
static void gps_transmission_task(void *pvParameters) {
    static const char *TAG_TASK = "GPS_TX_TASK";
    ESP_LOGI(TAG_TASK, "GPS transmission task started (10Hz target)");

    uint32_t last_log_time = 0;
    bool last_had_fix = false;
    uint32_t last_gps_send_time = 0;

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(100));

        uint32_t current_time = xTaskGetTickCount() * portTICK_PERIOD_MS;
        connect_state_t state = connect_logic_get_state();

        if (state != PROTOCOL_CONNECTED && !ble_is_camera_connected(0)) {
            continue;
        }

        gps_data_t gps_data;
        if (gps_get_data(&gps_data) != ESP_OK) {
            continue;
        }

        if (!gps_data.has_fix || gps_data.satellite_count == 0) {
            if (last_had_fix || (current_time - last_log_time > 10000)) {
                ESP_LOGI(TAG_TASK, "Waiting for GPS fix (Satellites: %d)", gps_data.satellite_count);
                last_log_time = current_time;
            }
            last_had_fix = false;
            continue;
        }

        uint32_t gps_age_ms = gps_get_last_update_age_ms();
        if (gps_age_ms > 5000) {
            if (current_time - last_log_time > 10000) {
                ESP_LOGW(TAG_TASK, "GPS data stale (%lu ms)", (unsigned long)gps_age_ms);
                last_log_time = current_time;
            }
            continue;
        }

        float horizontal_acc = (gps_data.hdop > 0.0f) ? (gps_data.hdop * 5.0f) : 5.0f;
        float vertical_acc = (gps_data.vdop > 0.0f) ? (gps_data.vdop * 5.0f) : 10.0f;

        if (horizontal_acc > MAX_HORIZONTAL_ACCURACY || vertical_acc > MAX_VERTICAL_ACCURACY) {
            if (current_time - last_log_time > 10000) {
                ESP_LOGW(TAG_TASK, "GPS accuracy too low (H: %.1fm, V: %.1fm)", horizontal_acc, vertical_acc);
                last_log_time = current_time;
            }
            continue;
        }

        if (current_time - last_gps_send_time < GPS_SEND_INTERVAL_MS) {
            continue;
        }

        if (!last_had_fix) {
            ESP_LOGI(TAG_TASK, "✓ GPS fix acquired! Transmitting telemetry to camera.");
            ESP_LOGI(TAG_TASK, "  Pos: %.6f, %.6f, Alt: %.1fm, Sats: %d",
                     gps_data.latitude, gps_data.longitude, gps_data.altitude, gps_data.satellite_count);
            last_had_fix = true;
            last_log_time = current_time;
        }

        struct tm timeinfo = {0};
        if (gps_data.has_time_date) {
            timeinfo.tm_year = gps_data.year - 1900;
            timeinfo.tm_mon  = gps_data.month - 1;
            timeinfo.tm_mday = gps_data.day;
            timeinfo.tm_hour = gps_data.hour;
            timeinfo.tm_min  = gps_data.minute;
            timeinfo.tm_sec  = gps_data.second;
        } else {
            time_t now;
            time(&now);
            localtime_r(&now, &timeinfo);
        }

        int original_hour = timeinfo.tm_hour;
        timeinfo.tm_hour = (timeinfo.tm_hour + 8) % 24;
        if (original_hour + 8 >= 24) {
            timeinfo.tm_mday++;
            time_t adjusted_time = mktime(&timeinfo);
            localtime_r(&adjusted_time, &timeinfo);
        }

        int32_t year_month_day = (timeinfo.tm_year + 1900) * 10000 +
                                 (timeinfo.tm_mon + 1) * 100 +
                                 timeinfo.tm_mday;
        int32_t hour_minute_second = timeinfo.tm_hour * 10000 +
                                     timeinfo.tm_min * 100 +
                                     timeinfo.tm_sec;

        int32_t gps_latitude = (int32_t)(gps_data.latitude * 1e7f);
        int32_t gps_longitude = (int32_t)(gps_data.longitude * 1e7f);
        int32_t height = (int32_t)(gps_data.altitude * 1000.0f);

        float course_rad = gps_data.course * M_PI / 180.0f;
        float speed_cm_per_s = gps_data.speed * 100.0f;
        float speed_to_north = speed_cm_per_s * cosf(course_rad);
        float speed_to_east = speed_cm_per_s * sinf(course_rad);
        float speed_to_wnward = 0.0f;

        float horizontal_accuracy = (gps_data.hdop > 0.0f) ? (gps_data.hdop * 5.0f) : 5.0f;
        float vertical_accuracy = (gps_data.vdop > 0.0f) ? (gps_data.vdop * 5.0f) : 10.0f;
        float speed_accuracy = 0.5f;

        gps_data_push_command_frame_t gps_frame = {
            .year_month_day = year_month_day,
            .hour_minute_second = hour_minute_second,
            .gps_longitude = gps_longitude,
            .gps_latitude = gps_latitude,
            .height = height,
            .speed_to_north = speed_to_north,
            .speed_to_east = speed_to_east,
            .speed_to_wnward = speed_to_wnward,
            .vertical_accuracy = vertical_accuracy,
            .horizontal_accuracy = horizontal_accuracy,
            .speed_accuracy = speed_accuracy,
            .satellite_number = gps_data.satellite_count,
        };

        for (int cam_idx = 0; cam_idx < NUM_CAMERAS; cam_idx++) {
            if (g_camera_states[cam_idx].connection_state == CAM_STATE_CONNECTED ||
                ble_is_camera_connected(cam_idx)) {
                command_logic_push_gps_data(cam_idx, &gps_frame);
            }
        }

        static uint32_t last_tx_log = 0;
        if (current_time - last_tx_log > 5000) {
            ESP_LOGI(TAG_TASK, "GPS telemetry sent: Lat=%.6f, Lon=%.6f, Alt=%.1fm, Sats=%d",
                     gps_data.latitude, gps_data.longitude, gps_data.altitude, gps_data.satellite_count);
            last_tx_log = current_time;
        }

        last_gps_send_time = current_time;
    }
}

static void on_boot_button_pressed(bool long_press) {
    if (long_press) {
        ESP_LOGI(TAG, "==================================================");
        ESP_LOGI(TAG, "BOOT BUTTON LONG PRESS (>2s): Resetting pairing & entering PAIRING mode!");
        ESP_LOGI(TAG, "==================================================");
        ble_disconnect(0);
        clear_all_paired_cameras_in_nvs();
        connect_logic_full_connect(0, SCAN_MODE_PAIRING);
    } else {
        ESP_LOGI(TAG, "==================================================");
        ESP_LOGI(TAG, "BOOT BUTTON SHORT PRESS: Triggering instant connect/pairing scan!");
        ESP_LOGI(TAG, "==================================================");
        ble_disconnect(0);
        if (has_paired_camera()) {
            connect_logic_full_connect(0, SCAN_MODE_SLOT_RECONNECT);
        } else {
            connect_logic_full_connect(0, SCAN_MODE_PAIRING);
        }
    }
}

/**
 * @brief Application entry point
 */
void app_main(void) {
    app_log_set_level(APP_DEFAULT_LOG_LEVEL);
    ESP_LOGI(TAG, "Starting Osmo GPS Remote on ESP32-C3 Super Mini...");

    // 1. Initialize built-in status LED HAL (GPIO 8)
    esp32c3_supermini_init();

    // 2. Initialize Status LED logic
    if (init_light_logic() != 0) {
        ESP_LOGE(TAG, "Failed to initialize status LED logic");
    }

    // 3. Initialize Bluetooth Low Energy subsystem
    ESP_LOGI(TAG, "Initializing BLE stack...");
    if (connect_logic_ble_init() != 0) {
        ESP_LOGE(TAG, "Failed to initialize BLE");
        return;
    }

    // 4. Initialize NVS and load camera pairing store
    ui_early_init();
    ui_init();

    // 5. Initialize ATGM336H GPS module (UART1: TX=3, RX=4, Baud=9600)
    ESP_LOGI(TAG, "Initializing ATGM336H GPS module...");
    if (gps_init() != ESP_OK) {
        ESP_LOGW(TAG, "GPS initialization failed (continuing without GPS)");
    } else {
        xTaskCreate(gps_transmission_task, "gps_tx_task", 4096, NULL, 5, NULL);
    }

    // Register BOOT button callback handler (GPIO 9)
    esp32c3_supermini_set_button_callback(on_boot_button_pressed);

    ESP_LOGI(TAG, "System initialization complete. Entering main connection loop...");

    while (1) {
        bool connected = ble_is_camera_connected(0) || (connect_logic_get_state() == PROTOCOL_CONNECTED);

        if (!connected) {
            if (!has_paired_camera()) {
                ESP_LOGI(TAG, "No paired camera found in NVS. Starting BLE pairing scan...");
                connect_logic_full_connect(0, SCAN_MODE_PAIRING);
            } else {
                ESP_LOGI(TAG, "Paired camera found. Attempting auto-reconnect...");
                int res = connect_logic_full_connect(0, SCAN_MODE_SLOT_RECONNECT);
                if (res != 0) {
                    ESP_LOGW(TAG, "Auto-reconnect failed or timed out. Falling back to pairing scan...");
                    connect_logic_full_connect(0, SCAN_MODE_PAIRING);
                }
            }
        }

        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}