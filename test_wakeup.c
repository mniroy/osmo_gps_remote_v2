#include <stdio.h>
#include "esp_sleep.h"
void app_main() {
    uint64_t mask = (1ULL << 20);
    esp_err_t err = esp_deep_sleep_enable_gpio_wakeup(mask, ESP_GPIO_WAKEUP_GPIO_LOW);
    printf("err: %d\n", err);
}
