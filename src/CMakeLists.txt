idf_component_register(
    SRCS
        "main.cpp"
        "globals.cpp"
        "led_manager.cpp"
        "mqtt_manager.cpp"
        "peripherals_manager.cpp"
        "wifi_manager.cpp"
    INCLUDE_DIRS "."
    REQUIRES
        espressif__arduino-esp32
        arduino_tinyusb
        joltwallet__littlefs
        arduino_libs
)

target_compile_definitions(${COMPONENT_LIB} PUBLIC
    ELEGANTOTA_USE_ASYNC_WEBSERVER=1
    FASTLED_ESP32_I2S_SUPPORTED=0
)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wno-volatile
    -fpermissive
    -Wno-missing-field-initializers
)

littlefs_create_partition_image(littlefs ../data FLASH_IN_PROJECT)
