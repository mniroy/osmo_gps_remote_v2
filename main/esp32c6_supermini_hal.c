/*
 * ESP32-C6 Super Mini Hardware Abstraction Layer
 * Display: SSD1306 / SH1106 128x64 OLED via I2C
 */

#include "esp32c6_supermini_hal.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "driver/i2c.h"
#include "driver/usb_serial_jtag.h"
#include "hal/usb_serial_jtag_ll.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "led_strip.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

#define TAG "ESP32C6_HAL"

static led_strip_handle_t led_strip;
static adc_oneshot_unit_handle_t s_adc_handle = NULL;
static adc_cali_handle_t s_adc_cali_handle = NULL;
static bool s_adc_cali_enabled = false;

/* I2C low-level ------------------------------------------------------------ */

static esp_err_t oled_i2c_write(const uint8_t *data, size_t len) {
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (ESP32C6_LCD_I2C_ADDR << 1) | I2C_MASTER_WRITE, true);
    i2c_master_write(cmd, data, len, true);
    i2c_master_stop(cmd);
    esp_err_t ret = i2c_master_cmd_begin(ESP32C6_LCD_I2C_PORT, cmd,
                                          pdMS_TO_TICKS(200));
    i2c_cmd_link_delete(cmd);
    return ret;
}

static void oled_send_cmd(uint8_t cmd_byte) {
    uint8_t buf[2] = { 0x00, cmd_byte }; /* control=0x00 → command */
    esp_err_t ret = oled_i2c_write(buf, sizeof(buf));
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "oled_send_cmd 0x%02X failed: %s", cmd_byte,
                 esp_err_to_name(ret));
    }
}

/* Send data bytes to OLED GRAM. Breaks into 32-byte chunks. */
static void oled_send_data(const uint8_t *data, size_t len) {
    uint8_t buf[33];
    buf[0] = 0x40; /* control=0x40 → GRAM data */
    size_t off = 0;
    while (off < len) {
        size_t chunk = (len - off) < 32 ? (len - off) : 32;
        memcpy(&buf[1], data + off, chunk);
        oled_i2c_write(buf, chunk + 1);
        off += chunk;
    }
}

/* Power -------------------------------------------------------------------- */
int esp32c6_supermini_power_init(void) {
    ESP_LOGI(TAG, "Power init");
    usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    esp_err_t ret = usb_serial_jtag_driver_install(&cfg);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "USB Serial JTAG driver installed");
    }
    return ESP_OK;
}

/* I2C bus scan helper ------------------------------------------------------ */
static void i2c_scan(void) {
    ESP_LOGI(TAG, "Scanning I2C bus (SDA=%d SCL=%d)...",
             ESP32C6_LCD_SDA_PIN, ESP32C6_LCD_SCL_PIN);
    int found = 0;
    for (int addr = 1; addr < 128; addr++) {
        i2c_cmd_handle_t cmd = i2c_cmd_link_create();
        i2c_master_start(cmd);
        i2c_master_write_byte(cmd, (addr << 1) | I2C_MASTER_WRITE, true);
        i2c_master_stop(cmd);
        esp_err_t ret = i2c_master_cmd_begin(ESP32C6_LCD_I2C_PORT, cmd,
                                              pdMS_TO_TICKS(10));
        i2c_cmd_link_delete(cmd);
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "  Found I2C device at 0x%02X", addr);
            found++;
        }
    }
    if (found == 0) {
        ESP_LOGW(TAG, "  No I2C devices found on SDA=%d SCL=%d!",
                 ESP32C6_LCD_SDA_PIN, ESP32C6_LCD_SCL_PIN);
        ESP_LOGW(TAG, "  Check wiring. Common OLED addresses: 0x3C, 0x3D.");
    }
}

void esp32c6_supermini_display_sleep(void) {
    oled_send_cmd(0xAE); // display off
}

/* Display init ------------------------------------------------------------- */
int esp32c6_supermini_display_init(void) {
    ESP_LOGI(TAG, "Display init (I2C SDA=%d SCL=%d addr=0x%02X)",
             ESP32C6_LCD_SDA_PIN, ESP32C6_LCD_SCL_PIN, ESP32C6_LCD_I2C_ADDR);

    /* Optional RST pulse */
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << ESP32C6_LCD_RST_PIN),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = 0,
        .pull_down_en = 0,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
    gpio_set_level(ESP32C6_LCD_RST_PIN, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(ESP32C6_LCD_RST_PIN, 1);
    vTaskDelay(pdMS_TO_TICKS(20));

    /* I2C master init */
    i2c_config_t conf = {
        .mode             = I2C_MODE_MASTER,
        .sda_io_num       = ESP32C6_LCD_SDA_PIN,
        .scl_io_num       = ESP32C6_LCD_SCL_PIN,
        .sda_pullup_en    = GPIO_PULLUP_ENABLE,
        .scl_pullup_en    = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 400000,
    };
    esp_err_t ret = i2c_param_config(ESP32C6_LCD_I2C_PORT, &conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "i2c_param_config: %s", esp_err_to_name(ret));
        return ret;
    }
    ret = i2c_driver_install(ESP32C6_LCD_I2C_PORT, I2C_MODE_MASTER, 0, 0, 0);
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "i2c_driver_install: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "I2C driver installed");

    /* Scan bus — so we know the real address */
    i2c_scan();

    /* SSD1306 init sequence (compatible with SH1106 at 0x00 col offset) */
    oled_send_cmd(0xAE); /* display off */
    oled_send_cmd(0xD5); /* clock divide / osc freq */
    oled_send_cmd(0x80);
    oled_send_cmd(0xA8); /* multiplex ratio */
    oled_send_cmd(0x3F); /* 64 rows */
    oled_send_cmd(0xD3); /* display offset */
    oled_send_cmd(0x00);
    oled_send_cmd(0x40); /* start line 0 */
    oled_send_cmd(0x8D); /* charge pump (SSD1306) */
    oled_send_cmd(0x14); /* enable */
    oled_send_cmd(0x20); /* memory addressing mode */
    oled_send_cmd(0x00); /* horizontal */
    oled_send_cmd(0xA1); /* seg remap (flip horizontal) */
    oled_send_cmd(0xC8); /* COM scan direction (flip vertical) */
    oled_send_cmd(0xDA); /* COM pins */
    oled_send_cmd(0x12);
    oled_send_cmd(0x81); /* contrast */
    oled_send_cmd(0xCF);
    oled_send_cmd(0xD9); /* pre-charge */
    oled_send_cmd(0xF1);
    oled_send_cmd(0xDB); /* VCOMH */
    oled_send_cmd(0x40);
    oled_send_cmd(0xA4); /* entire display on (resume from GRAM) */
    oled_send_cmd(0xA6); /* normal display (not inverted) */
    oled_send_cmd(0xAF); /* display ON */
    ESP_LOGI(TAG, "OLED init done (SSD1306 mode)");

    /* Clear to black ready for LVGL */
    oled_send_cmd(0x21); oled_send_cmd(0x00); oled_send_cmd(0x7F);
    oled_send_cmd(0x22); oled_send_cmd(0x00); oled_send_cmd(0x07);
    {
        uint8_t all_off[128];
        memset(all_off, 0x00, sizeof(all_off));
        for (int p = 0; p < 8; p++) oled_send_data(all_off, 128);
    }

    return ESP_OK;
}

#include "driver/uart.h"

/* Buttons ------------------------------------------------------------------ */
int esp32c6_supermini_buttons_init(void) {
    // Reset pins to pure GPIO mode to disconnect any default peripheral routing (e.g. JTAG / SPI)
    gpio_reset_pin((gpio_num_t)ESP32C6_BTN_1_PIN);
    gpio_reset_pin((gpio_num_t)ESP32C6_BTN_2_PIN);
    gpio_reset_pin((gpio_num_t)ESP32C6_BTN_3_PIN);

    gpio_config_t io_conf = {
        .intr_type    = GPIO_INTR_DISABLE,
        .mode         = GPIO_MODE_INPUT,
        .pin_bit_mask = (1ULL << ESP32C6_BTN_1_PIN) |
                        (1ULL << ESP32C6_BTN_2_PIN) |
                        (1ULL << ESP32C6_BTN_3_PIN),
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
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

/* Battery ADC -------------------------------------------------------------- */
int esp32c6_supermini_battery_init(void) {
    if (s_adc_handle != NULL) return ESP_OK;

    ESP_LOGI(TAG, "Initializing battery ADC on GPIO %d (ADC1_CH0)", ESP32C6_BATTERY_ADC_PIN);

    adc_oneshot_unit_init_cfg_t init_config = {
        .unit_id = ADC_UNIT_1,
        .clk_src = 0,
    };
    esp_err_t ret = adc_oneshot_new_unit(&init_config, &s_adc_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init ADC1 unit: %s", esp_err_to_name(ret));
        return ret;
    }

    adc_oneshot_chan_cfg_t config = {
        .bitwidth = ADC_BITWIDTH_DEFAULT,
        .atten = ADC_ATTEN_DB_12,
    };
    ret = adc_oneshot_config_channel(s_adc_handle, ADC_CHANNEL_0, &config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to config ADC1 CH0: %s", esp_err_to_name(ret));
        return ret;
    }

#if CONFIG_ADC_CALI_CLIENT_SCHEME_LINE_FITTING_SUPPORTED
    adc_cali_line_fitting_config_t cali_config = {
        .unit_id = ADC_UNIT_1,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_line_fitting(&cali_config, &s_adc_cali_handle) == ESP_OK) {
        s_adc_cali_enabled = true;
        ESP_LOGI(TAG, "ADC line fitting calibration enabled");
    }
#elif CONFIG_ADC_CALI_CLIENT_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cali_config = {
        .unit_id = ADC_UNIT_1,
        .chan = ADC_CHANNEL_0,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_config, &s_adc_cali_handle) == ESP_OK) {
        s_adc_cali_enabled = true;
        ESP_LOGI(TAG, "ADC curve fitting calibration enabled");
    }
#endif

    return ESP_OK;
}

uint16_t esp32c6_supermini_get_battery_mv(void) {
    if (s_adc_handle == NULL) {
        esp32c6_supermini_battery_init();
    }
    if (s_adc_handle == NULL) return 0;

    const int num_samples = 16;
    uint32_t sum_raw = 0;
    int valid_samples = 0;
    for (int i = 0; i < num_samples; i++) {
        int raw = 0;
        esp_err_t err = adc_oneshot_read(s_adc_handle, ADC_CHANNEL_0, &raw);
        if (err == ESP_OK) {
            sum_raw += raw;
            valid_samples++;
        }
    }
    if (valid_samples == 0) return 0;
    int avg_raw = sum_raw / valid_samples;

    int voltage_pin_mv = 0;
    if (s_adc_cali_enabled && s_adc_cali_handle) {
        adc_cali_raw_to_voltage(s_adc_cali_handle, avg_raw, &voltage_pin_mv);
    } else {
        // Fallback for 12-bit ADC with 12dB attenuation (~3300mV max)
        voltage_pin_mv = (avg_raw * 3300) / 4095;
    }

    // 100K + 100K voltage divider yields 2:1 reduction ratio (V_bat = V_pin * 2)
    uint16_t battery_mv = (uint16_t)(voltage_pin_mv * 2);

    static uint32_t last_log_tick = 0;
    uint32_t now = xTaskGetTickCount();
    if (now - last_log_tick > pdMS_TO_TICKS(3000)) {
        last_log_tick = now;
        ESP_LOGI(TAG, "Battery ADC - Raw: %d, Pin: %dmV, Bat: %dmV", avg_raw, voltage_pin_mv, battery_mv);
    }

    return battery_mv;
}

uint8_t esp32c6_supermini_get_battery_percentage(void) {
    uint16_t mv = esp32c6_supermini_get_battery_mv();
    if (mv == 0) return 0;

    // 1S LiPo voltage mapping: 4200mV (100%) to 3000mV (0%)
    if (mv >= 4200) return 100;
    if (mv <= 3000) return 0;

    // Linear mapping between 3000mV (0%) and 4200mV (100%)
    uint32_t pct = (uint32_t)(mv - 3000) * 100 / (4200 - 3000);
    return (uint8_t)pct;
}

bool esp32c6_supermini_is_charging(void) {
    bool is_sof = (usb_serial_jtag_ll_get_intraw_mask() & USB_SERIAL_JTAG_INTR_SOF) != 0;
    bool is_conn = usb_serial_jtag_is_connected();
    uint16_t mv = esp32c6_supermini_get_battery_mv();

    static uint32_t last_log = 0;
    uint32_t now = xTaskGetTickCount();
    if (now - last_log > pdMS_TO_TICKS(3000)) {
        last_log = now;
        ESP_LOGI(TAG, "Charging check - SOF: %d, DriverConn: %d, Bat: %dmV", is_sof, is_conn, mv);
    }

    if (is_sof) {
        usb_serial_jtag_ll_clr_intsts_mask(USB_SERIAL_JTAG_INTR_SOF);
        return true;
    }
    if (is_conn) {
        return true;
    }
    if (mv >= 4150) {
        return true;
    }
    return false;
}

/* Full init ---------------------------------------------------------------- */
int esp32c6_supermini_init(void) {
    esp32c6_supermini_power_init();
    esp32c6_supermini_display_init();
    esp32c6_supermini_buttons_init();
    esp32c6_supermini_battery_init();

    led_strip_config_t strip_cfg = {
        .strip_gpio_num   = ESP32C6_LED_DIN_PIN,
        .max_leds         = 1,
        .led_model        = LED_MODEL_WS2812,
        .flags.invert_out = false,
    };
    led_strip_rmt_config_t rmt_cfg = {
        .resolution_hz  = 10 * 1000 * 1000,
        .flags.with_dma = false,
    };
    led_strip_new_rmt_device(&strip_cfg, &rmt_cfg, &led_strip);
    led_strip_clear(led_strip);
    return ESP_OK;
}

/* Brightness --------------------------------------------------------------- */
void esp32c6_supermini_display_set_brightness(uint8_t brightness) {
    oled_send_cmd(0x81);
    oled_send_cmd(brightness);
}

esp_lcd_panel_handle_t esp32c6_supermini_get_display_handle(void) { return NULL; }

void esp32c6_supermini_display_clear(uint16_t color) {
    /* Set full column + page range */
    oled_send_cmd(0x21); oled_send_cmd(0); oled_send_cmd(127); /* col 0..127 */
    oled_send_cmd(0x22); oled_send_cmd(0); oled_send_cmd(7);   /* page 0..7 */
    static uint8_t page[128];
    memset(page, color ? 0xFF : 0x00, sizeof(page));
    for (int p = 0; p < 8; p++) {
        oled_send_data(page, 128);
    }
}

void esp32c6_supermini_backlight_on(void) { /* OLED self-emissive */ }

/* LVGL flush callback (SSD1306, horizontal addressing mode) --------------- */
static void flush_cb(lv_display_t *disp, const lv_area_t *area,
                     uint8_t *px_map) {
    /* LVGL color depth = 16 bit (RGB565). White=0xFFFF, Black=0x0000.
     * Convert to 1-bit page-addressed OLED frame buffer. */
    static uint8_t oled_fb[1024]; /* 128 cols * 8 pages = 1024 bytes */
    memset(oled_fb, 0, sizeof(oled_fb));

    const uint16_t *buf16 = (const uint16_t *)px_map;
    int32_t x_start = area->x1;
    int32_t y_start = area->y1;
    int32_t x_end   = area->x2;
    int32_t y_end   = area->y2;
    int32_t w        = x_end - x_start + 1;

    for (int32_t y = y_start; y <= y_end; y++) {
        for (int32_t x = x_start; x <= x_end; x++) {
            uint16_t px = buf16[(y - y_start) * w + (x - x_start)];
            if (px != 0x0000) { /* any non-black pixel = lit */
                int page = y / 8;
                int bit  = y % 8;
                oled_fb[page * 128 + x] |= (uint8_t)(1 << bit);
            }
        }
    }

    /* Send full frame (horizontal addressing) */
    oled_send_cmd(0x21); oled_send_cmd(0x00); oled_send_cmd(0x7F);
    oled_send_cmd(0x22); oled_send_cmd(0x00); oled_send_cmd(0x07);
    for (int page = 0; page < 8; page++) {
        oled_send_data(&oled_fb[page * 128], 128);
    }

    lv_display_flush_ready(disp);
}


/* LVGL init ---------------------------------------------------------------- */
lv_display_t *esp32c6_supermini_lvgl_init(void) {
    // LVGL is disabled for this board in favor of custom UI
    return NULL;
}

void esp32c6_supermini_display_flush(const uint8_t *buffer) {
    /* Send full frame (horizontal addressing) */
    oled_send_cmd(0x21); oled_send_cmd(0x00); oled_send_cmd(0x7F);
    oled_send_cmd(0x22); oled_send_cmd(0x00); oled_send_cmd(0x07);
    for (int page = 0; page < 8; page++) {
        oled_send_data(&buffer[page * 128], 128);
    }
}
