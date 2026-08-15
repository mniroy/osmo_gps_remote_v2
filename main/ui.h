#ifndef UI_H
#define UI_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#define NUM_CAMERAS 3

// Camera selection enum
typedef enum {
    CAMERA_SELECT_0 = 0,
    CAMERA_SELECT_1,
    CAMERA_SELECT_2,
    CAMERA_SELECT_ALL
} camera_selection_t;

extern camera_selection_t g_camera_selection;

// Camera connection state
typedef enum {
    CAM_STATE_UNPAIRED = 0,
    CAM_STATE_PAIRED_DISCONNECTED,
    CAM_STATE_CONNECTING,
    CAM_STATE_CONNECTED
} camera_connection_state_t;

typedef struct camera_state_s {
    // Pairing information
    bool is_paired;
    char camera_name[64];
    uint8_t camera_mac[6];
    uint32_t device_id;
    uint8_t mac_addr_len;
    int8_t mac_addr[6];
    uint32_t fw_version;
    uint16_t verify_data;
    uint8_t camera_reserved;

    // Connection and status
    camera_connection_state_t connection_state;
    bool is_connected;
    bool is_initialized;
    uint32_t last_status_timestamp;
    char model_name[64];

    // Camera status fields
    uint8_t camera_mode;
    uint8_t camera_status;
    uint8_t video_resolution;
    uint8_t fps_idx;
    uint8_t eis_mode;
    uint8_t user_mode;
    uint8_t camera_mode_next_flag;
    bool is_recording;
    uint16_t record_time;
    uint16_t timelapse_interval;
    uint32_t remain_capacity;
    uint32_t remain_time;
    uint8_t camera_bat_percentage;
    uint8_t battery_percentage;
    int power_mode;
    bool is_sleeping;
    uint32_t last_sleep_state_change_ms;
    bool pending_start_recording;
    bool snapshot_pending;
    uint32_t last_snapshot_request_ms;
    uint8_t wake_retry_count;

    bool camera_supports_new_status_push;
    char mode_name[21];
    char mode_param[21];
    char last_mode_name[21];
    char last_mode_param[21];
} camera_state_t;

extern camera_state_t g_camera_states[NUM_CAMERAS];

// NVS keys
#define NVS_CAMERA_NAMESPACE "dji_cameras"
#define NVS_CAMERA_KEY "camera_info"
#define NVS_DEVICE_NAMESPACE "dji_device"
#define NVS_DEVICE_ID_KEY "device_id"

typedef struct {
    bool is_paired;
    char camera_name[64];
    uint8_t camera_mac[6];
    uint32_t device_id;
    uint8_t mac_addr_len;
    int8_t mac_addr[6];
    uint32_t fw_version;
    uint16_t verify_data;
    uint8_t camera_reserved;
} stored_camera_t;

typedef struct {
    uint8_t current_screen;
    bool display_needs_update;
} ui_state_t;

extern ui_state_t g_ui_state;

// Function declarations
void ui_early_init(void);
void ui_init(void);
esp_err_t save_all_cameras_to_nvs(void);
esp_err_t load_all_cameras_from_nvs(void);
esp_err_t clear_all_paired_cameras_in_nvs(void);
const char* ui_get_camera_model_name(uint32_t device_id);
bool has_paired_camera(void);
uint32_t get_global_device_id(void);

// Pairing scan callbacks
void ui_pairing_add_discovered_camera(const char *name, const uint8_t *mac, int8_t rssi, uint32_t device_id);
void ui_pairing_update_discovered_camera_name(const char *name, const uint8_t *mac);

// Stubbed functions for compatibility with command_logic / connect_logic
void ui_show_message(const char* message, uint16_t color, int duration_ms);
void ui_show_shutter_bottom_message(const char* message, uint16_t color, int duration_ms);
void ui_show_not_connected_message(void);

#endif // UI_H