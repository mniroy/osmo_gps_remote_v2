#include "ui_oled.h"
#include "esp32c6_supermini_hal.h"
#include "oled_font.h"
#include "esp_log.h"
#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "logic/command_logic.h"
#include "logic/connect_logic.h"
#include "gps_reader.h"
#include "ui.h" 

#define TAG "UI_OLED"

static uint8_t s_oled_fb[1024];

static void oled_clear_buffer(void) {
    memset(s_oled_fb, 0, sizeof(s_oled_fb));
}

static void oled_draw_pixel(int x, int y, bool on) {
    if (x < 0 || x >= 128 || y < 0 || y >= 64) return;
    int page = y / 8;
    int bit = y % 8;
    if (on) {
        s_oled_fb[page * 128 + x] |= (1 << bit);
    } else {
        s_oled_fb[page * 128 + x] &= ~(1 << bit);
    }
}

static void oled_draw_char(int x, int y, char c) {
    if (c < 32 || c > 127) c = '?';
    int idx = (c - 32) * 5;
    for (int col = 0; col < 5; col++) {
        uint8_t line = font5x7[idx + col];
        for (int row = 0; row < 7; row++) {
            if (line & (1 << row)) {
                oled_draw_pixel(x + col, y + row, true);
            }
        }
    }
}

static void oled_draw_string(int x, int y, const char *str) {
    int cur_x = x;
    while (*str) {
        oled_draw_char(cur_x, y, *str);
        cur_x += 6; 
        str++;
    }
}

static void oled_draw_string_scaled(int x, int y, const char *str, int scale) {
    int cur_x = x;
    while (*str) {
        char c = *str;
        if (c < 32 || c > 127) c = '?';
        int idx = (c - 32) * 5;
        for (int col = 0; col < 5; col++) {
            uint8_t line = font5x7[idx + col];
            for (int row = 0; row < 7; row++) {
                if (line & (1 << row)) {
                    for(int sx = 0; sx < scale; sx++) {
                        for(int sy = 0; sy < scale; sy++) {
                            oled_draw_pixel(cur_x + col*scale + sx, y + row*scale + sy, true);
                        }
                    }
                }
            }
        }
        cur_x += (6 * scale);
        str++;
    }
}

void ui_oled_init(void) {
    ESP_LOGI(TAG, "Initializing custom OLED UI");
    oled_clear_buffer();
    oled_draw_string(0, 0, "Booting...");
    esp32c6_supermini_display_flush(s_oled_fb);
}

int g_oled_info_page = 0;

static void oled_draw_battery(int x, int y) {
    uint8_t pct = esp32c6_supermini_get_battery_percentage();
    uint16_t mv = esp32c6_supermini_get_battery_mv();
    bool charging = esp32c6_supermini_is_charging();
    
    // Battery icon body (width 10, height 7)
    for (int i = 0; i < 10; i++) {
        oled_draw_pixel(x + i, y, true);
        oled_draw_pixel(x + i, y + 6, true);
    }
    for (int j = 0; j <= 6; j++) {
        oled_draw_pixel(x, y + j, true);
        oled_draw_pixel(x + 9, y + j, true);
    }
    // Terminal nub
    oled_draw_pixel(x + 10, y + 2, true);
    oled_draw_pixel(x + 10, y + 3, true);
    oled_draw_pixel(x + 10, y + 4, true);

    // Inner fill logic (animating bars 0..7 when charging)
    int fill_width = 0;
    if (charging) {
        fill_width = (xTaskGetTickCount() / pdMS_TO_TICKS(200)) % 8;
    } else {
        fill_width = (pct * 7) / 100;
        if (fill_width > 7) fill_width = 7;
    }

    for (int i = 0; i < fill_width; i++) {
        for (int j = 1; j <= 5; j++) {
            oled_draw_pixel(x + 1 + i, y + j, true);
        }
    }

    // Text label next to icon (clean voltage/percentage without text suffix)
    char bat_str[16];
    if (g_oled_info_page == 1) {
        snprintf(bat_str, sizeof(bat_str), "%u.%uV", (unsigned)(mv / 1000), (unsigned)((mv % 1000) / 100));
    } else {
        snprintf(bat_str, sizeof(bat_str), "%u%%", pct);
    }
    oled_draw_string(x + 13, y, bat_str);
}

void ui_oled_update_display(void) {
    oled_clear_buffer();

    int paired = 0;
    int connected = 0;
    bool recording = false;
    uint16_t rec_time = 0;
    for(int i=0; i<NUM_CAMERAS; i++) {
        if(command_logic_slot_is_paired(i)) paired++;
        if(command_logic_slot_is_connected(i)) {
            connected++;
            if (g_camera_states[i].is_recording) {
                recording = true;
                rec_time = g_camera_states[i].record_time;
            }
        }
    }

    // Right Edge Labels (Aligned with physical buttons)
    if (recording) {
        oled_draw_string(100, 0, "STOP");
    } else {
        oled_draw_string(105, 0, "REC");
    }
    
    if (connected > 0) {
        oled_draw_string(100, 28, "INFO");
    } else {
        oled_draw_string(100, 28, "PAIR");
    }
    
    oled_draw_string(110, 56, "QS");

    // Top Status (y:0)
    char status_buf[32];
    if (g_oled_info_page == 1 && connected > 0) {
        // SD Card Remaining Time (mins)
        uint32_t rt = g_camera_states[0].remain_time;
        if (rt == 0xFFFFFFFF || rt == 0) {
            snprintf(status_buf, sizeof(status_buf), "SD: --");
        } else {
            snprintf(status_buf, sizeof(status_buf), "SD:%lum", (unsigned long)(rt / 60));
        }
    } else {
        gps_data_t gps_info;
        if (gps_get_data(&gps_info) == ESP_OK && gps_info.has_fix) {
            snprintf(status_buf, sizeof(status_buf), "GPS:%d", gps_info.satellite_count);
        } else {
            snprintf(status_buf, sizeof(status_buf), "GPS:NO");
        }
    }
    oled_draw_string(0, 0, status_buf);

    // Battery level indicator (positioned at x=38 to leave room for CHG label)
    oled_draw_battery(38, 0);

    extern bool g_pairing_scan_active;

    // Large Center Text
    if (g_pairing_scan_active) {
         oled_draw_string_scaled(0, 24, "PAIRING", 2);
    } else if (connect_logic_is_boot_scan_active()) {
         oled_draw_string_scaled(0, 24, "SCAN", 3);
    } else if (recording) {
         char rec_buf[16];
         snprintf(rec_buf, sizeof(rec_buf), "%02d:%02d", rec_time / 60, rec_time % 60);
         oled_draw_string_scaled(0, 24, rec_buf, 3);
    } else if (connected > 0) {
         char mode_buf[16];
         if (g_camera_states[0].camera_supports_new_status_push && g_camera_states[0].mode_name[0] != '\0') {
             strncpy(mode_buf, g_camera_states[0].mode_name, 10);
             mode_buf[10] = '\0';
         } else {
             switch(g_camera_states[0].camera_mode) {
                 case 0: strncpy(mode_buf, "SLOW MO", 10); break;
                 case 1: strncpy(mode_buf, "VIDEO", 10); break;
                 case 2: strncpy(mode_buf, "TIMELAPSE", 10); break;
                 case 5: strncpy(mode_buf, "PHOTO", 10); break;
                 case 10: strncpy(mode_buf, "HYPERLAPSE", 10); break;
                 default: snprintf(mode_buf, 11, "MODE %d", g_camera_states[0].camera_mode);
             }
             mode_buf[10] = '\0'; // Ensure null termination
         }
         
         // Capitalize
         for(int i=0; mode_buf[i]; i++) {
             if(mode_buf[i] >= 'a' && mode_buf[i] <= 'z') mode_buf[i] -= 32;
         }
         
         oled_draw_string_scaled(0, 28, mode_buf, 2);
    } else {
         oled_draw_string_scaled(0, 28, "NO CAM", 2);
    }

    esp32c6_supermini_display_flush(s_oled_fb);
}

void ui_oled_handle_button_a(void) {
    ESP_LOGI(TAG, "OLED BTN A: Shutter");
    for (int i = 0; i < NUM_CAMERAS; i++) {
        if (g_camera_states[i].is_connected) {
            command_logic_send_key_report_for_slot(i, 0x01, 0x01, 0x00);
        }
    }
}

int g_btn_b_press_count = 0;
static uint32_t last_b_press_ticks = 0;

void ui_oled_handle_button_b(void) {
    // 500ms debounce
    if (xTaskGetTickCount() - last_b_press_ticks < pdMS_TO_TICKS(500)) {
        return;
    }
    last_b_press_ticks = xTaskGetTickCount();

    if (command_logic_slot_is_connected(0)) {
        g_oled_info_page = (g_oled_info_page + 1) % 2;
        ESP_LOGI(TAG, "OLED BTN B: Cycled info page to %d", g_oled_info_page);
        return;
    }

    if (g_camera_states[0].is_paired) {
        ESP_LOGI(TAG, "OLED BTN B: Camera 0 is paired but disconnected. Initiating reconnection...");
        extern int ui_perform_complete_reconnection(int camera_index, bool show_messages, uint8_t verify_mode);
        ui_perform_complete_reconnection(0, false, 0);
    } else {
        ESP_LOGI(TAG, "OLED BTN B: Camera 0 not paired. Starting Auto-Pairing...");
        ui_start_auto_pairing(0);
    }
}

void ui_oled_handle_button_c(void) {
    ESP_LOGI(TAG, "OLED BTN C: QS");
    for (int i = 0; i < NUM_CAMERAS; i++) {
        if (g_camera_states[i].is_connected) {
            command_logic_send_key_report_for_slot(i, 0x02, 0x01, 0x00);
        }
    }
}
