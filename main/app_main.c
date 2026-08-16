/*
 * DJI Camera Remote Control - Main Application Entry Point
 * 
 * This file contains the main application entry point and core system initialization
 * for the DJI camera remote control system running on M5Stack Basic V2.7 hardware.
 * 
 * The system provides a Bluetooth Low Energy (BLE) interface to control DJI cameras
 * with features including:
 * - Camera connection management
 * - Shutter control (photo/video recording)
 * - Camera mode switching
 * - Sleep/wake functionality
 * - GPIO trigger support for external hardware
 * 
 * Hardware: M5Stack Basic V2.7 (ESP32-based)
 * Display: 320x240 TFT LCD
 * Connectivity: Bluetooth Low Energy
 */

#include "freertos/FreeRTOS.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include <time.h>
#include <math.h>

#include "connect_logic.h"
#include "light_logic.h"
#include "sdkconfig.h"

/* Board HAL selection — driven by Kconfig (main/Kconfig.projbuild) */
#if defined(CONFIG_BOARD_M5STACK_BASIC_V27)
  #include "m5stack_basic_v27_hal.h"
  #define HAL_INIT()                m5stack_basic_v27_init()
  #define HAL_LVGL_INIT()           m5stack_basic_v27_lvgl_init()
  #define HAL_BACKLIGHT_ON()        m5stack_basic_v27_backlight_on()
  #define HAL_BTN_A_PRESSED()       m5stack_basic_v27_button_a_pressed()
  #define HAL_BTN_B_PRESSED()       m5stack_basic_v27_button_b_pressed()
  #define HAL_BTN_C_PRESSED()       m5stack_basic_v27_button_c_pressed()
#elif defined(CONFIG_BOARD_WAVESHARE_S3_LCD19)
  #include "waveshare_s3_lcd19_hal.h"
  #define HAL_INIT()                waveshare_s3_lcd19_init()
  #define HAL_LVGL_INIT()           waveshare_s3_lcd19_lvgl_init()
  #define HAL_BACKLIGHT_ON()        waveshare_s3_lcd19_backlight_on()
  #define HAL_BTN_A_PRESSED()       waveshare_s3_lcd19_button_a_pressed()
  #define HAL_BTN_B_PRESSED()       waveshare_s3_lcd19_button_b_pressed()
  #define HAL_BTN_C_PRESSED()       waveshare_s3_lcd19_button_c_pressed()
#elif defined(CONFIG_BOARD_ESP32C6_SUPERMINI)
  #include "esp32c6_supermini_hal.h"
  #define HAL_INIT()                esp32c6_supermini_init()
  #define HAL_LVGL_INIT()           esp32c6_supermini_lvgl_init()
  #define HAL_BACKLIGHT_ON()        esp32c6_supermini_backlight_on()
  #define HAL_BTN_A_PRESSED()       esp32c6_supermini_button_a_pressed()
  #define HAL_BTN_B_PRESSED()       esp32c6_supermini_button_b_pressed()
  #define HAL_BTN_C_PRESSED()       esp32c6_supermini_button_c_pressed()
#else
  #error "No board target defined. Set CONFIG_BOARD_M5STACK_BASIC_V27, CONFIG_BOARD_WAVESHARE_S3_LCD19, or CONFIG_BOARD_ESP32C6_SUPERMINI."
#endif

#include "ui.h"
#include "ui_layout.h"
#include "ui_screen_splash.h"
#include "lvgl_icons.h"
#include "esp_lvgl_port.h"
#include "../gps/gps_reader.h"
#include "command_logic.h"
#include "freertos/task.h"
#include "dji_protocol_data_structures.h"
#include "../log_config.h"
#include "ui_oled.h"

#include "esp_sleep.h"

static void enter_deep_sleep(void) {
    ESP_LOGI("MAIN", "Entering deep sleep...");
    extern void gps_sleep(void);
    gps_sleep();

#ifdef CONFIG_BOARD_ESP32C6_SUPERMINI
    extern void esp32c6_supermini_display_sleep(void);
    esp32c6_supermini_display_sleep();
#endif

    // Turn off LED if applicable (M5Stack or others). C6 SuperMini has no active LED in this codebase.
    // light_logic usually handles LED, but we can just let it sleep since power is cut or ESP enters deep sleep.
    
#ifdef CONFIG_BOARD_ESP32C6_SUPERMINI
    // On ESP32-C6, only LP_IOs (GPIO 0-7) can wake from deep sleep.
    // GPIO 1 (ESP32C6_BTN_1_PIN) is used for wakeup. GPIO 0 is now used for battery ADC.
    uint64_t mask = (1ULL << ESP32C6_BTN_1_PIN);
    esp_err_t err = esp_deep_sleep_enable_gpio_wakeup(mask, ESP_GPIO_WAKEUP_GPIO_LOW);
    if (err != ESP_OK) {
        ESP_LOGE("MAIN", "Failed to enable deep sleep wakeup: %d", err);
    }
#endif

    vTaskDelay(pdMS_TO_TICKS(100)); // allow UART/I2C to finish
    esp_deep_sleep_start();
}

/* Forward declaration for GPS transmission task */
static void gps_transmission_task(void *pvParameters);

/**
 * @brief Main application entry point
 * 
 * This function serves as the ESP-IDF application entry point and implements
 * the complete system initialization sequence followed by the main event loop.
 * 
 * Initialization sequence:
 * 1. M5Stack Basic V2.7 hardware (display, buttons, power management)
 * 2. RGB LED light system
 * 3. Bluetooth Low Energy subsystem
 * 4. User interface system (including GPIO triggers)
 * 
 * Main loop handles:
 * - Power button monitoring (3-second hold for shutdown)
 * - User input from physical buttons
 * - GPIO trigger processing from external hardware
 * - Display updates
 * 
 * @note This function never returns under normal operation
 */
void app_main(void) {
    static const char *TAG = "MAIN";
    int res = 0;

    /* 
     * LOGGING CONFIGURATION
     * Configure global log level before any subsystems start logging
     */
    app_log_set_level(APP_DEFAULT_LOG_LEVEL);

    /* 
     * HARDWARE INITIALIZATION PHASE
     * Initialize all hardware components in dependency order
     */
    
    /* Initialize M5Stack Basic V2.7 hardware platform
     * This includes: display controller, button GPIO, power management,
     * I2C bus, SPI bus, and other core hardware peripherals
     */
    res = HAL_INIT();
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize hardware platform");
        return;
    }
    ESP_LOGI(TAG, "Hardware platform initialized");

#ifdef CONFIG_BOARD_ESP32C6_SUPERMINI
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO) {
        ESP_LOGI(TAG, "Woke up from deep sleep via GPIO. Checking if button held for 2s...");
        uint32_t boot_time = xTaskGetTickCount();
        bool held = true;
        int unpressed_count = 0;
        
        while(xTaskGetTickCount() - boot_time < pdMS_TO_TICKS(2000)) {
            if (!HAL_BTN_A_PRESSED() && !HAL_BTN_B_PRESSED() && !HAL_BTN_C_PRESSED()) {
                unpressed_count++;
                if (unpressed_count > 4) { // tolerate up to 200ms of bounce
                    held = false;
                    break;
                }
            } else {
                unpressed_count = 0;
            }
            vTaskDelay(pdMS_TO_TICKS(50));
        }
        
        if (!held) {
            ESP_LOGI(TAG, "Button released early. Going back to sleep.");
            enter_deep_sleep();
        }
        ESP_LOGI(TAG, "Button held for 2s. Fully waking up!");
        // Wait for release before continuing to prevent accidental trigger
        while (HAL_BTN_A_PRESSED() || HAL_BTN_B_PRESSED() || HAL_BTN_C_PRESSED()) {
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }
#endif

    /* Initialize RGB LED light system
     * Sets up the WS2812 LED strip driver for status indication
     * Colors indicate: connection state, operation status, errors
     */
    res = init_light_logic();
    if (res != 0) {
        ESP_LOGE(TAG, "Failed to initialize light logic");
        return;
    }
    ESP_LOGI(TAG, "Light logic initialized");

    /* Initialize Bluetooth Low Energy subsystem
     * Configures ESP32 BLE stack for DJI camera communication
     * Sets up GATT client, advertising scanner, and connection management
     */
    ESP_LOGI(TAG, "Initializing Bluetooth...");
    res = connect_logic_ble_init();
    if (res != 0) {
        ESP_LOGE(TAG, "Failed to initialize Bluetooth");
        return;
    }
    ESP_LOGI(TAG, "Bluetooth initialized successfully");

    /* Initialize GPS module
     * Sets up UART2 communication with M5Stack Module GPS v2.0
     * and starts NMEA parsing task
     */
    ESP_LOGI(TAG, "Initializing GPS module...");
    res = gps_init();
    if (res != ESP_OK) {
        ESP_LOGW(TAG, "Failed to initialize GPS module (continuing without GPS)");
    } else {
        ESP_LOGI(TAG, "GPS module initialized successfully");
        
        /* Create 10Hz GPS data transmission task
         * Sends GPS position to camera every 100ms when connected
         */
        xTaskCreate(gps_transmission_task, "gps_tx_task", 4096, NULL, 5, NULL);
        ESP_LOGI(TAG, "GPS transmission task created (10Hz)");
    }

#ifndef CONFIG_BOARD_ESP32C6_SUPERMINI
    /* Initialize LVGL display framework */
    lv_display_t *lvgl_disp = HAL_LVGL_INIT();
    if (lvgl_disp == NULL) {
        ESP_LOGE(TAG, "Failed to initialize LVGL display");
        return;
    }
    ESP_LOGI(TAG, "LVGL display initialized");

    lvgl_port_lock(0);
    lv_obj_t *splash = ui_screen_splash_create();
    lv_screen_load(splash);
    lvgl_port_unlock();

    vTaskDelay(pdMS_TO_TICKS(100));
    HAL_BACKLIGHT_ON();

    ui_layout_init(lvgl_disp);
    lvgl_icons_init();

    ui_early_init();

    vTaskDelay(pdMS_TO_TICKS(1900));

    ui_init();
    ESP_LOGI(TAG, "UI system initialized");

    lvgl_port_lock(0);
    ui_screen_splash_destroy();
    lvgl_port_unlock();
#else
    /* Use custom lightweight OLED UI for C6 */
    HAL_BACKLIGHT_ON(); // (No-op on OLED, but good practice)
    ui_early_init();    // Still need to load NVS and start boot scan
    ui_oled_init();
    ESP_LOGI(TAG, "OLED UI system initialized");
#endif

    /* System ready - log operational information for user */
    ESP_LOGI(TAG, "System ready - Icon-based UI active!");
    ESP_LOGI(TAG, "Button A: Select/execute current option");
    ESP_LOGI(TAG, "Button B: Cycle through options");

    /*
     * MAIN APPLICATION EVENT LOOP
     * Handles all user input, system events, and display updates
     */
    
    /* Power button state tracking for shutdown detection */
    static uint32_t power_button_hold_time = 0;
    static bool power_button_was_pressed = false;
    
    while (1) {
        /*
         * POWER MANAGEMENT
         * Monitor power button for 3-second hold to initiate shutdown
         */
        bool power_button_pressed = HAL_BTN_C_PRESSED();
        
        if (power_button_pressed && !power_button_was_pressed) {
            /* Power button press detected - start hold timer */
            power_button_hold_time = 0;
            power_button_was_pressed = true;
            ESP_LOGI(TAG, "Power button pressed - hold for 3s to shutdown");
            
        } else if (power_button_pressed && power_button_was_pressed) {
            /* Power button held - increment timer and check for shutdown threshold */
            power_button_hold_time += 50;
            
            if (power_button_hold_time >= 3000) {
                ESP_LOGI(TAG, "Power button held for 3s - shutting down");
                
                /* Display shutdown message to user */
                ui_show_message("Shutting down...", 0, 1000);
                
                /* M5Stack Basic V2.7 does not have a power hold circuit
                 * Power management is handled differently - may need to enter deep sleep
                 * For now, just log the shutdown request
                 */
                ESP_LOGI(TAG, "Power button held - shutdown requested (power management not implemented)");
                
                /* Infinite loop in case shutdown fails */
                while(1) {
                    vTaskDelay(pdMS_TO_TICKS(1000));
                }
            }
        } else if (!power_button_pressed && power_button_was_pressed) {
            /* Power button released before shutdown threshold - reset timer */
            power_button_was_pressed = false;
            power_button_hold_time = 0;
        }

        /*
         * USER INPUT HANDLING
         * Process physical button presses with debouncing
         */
        
        /* Deep Sleep Combo: Top (A) + Bottom (C) for 5 seconds */
        if (HAL_BTN_A_PRESSED() && HAL_BTN_C_PRESSED()) {
            uint32_t press_start = xTaskGetTickCount();
            bool held = true;
            while(xTaskGetTickCount() - press_start < pdMS_TO_TICKS(5000)) {
                if (!HAL_BTN_A_PRESSED() || !HAL_BTN_C_PRESSED()) {
                    held = false;
                    break;
                }
                vTaskDelay(pdMS_TO_TICKS(50));
            }
            if (held) {
                enter_deep_sleep();
            }
            // If released early, wait for release to avoid triggering individual buttons
            while (HAL_BTN_A_PRESSED() || HAL_BTN_C_PRESSED()) {
                vTaskDelay(pdMS_TO_TICKS(50));
            }
            vTaskDelay(pdMS_TO_TICKS(200));
            continue; // Skip individual button checks this loop
        }

        /* Button A: Screen-aware action
         * Main Screen: Shutter control (photo/video)
         * Pairing Screen: Select item
         * Settings Screen: Execute action
         */
        if (HAL_BTN_A_PRESSED()) {
            ESP_LOGI(TAG, "Button A pressed");
#ifndef CONFIG_BOARD_ESP32C6_SUPERMINI
            ui_handle_button_a();
#else
            ui_oled_handle_button_a();
#endif
            
            /* Wait for button release to prevent multiple triggers */
            while (HAL_BTN_A_PRESSED()) {
                vTaskDelay(pdMS_TO_TICKS(50));
            }
            vTaskDelay(pdMS_TO_TICKS(200));
        }

        /* Button B: Screen-aware navigation or Reconnect / Re-pair */
        if (HAL_BTN_B_PRESSED()) {
            ESP_LOGI(TAG, "Button B pressed");
            uint32_t press_start = xTaskGetTickCount();
            bool is_long_press = false;
            while (HAL_BTN_B_PRESSED()) {
                if (xTaskGetTickCount() - press_start >= pdMS_TO_TICKS(2000)) {
                    is_long_press = true;
                }
                vTaskDelay(pdMS_TO_TICKS(50));
            }

            if (is_long_press && !command_logic_slot_is_connected(0)) {
                ESP_LOGI(TAG, "Button B long pressed (>2s) - Force fresh auto-pairing on Slot 0");
                g_camera_states[0].is_paired = false;
                save_all_cameras_to_nvs();
                ui_start_auto_pairing(0);
            } else {
#ifndef CONFIG_BOARD_ESP32C6_SUPERMINI
                ui_handle_button_b();
#else
                ui_oled_handle_button_b();
#endif
            }
            vTaskDelay(pdMS_TO_TICKS(200));
        }

        /* Button C: Open pairing or settings
         * Only works on Main Screen for single camera selection
         * Opens Pairing Screen if camera slot is unpaired
         * Opens Settings Screen if camera slot is paired
         */
        if (HAL_BTN_C_PRESSED()) {
            ESP_LOGI(TAG, "Button C pressed");
#ifndef CONFIG_BOARD_ESP32C6_SUPERMINI
            ui_handle_button_c();
#else
            ui_oled_handle_button_c();
#endif
            
            /* Wait for button release to prevent multiple triggers */
            while (HAL_BTN_C_PRESSED()) {
                vTaskDelay(pdMS_TO_TICKS(50));
            }
            vTaskDelay(pdMS_TO_TICKS(200));
        }

        /*
         * GPIO TRIGGER PROCESSING
         * Handle external GPIO triggers with randomized delays
         * This allows external hardware to trigger camera functions
         */
        ui_process_pending_gpio_actions();

        /*
         * WAKE-AND-RECORD PROCESSING
         * Process wake state machine for reliable camera wake-up and recording
         * Must be called before display update to ensure state is current
         */
        ui_process_wake_and_record();
        
        /*
         * WAKE QUEUE PROCESSING
         * Process serialized wake-up queue for "All Cameras" mode
         * Handles one camera at a time with early wake-up detection
         */
        ui_process_wake_queue();
        
        /*
         * SINGLE CAMERA WAKE TIMEOUT
         * Check for stale snapshot_pending flags in single-camera mode
         * Clears flags if camera didn't wake up within timeout period
         */
        ui_process_single_camera_wake_timeout();

        /*
         * DISPLAY UPDATE
         * Refresh display if any UI elements have changed
         * Uses dirty flag system for efficiency
         */
#ifndef CONFIG_BOARD_ESP32C6_SUPERMINI
        ui_update_display();
#else
        ui_oled_update_display();
#endif
        
        /*
         * PERIODIC MAIN SCREEN REFRESH
         * Update recording time display every second when camera is recording
         */
        static uint32_t shutter_refresh_timer = 0;
        shutter_refresh_timer += 50;
        if (shutter_refresh_timer >= 1000) {
            shutter_refresh_timer = 0;
            extern ui_state_t g_ui_state;
            extern bool camera_status_initialized;
            bool is_camera_recording(void);
            
            /* Refresh Main Screen when recording to update elapsed time */
            if (camera_status_initialized && is_camera_recording()) {
                g_ui_state.display_needs_update = true;
            }
        }

        /*
         * PERIODIC GPS STATUS CHECK
         * Update GPS display independently of camera status updates
         * This ensures GPS updates work even when all cameras are asleep
         */
        static uint32_t gps_check_timer = 0;
        gps_check_timer += 50;
        if (gps_check_timer >= 500) {
            gps_check_timer = 0;
            ui_check_gps_update();
        }

        /*
         * PERIODIC AUTO-RECONNECT CHECK
         * Attempt background reconnection every 5 seconds if camera is paired but disconnected
         */
        static uint32_t auto_reconnect_timer = 0;
        auto_reconnect_timer += 50;
        if (auto_reconnect_timer >= 5000) {
            auto_reconnect_timer = 0;
            if (g_camera_states[0].is_paired && !g_camera_states[0].is_connected) {
                extern int connect_logic_get_state(void);
                if (connect_logic_get_state() == 0 /* BLE_IDLE */) {
                    ESP_LOGI(TAG, "Periodic auto-reconnect attempt for paired camera 0...");
                    extern int ui_perform_complete_reconnection(int camera_index, bool show_messages, uint8_t verify_mode);
                    ui_perform_complete_reconnection(0, false, 0);
                }
            }
        }

        /*
         * BOOT SCAN UPDATE
         * Update boot scan state and handle timeout/connection initiation
         * Called periodically to check scan status and initiate connections
         */
        connect_logic_update_boot_scan();

        /*
         * BACKGROUND TASKS
         * Light logic runs on its own FreeRTOS timer task
         * BLE operations run on ESP-IDF BLE stack tasks
         * No manual updates needed for these systems
         */

        /* Main loop timing - 50ms cycle time
         * Provides responsive UI while preventing excessive CPU usage
         */
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

/**
 * @brief GPS data transmission task (10Hz)
 * 
 * Sends GPS position data to the camera at 10Hz (every 100ms) when connected.
 * This task runs independently and handles GPS data transmission according
 * to the DJI reference implementation. Constructs the full GPS frame with
 * all required fields including date, time, position, velocity, and accuracy.
 * 
 * @param pvParameters Task parameters (unused)
 */
static void gps_transmission_task(void *pvParameters) {
    const char *TAG_TASK = "GPS_TX";
    ESP_LOGI(TAG_TASK, "GPS transmission task started (10Hz)");
    
    static uint32_t last_log_time = 0;
    static uint32_t last_gps_send_time = 0;
    static bool last_was_connected = false;
    static bool last_had_fix = false;
    
    /* GPS push throttling: minimum interval between sends (100ms = 10Hz max) */
    const uint32_t GPS_SEND_INTERVAL_MS = 100;
    /* Maximum acceptable horizontal accuracy (meters) */
    const float MAX_HORIZONTAL_ACCURACY = 50.0f;
    /* Maximum acceptable vertical accuracy (meters) */
    const float MAX_VERTICAL_ACCURACY = 100.0f;
    
    while (1) {
        /* Wait 100ms for 10Hz transmission rate */
        vTaskDelay(pdMS_TO_TICKS(100));
        
        uint32_t current_time = xTaskGetTickCount() * portTICK_PERIOD_MS;
        
        /* Check if ANY camera is connected and awake */
        bool any_camera_ready = false;
        for (int i = 0; i < NUM_CAMERAS; i++) {
            if (g_camera_states[i].connection_state == CAM_STATE_CONNECTED && 
                !g_camera_states[i].is_sleeping) {
                any_camera_ready = true;
                break;
            }
        }
        
        if (!any_camera_ready) {
            if (last_was_connected || (current_time - last_log_time > 10000)) {
                ESP_LOGD(TAG_TASK, "Not sending GPS: No cameras connected and awake");
                last_log_time = current_time;
            }
            last_was_connected = false;
            continue;
        }
        last_was_connected = true;

        /* Get GPS data */
        gps_data_t gps_data;
        if (gps_get_data(&gps_data) != ESP_OK) {
            if (current_time - last_log_time > 10000) {
                ESP_LOGW(TAG_TASK, "Not sending GPS: No GPS data available");
                last_log_time = current_time;
            }
            continue;
        }

        /* Check GPS fix status - must have valid fix and satellites */
        if (!gps_data.has_fix || gps_data.satellite_count == 0) {
            if (last_had_fix || (current_time - last_log_time > 10000)) {
                ESP_LOGI(TAG_TASK, "Not sending GPS: No GPS fix (satellites: %d)", gps_data.satellite_count);
                last_log_time = current_time;
            }
            last_had_fix = false;
            continue;
        }
        
        /* Check GPS data age - don't send stale data */
        uint32_t gps_age_ms = gps_get_last_update_age_ms();
        if (gps_age_ms > 5000) {
            if (current_time - last_log_time > 10000) {
                ESP_LOGW(TAG_TASK, "Not sending GPS: Data too old (%lu ms)", gps_age_ms);
                last_log_time = current_time;
            }
            continue;
        }
        
        /* Check accuracy - only send if accuracy is acceptable */
        float horizontal_acc = (gps_data.hdop > 0.0f) ? (gps_data.hdop * 5.0f) : 5.0f;
        float vertical_acc = (gps_data.vdop > 0.0f) ? (gps_data.vdop * 5.0f) : 10.0f;
        
        if (horizontal_acc > MAX_HORIZONTAL_ACCURACY || vertical_acc > MAX_VERTICAL_ACCURACY) {
            if (current_time - last_log_time > 10000) {
                ESP_LOGW(TAG_TASK, "Not sending GPS: Accuracy too poor (H: %.1fm, V: %.1fm)", 
                         horizontal_acc, vertical_acc);
                last_log_time = current_time;
            }
            continue;
        }
        
        /* Throttle GPS sends - ensure minimum interval between transmissions */
        if (current_time - last_gps_send_time < GPS_SEND_INTERVAL_MS) {
            continue;  /* Skip this cycle, wait for next */
        }
        
        /* Log when we get first fix */
        if (!last_had_fix) {
            ESP_LOGI(TAG_TASK, "✓ GPS fix acquired! Starting GPS data transmission to camera");
            ESP_LOGI(TAG_TASK, "  Position: %.6f, %.6f, Alt: %.1f m, Satellites: %d",
                     gps_data.latitude, gps_data.longitude, gps_data.altitude, gps_data.satellite_count);
            last_had_fix = true;
            last_log_time = current_time;
        }

        /* Use parsed GPS UTC date & time, applying timezone +8 offset as required by DJI protocol */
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
        
        /* Apply timezone +8 offset (DJI reference uses timezone +8) */
        int original_hour = timeinfo.tm_hour;
        timeinfo.tm_hour = (timeinfo.tm_hour + 8) % 24;
        
        /* Handle day rollover if hour wrapped around */
        if (original_hour + 8 >= 24) {
            timeinfo.tm_mday++;
            /* Normalize date (handle month/year rollover) */
            time_t adjusted_time = mktime(&timeinfo);
            localtime_r(&adjusted_time, &timeinfo);
        }
        
        /* Format date as YYYYMMDD */
        int32_t year_month_day = (timeinfo.tm_year + 1900) * 10000 + 
                                 (timeinfo.tm_mon + 1) * 100 + 
                                 timeinfo.tm_mday;
        
        /* Format time as HHMMSS */
        int32_t hour_minute_second = timeinfo.tm_hour * 10000 + 
                                     timeinfo.tm_min * 100 + 
                                     timeinfo.tm_sec;

        /* Convert coordinates to degrees * 1e7 */
        int32_t gps_latitude = (int32_t)(gps_data.latitude * 1e7f);
        int32_t gps_longitude = (int32_t)(gps_data.longitude * 1e7f);
        
        /* Convert altitude to millimeters */
        int32_t height = (int32_t)(gps_data.altitude * 1000.0f);

        /* Calculate velocity components from speed and course */
        /* Convert course (degrees) to radians for calculations */
        float course_rad = gps_data.course * M_PI / 180.0f;
        float speed_cm_per_s = gps_data.speed * 100.0f;  /* Convert m/s to cm/s */
        
        float speed_to_north = speed_cm_per_s * cosf(course_rad);
        float speed_to_east = speed_cm_per_s * sinf(course_rad);
        float speed_to_wnward = 0.0f;

        /* Set accuracy fields - use GPS DOP values if available, otherwise use defaults */
        float horizontal_accuracy = (gps_data.hdop > 0.0f) ? (gps_data.hdop * 5.0f) : 5.0f;
        float vertical_accuracy = (gps_data.vdop > 0.0f) ? (gps_data.vdop * 5.0f) : 10.0f;
        float speed_accuracy = 0.5f;

        /* Create fully-filled GPS data push command frame */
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

        /* Push GPS data to all connected cameras using DJI protocol (CmdSet=0x00, CmdID=0x17) */
        int cameras_receiving_gps = 0;
        for (int cam_idx = 0; cam_idx < NUM_CAMERAS; cam_idx++) {
            /* Sleep mode detection: When power_mode == 3, GPS updates must be stopped
             * for that camera to avoid BLE write failures. GPS sending resumes automatically
             * when camera wakes (power_mode != 3).
             */
            if (g_camera_states[cam_idx].connection_state == CAM_STATE_CONNECTED && 
                !g_camera_states[cam_idx].is_sleeping) {
                
                command_logic_push_gps_data(cam_idx, &gps_frame);
                cameras_receiving_gps++;
            }
        }
        
        /* Log GPS data being sent periodically */
        static uint32_t last_tx_log = 0;
        if (current_time - last_tx_log > 5000) {
            ESP_LOGI(TAG_TASK, "Sending GPS to %d camera(s) (0x00/0x17): Lat=%.6f, Lon=%.6f, Alt=%.1fm, Sats=%d, HAcc=%.1fm, VAcc=%.1fm",
                     cameras_receiving_gps,
                     gps_data.latitude, gps_data.longitude, gps_data.altitude,
                     gps_data.satellite_count, horizontal_acc, vertical_acc);
            last_tx_log = current_time;
        }
        
        /* Update last send time for throttling */
        last_gps_send_time = current_time;
    }
}