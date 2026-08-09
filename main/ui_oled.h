#ifndef UI_OLED_H
#define UI_OLED_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

// Initialize the OLED UI
void ui_oled_init(void);

// Update the display if needed
void ui_oled_update_display(void);

// Button Handlers
void ui_oled_handle_button_a(void);
void ui_oled_handle_button_b(void);
void ui_oled_handle_button_c(void);

#endif // UI_OLED_H
