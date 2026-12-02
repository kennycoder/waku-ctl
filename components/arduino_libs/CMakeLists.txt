include(FetchContent)

if(POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)
endif()

set(ARDUINO_LIBS_REQUIRES
    espressif__arduino-esp32
    esp_http_server
    driver
    esp_wifi
    app_update
    esp_timer
    mbedtls
    esp_netif
    esp_lcd
    esp_mm
    esp_adc
    esp_rom
    esp_driver_gpio
    esp_driver_gptimer
    esp_driver_i2s
    esp_driver_ledc
    esp_driver_mcpwm
    esp_driver_parlio
    esp_driver_rmt
    esp_driver_spi
    esp_driver_uart
    esp_driver_usb_serial_jtag
)

if(CMAKE_BUILD_EARLY_EXPANSION)
    idf_component_register(REQUIRES ${ARDUINO_LIBS_REQUIRES})
    return()
endif()

macro(waku_fetch_lib NAME REPO TAG)
    FetchContent_Declare(
        ${NAME}
        GIT_REPOSITORY ${REPO}
        GIT_TAG ${TAG}
        GIT_SHALLOW TRUE
    )
    FetchContent_GetProperties(${NAME})
    if(NOT ${NAME}_POPULATED)
        FetchContent_Populate(${NAME})
    endif()
endmacro()

waku_fetch_lib(arduinojson       https://github.com/bblanchon/ArduinoJson.git          v7.4.2)
waku_fetch_lib(taskscheduler     https://github.com/arkhipenko/TaskScheduler.git       v4.0.2)
waku_fetch_lib(asynctcp          https://github.com/ESP32Async/AsyncTCP.git            v3.4.1)
waku_fetch_lib(espasyncwebserver https://github.com/ESP32Async/ESPAsyncWebServer.git   v3.7.7)
waku_fetch_lib(adafruit_busio    https://github.com/adafruit/Adafruit_BusIO.git        1.16.2)
waku_fetch_lib(adafruit_gfx      https://github.com/adafruit/Adafruit-GFX-Library.git  1.12.3)
waku_fetch_lib(adafruit_ssd1306  https://github.com/adafruit/Adafruit_SSD1306.git      2.5.15)
waku_fetch_lib(adafruit_ads1x15  https://github.com/adafruit/Adafruit_ADS1X15.git      2.4.0)
waku_fetch_lib(pubsubclient      https://github.com/knolleary/pubsubclient.git         v2.8)
waku_fetch_lib(pid_v1            https://github.com/br3ttb/Arduino-PID-Library.git     v1.2.0)
waku_fetch_lib(fastled           https://github.com/FastLED/FastLED.git                3.10.10)
waku_fetch_lib(elegantota        https://github.com/ayushsharma82/ElegantOTA.git       3.1.7)

file(GLOB ASYNCTCP_SRCS       "${asynctcp_SOURCE_DIR}/src/*.cpp")
file(GLOB WEBSERVER_SRCS      "${espasyncwebserver_SOURCE_DIR}/src/*.cpp")
file(GLOB BUSIO_SRCS          "${adafruit_busio_SOURCE_DIR}/*.cpp")
file(GLOB GFX_SRCS            "${adafruit_gfx_SOURCE_DIR}/*.cpp" "${adafruit_gfx_SOURCE_DIR}/glcdfont.c")
file(GLOB SSD1306_SRCS        "${adafruit_ssd1306_SOURCE_DIR}/*.cpp")
file(GLOB ADS1X15_SRCS        "${adafruit_ads1x15_SOURCE_DIR}/*.cpp")
file(GLOB PUBSUB_SRCS         "${pubsubclient_SOURCE_DIR}/src/*.cpp")
file(GLOB PID_SRCS            "${pid_v1_SOURCE_DIR}/*.cpp")
file(GLOB_RECURSE FASTLED_SRCS "${fastled_SOURCE_DIR}/src/*.cpp")
file(GLOB ELEGANTOTA_SRCS     "${elegantota_SOURCE_DIR}/src/*.cpp")

set(ARDUINO_LIBS_SRCS
    ${ASYNCTCP_SRCS}
    ${WEBSERVER_SRCS}
    ${BUSIO_SRCS}
    ${GFX_SRCS}
    ${SSD1306_SRCS}
    ${ADS1X15_SRCS}
    ${PUBSUB_SRCS}
    ${PID_SRCS}
    ${FASTLED_SRCS}
    ${ELEGANTOTA_SRCS}
)

set(ARDUINO_LIBS_INCLUDES
    "${arduinojson_SOURCE_DIR}/src"
    "${taskscheduler_SOURCE_DIR}/src"
    "${asynctcp_SOURCE_DIR}/src"
    "${espasyncwebserver_SOURCE_DIR}/src"
    "${adafruit_busio_SOURCE_DIR}"
    "${adafruit_gfx_SOURCE_DIR}"
    "${adafruit_ssd1306_SOURCE_DIR}"
    "${adafruit_ads1x15_SOURCE_DIR}"
    "${pubsubclient_SOURCE_DIR}/src"
    "${pid_v1_SOURCE_DIR}"
    "${fastled_SOURCE_DIR}/src"
    "${elegantota_SOURCE_DIR}/src"
)

idf_component_register(
    SRCS ${ARDUINO_LIBS_SRCS}
    INCLUDE_DIRS ${ARDUINO_LIBS_INCLUDES}
    REQUIRES ${ARDUINO_LIBS_REQUIRES}
)

target_compile_definitions(${COMPONENT_LIB} PUBLIC
    ELEGANTOTA_USE_ASYNC_WEBSERVER=1
    FASTLED_ESP32_I2S_SUPPORTED=0
)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wno-volatile
    -fpermissive
    -Wno-missing-field-initializers
    -Wno-error=deprecated-declarations
    -Wno-error=unused-variable
    -Wno-error=sign-compare
)
