#include "ui.h"
#include <string.h>
#include <esp_random.h>
#include "esp_log.h"
#include "nvs_flash.h"
#include "nvs.h"

#define TAG "CAMERA_STORE"

camera_selection_t g_camera_selection = CAMERA_SELECT_0;
camera_state_t g_camera_states[NUM_CAMERAS];
ui_state_t g_ui_state = {0};
static uint32_t g_device_id = 0;

static uint32_t generate_random_device_id(void) {
    return esp_random();
}

static esp_err_t save_device_id_to_nvs(uint32_t device_id) {
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(NVS_DEVICE_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) return err;

    err = nvs_set_u32(nvs_handle, NVS_DEVICE_ID_KEY, device_id);
    if (err == ESP_OK) {
        nvs_commit(nvs_handle);
    }
    nvs_close(nvs_handle);
    return err;
}

static esp_err_t load_device_id_from_nvs(uint32_t* device_id) {
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(NVS_DEVICE_NAMESPACE, NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) return err;

    err = nvs_get_u32(nvs_handle, NVS_DEVICE_ID_KEY, device_id);
    nvs_close(nvs_handle);
    return err;
}

static void initialize_device_id(void) {
    uint32_t stored_device_id;
    esp_err_t err = load_device_id_from_nvs(&stored_device_id);

    if (err == ESP_OK) {
        g_device_id = stored_device_id;
        ESP_LOGI(TAG, "Loaded Device ID: 0x%08X", (unsigned int)g_device_id);
    } else {
        g_device_id = generate_random_device_id();
        save_device_id_to_nvs(g_device_id);
        ESP_LOGI(TAG, "Generated new Device ID: 0x%08X", (unsigned int)g_device_id);
    }
}

esp_err_t save_all_cameras_to_nvs(void) {
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(NVS_CAMERA_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open NVS for writing: %s", esp_err_to_name(err));
        return err;
    }

    for (int i = 0; i < NUM_CAMERAS; i++) {
        char key[16];
        snprintf(key, sizeof(key), "camera_%d", i);

        stored_camera_t stored = {
            .is_paired = g_camera_states[i].is_paired,
            .device_id = g_camera_states[i].device_id,
            .mac_addr_len = g_camera_states[i].mac_addr_len,
            .fw_version = g_camera_states[i].fw_version,
            .verify_data = g_camera_states[i].verify_data,
            .camera_reserved = g_camera_states[i].camera_reserved
        };
        strncpy(stored.camera_name, g_camera_states[i].camera_name, sizeof(stored.camera_name));
        memcpy(stored.camera_mac, g_camera_states[i].camera_mac, 6);
        memcpy(stored.mac_addr, g_camera_states[i].mac_addr, 6);

        err = nvs_set_blob(nvs_handle, key, &stored, sizeof(stored_camera_t));
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to save camera %d to NVS", i);
            nvs_close(nvs_handle);
            return err;
        }

        if (stored.is_paired) {
            ESP_LOGI(TAG, "Saved camera %d pairing: %s", i, stored.camera_name);
        }
    }

    nvs_commit(nvs_handle);
    nvs_close(nvs_handle);
    return ESP_OK;
}

esp_err_t load_all_cameras_from_nvs(void) {
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(NVS_CAMERA_NAMESPACE, NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "No NVS camera storage found");
        return err;
    }

    bool any_loaded = false;
    for (int i = 0; i < NUM_CAMERAS; i++) {
        char key[16];
        snprintf(key, sizeof(key), "camera_%d", i);

        stored_camera_t stored;
        size_t required_size = sizeof(stored_camera_t);

        err = nvs_get_blob(nvs_handle, key, &stored, &required_size);
        if (err == ESP_OK && stored.is_paired) {
            g_camera_states[i].is_paired = stored.is_paired;
            strncpy(g_camera_states[i].camera_name, stored.camera_name, sizeof(g_camera_states[i].camera_name));
            memcpy(g_camera_states[i].camera_mac, stored.camera_mac, 6);
            g_camera_states[i].device_id = stored.device_id;
            g_camera_states[i].mac_addr_len = stored.mac_addr_len;
            memcpy(g_camera_states[i].mac_addr, stored.mac_addr, 6);
            g_camera_states[i].fw_version = stored.fw_version;
            g_camera_states[i].verify_data = stored.verify_data;
            g_camera_states[i].camera_reserved = stored.camera_reserved;
            g_camera_states[i].connection_state = CAM_STATE_PAIRED_DISCONNECTED;

            extern void ble_set_target_device(int camera_index, const char* name, const uint8_t* mac);
            ble_set_target_device(i, stored.camera_name, stored.camera_mac);

            ESP_LOGI(TAG, "Loaded paired camera %d: %s (MAC: %02X:%02X:%02X:%02X:%02X:%02X)",
                     i, stored.camera_name,
                     stored.camera_mac[0], stored.camera_mac[1], stored.camera_mac[2],
                     stored.camera_mac[3], stored.camera_mac[4], stored.camera_mac[5]);
            any_loaded = true;
        } else {
            g_camera_states[i].is_paired = false;
            g_camera_states[i].connection_state = CAM_STATE_UNPAIRED;
        }
    }

    nvs_close(nvs_handle);
    return any_loaded ? ESP_OK : ESP_ERR_NVS_NOT_FOUND;
}

esp_err_t clear_all_paired_cameras_in_nvs(void) {
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(NVS_CAMERA_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err == ESP_OK) {
        nvs_erase_all(nvs_handle);
        nvs_commit(nvs_handle);
        nvs_close(nvs_handle);
    }
    for (int i = 0; i < NUM_CAMERAS; i++) {
        g_camera_states[i].is_paired = false;
        g_camera_states[i].connection_state = CAM_STATE_UNPAIRED;
        g_camera_states[i].is_connected = false;
        memset(g_camera_states[i].camera_mac, 0, 6);
        memset(g_camera_states[i].camera_name, 0, sizeof(g_camera_states[i].camera_name));
    }
    ESP_LOGI(TAG, "Cleared all camera pairings from NVS");
    return ESP_OK;
}

bool has_paired_camera(void) {
    for (int i = 0; i < NUM_CAMERAS; i++) {
        if (g_camera_states[i].is_paired) {
            return true;
        }
    }
    return false;
}

uint32_t get_global_device_id(void) {
    return g_device_id;
}

const char* ui_get_camera_model_name(uint32_t device_id) {
    switch (device_id) {
        case 0x0009: return "Osmo Pocket 3";
        case 0x000F: return "Osmo Action 3";
        case 0x0010: return "Osmo Action 4";
        case 0x0011: return "Osmo Action 5 Pro";
        default:     return "DJI Camera";
    }
}

void ui_early_init(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    memset(g_camera_states, 0, sizeof(g_camera_states));
    extern void data_init(void);
    data_init();
    initialize_device_id();
    load_all_cameras_from_nvs();
}

void ui_init(void) {
    ESP_LOGI(TAG, "Headless UI initialized");
}

void ui_show_message(const char* message, uint16_t color, int duration_ms) {
    ESP_LOGI(TAG, "[UI LOG] %s", message);
}

void ui_show_shutter_bottom_message(const char* message, uint16_t color, int duration_ms) {
    ESP_LOGI(TAG, "[UI LOG] %s", message);
}

void ui_show_not_connected_message(void) {
    ESP_LOGI(TAG, "[UI LOG] Camera not connected");
}

void ui_pairing_add_discovered_camera(const char *name, const uint8_t *mac, int8_t rssi, uint32_t device_id) {
    ESP_LOGI(TAG, "Discovered camera for auto-pairing: %s (RSSI: %d, MAC: %02X:%02X:%02X:%02X:%02X:%02X, DeviceID: 0x%04X)",
             name, rssi, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], (unsigned int)device_id);

    extern void ble_set_target_device(int camera_index, const char* name, const uint8_t* mac);
    ble_set_target_device(0, name, mac);
    g_camera_states[0].is_paired = true;
    g_camera_states[0].device_id = device_id;
    g_camera_states[0].mac_addr_len = 6;
    memcpy(g_camera_states[0].mac_addr, mac, 6);
    strncpy(g_camera_states[0].camera_name, name, sizeof(g_camera_states[0].camera_name) - 1);
    memcpy(g_camera_states[0].camera_mac, mac, 6);
}

void ui_pairing_update_discovered_camera_name(const char *name, const uint8_t *mac) {
    ESP_LOGI(TAG, "Updated camera name: %s", name);
}