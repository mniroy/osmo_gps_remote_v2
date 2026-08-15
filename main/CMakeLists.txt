set(SRCS "app_main.c"
         "ui.c"
         "esp32c3_supermini_hal.c"
         "../utils/crc/custom_crc16.c"
         "../utils/crc/custom_crc32.c"
         "../protocol/dji_protocol_parser.c"
         "../protocol/dji_protocol_data_processor.c"
         "../protocol/dji_protocol_data_descriptors.c"
         "../protocol/dji_protocol_data_structures.c"
         "../ble/ble.c"
         "../data/data.c"
         "../logic/connect_logic.c"
         "../logic/command_logic.c"
         "../logic/status_logic.c"
         "../logic/enums_logic.c"
         "../logic/light_logic.c"
         "../gps/gps_reader.c"
         "../log_config.c")

idf_component_register(SRCS ${SRCS}
                    REQUIRES esp_driver_uart
                    PRIV_REQUIRES bt nvs_flash esp_driver_gpio
                    INCLUDE_DIRS "." "../utils/crc" "../protocol" "../ble" "../data" "../logic" "../gps" "../")

target_compile_definitions(${COMPONENT_LIB} PUBLIC BOARD_ESP32C3_SUPERMINI)
