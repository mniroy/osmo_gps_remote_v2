#include "esp32c6_supermini_hal.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "led_strip.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

#define TAG "ESP32C6_HAL"

static spi_device_handle_t spi;
static led_strip_handle_t led_strip;

static void oled_send_cmd(uint8_t cmd) {
    spi_transaction_t t;
    memset(&t, 0, sizeof(t));
    t.length = 8;
    t.tx_buffer = &cmd;
    gpio_set_level(ESP32C6_LCD_DC_PIN, 0); // DC LOW = command
    spi_device_polling_transmit(spi, &t);
}

static void oled_send_data(const uint8_t *data, int len) {
    if (len == 0) return;
    spi_transaction_t t;
    memset(&t, 0, sizeof(t));
    t.length = len * 8;
    t.tx_buffer = data;
    gpio_set_level(ESP32C6_LCD_DC_PIN, 1); // DC HIGH = data
    spi_device_polling_transmit(spi, &t);
}

int esp32c6_supermini_power_init(void) {
    ESP_LOGI(TAG, "Power init");
    return ESP_OK;
}

int esp32c6_supermini_display_init(void) {
    ESP_LOGI(TAG, "Display init start");

    // Configure DC and RST as outputs (NOT CS — SPI driver owns CS)
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << ESP32C6_LCD_DC_PIN) | (1ULL << ESP32C6_LCD_RST_PIN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = 0,
        .pull_down_en = 0,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io_conf);
    gpio_set_level(ESP32C6_LCD_DC_PIN, 1);
    gpio_set_level(ESP32C6_LCD_RST_PIN, 1);
    ESP_LOGI(TAG, "GPIO configured");

    spi_bus_config_t buscfg = {
        .miso_io_num   = -1,
        .mosi_io_num   = ESP32C6_LCD_MOSI_PIN,
        .sclk_io_num   = ESP32C6_LCD_SCLK_PIN,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 1024
    };

    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = 1 * 1000 * 1000,   /* 1MHz — safe for SH1106 */
        .mode           = 0,
        .spics_io_num   = ESP32C6_LCD_CS_PIN, /* SPI driver manages CS */
        .queue_size     = 7
    };

    esp_err_t ret = spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "spi_bus_initialize failed: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "SPI bus initialized (ret=%d)", ret);

    ret = spi_bus_add_device(SPI2_HOST, &devcfg, &spi);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_add_device failed: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "SPI device added");

    // Hardware reset
    gpio_set_level(ESP32C6_LCD_RST_PIN, 0);
    vTaskDelay(pdMS_TO_TICKS(50));
    gpio_set_level(ESP32C6_LCD_RST_PIN, 1);
    vTaskDelay(pdMS_TO_TICKS(50));
    ESP_LOGI(TAG, "OLED hardware reset done");

    // SH1106 Init sequence
    oled_send_cmd(0xAE); // Display OFF
    oled_send_cmd(0x02); // Set low column address (offset +2 for 132x64 RAM)
    oled_send_cmd(0x10); // Set high column address
    oled_send_cmd(0x40); // Set start line address
    oled_send_cmd(0xB0); // Set Page Start Address
    oled_send_cmd(0x81); // Set contrast control register
    oled_send_cmd(0xCF);
    oled_send_cmd(0xA1); // Set segment re-map (A0 or A1)
    oled_send_cmd(0xA6); // Set normal display (A6 or A7)
    oled_send_cmd(0xA8); // Set multiplex ratio(1 to 64)
    oled_send_cmd(0x3F); // 64
    oled_send_cmd(0xAD); // Set DC-DC enable
    oled_send_cmd(0x8B); // 8B = ON
    oled_send_cmd(0x33); // Set VPP
    oled_send_cmd(0xC8); // Set COM Output Scan Direction (C0 or C8)
    oled_send_cmd(0xD3); // Set display offset
    oled_send_cmd(0x00); // No offset
    oled_send_cmd(0xD5); // Set display clock divide ratio/oscillator frequency
    oled_send_cmd(0x80); // Set divide ratio
    oled_send_cmd(0xD9); // Set pre-charge period
    oled_send_cmd(0x1F);
    oled_send_cmd(0xDA); // Set com pins hardware configuration
    oled_send_cmd(0x12);
    oled_send_cmd(0xDB); // Set vcomh
    oled_send_cmd(0x40);
    oled_send_cmd(0xAF); // Display ON
    ESP_LOGI(TAG, "OLED init sequence done");

    return ESP_OK;
}

int esp32c6_supermini_buttons_init(void) {
    gpio_config_t io_conf = {
        .intr_type = GPIO_INTR_DISABLE,
        .mode = GPIO_MODE_INPUT,
        .pin_bit_mask = (1ULL << ESP32C6_BTN_1_PIN) | (1ULL << ESP32C6_BTN_2_PIN) | (1ULL << ESP32C6_BTN_3_PIN),
        .pull_up_en = 1,
        .pull_down_en = 0,
    };
    gpio_config(&io_conf);
    return ESP_OK;
}

bool esp32c6_supermini_button_a_pressed(void) {
    return gpio_get_level((gpio_num_t)ESP32C6_BTN_1_PIN) == 0;
}

bool esp32c6_supermini_button_b_pressed(void) {
    return gpio_get_level((gpio_num_t)ESP32C6_BTN_2_PIN) == 0;
}

bool esp32c6_supermini_button_c_pressed(void) {
    return gpio_get_level((gpio_num_t)ESP32C6_BTN_3_PIN) == 0;
}

int esp32c6_supermini_init(void) {
    esp32c6_supermini_power_init();
    esp32c6_supermini_display_init();
    esp32c6_supermini_buttons_init();
    
    // Init LED
    led_strip_config_t strip_config = {
        .strip_gpio_num = ESP32C6_LED_DIN_PIN,
        .max_leds = 1,
        .led_model = LED_MODEL_WS2812,
        .flags.invert_out = false,
    };
    led_strip_rmt_config_t rmt_config = {
        .resolution_hz = 10 * 1000 * 1000, // 10MHz
        .flags.with_dma = false,
    };
    led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip);
    led_strip_clear(led_strip);

    return ESP_OK;
}

void esp32c6_supermini_display_set_brightness(uint8_t brightness) {
    oled_send_cmd(0x81);
    oled_send_cmd(brightness);
}

esp_lcd_panel_handle_t esp32c6_supermini_get_display_handle(void) {
    return NULL;
}

void esp32c6_supermini_display_clear(uint16_t color) {
    static uint8_t zero_page[128];
    memset(zero_page, color ? 0xFF : 0x00, sizeof(zero_page));
    for (int page = 0; page < 8; page++) {
        oled_send_cmd(0xB0 + page);
        oled_send_cmd(0x02); // SH1106 offset +2
        oled_send_cmd(0x10);
        oled_send_data(zero_page, 128);
    }
}

void esp32c6_supermini_backlight_on(void) {
}

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    static uint8_t ssd_buf[1024];
    memset(ssd_buf, 0, sizeof(ssd_buf));

    uint16_t *buf16 = (uint16_t *)px_map;

    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 128; x++) {
            uint16_t color = buf16[y * 128 + x];
            // Simple threshold: any non-black pixel is lit
            if (color != 0) {
                ssd_buf[(y / 8) * 128 + x] |= (1 << (y % 8));
            }
        }
    }

    for (int page = 0; page < 8; page++) {
        oled_send_cmd(0xB0 + page);
        oled_send_cmd(0x02); // SH1106 offset +2
        oled_send_cmd(0x10);
        oled_send_data(&ssd_buf[page * 128], 128);
    }

    lv_display_flush_ready(disp);
}

lv_display_t *esp32c6_supermini_lvgl_init(void) {
    const lvgl_port_cfg_t lvgl_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    esp_err_t ret = lvgl_port_init(&lvgl_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize LVGL port");
    }

    lv_display_t *disp = lv_display_create(ESP32C6_LCD_H_RES, ESP32C6_LCD_V_RES);
    static uint8_t buf1[ESP32C6_LCD_H_RES * ESP32C6_LCD_V_RES * 2]; // 16-bit color
    lv_display_set_buffers(disp, buf1, NULL, sizeof(buf1), LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(disp, flush_cb);
    return disp;
}
