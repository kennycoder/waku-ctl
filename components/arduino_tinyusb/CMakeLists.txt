include(FetchContent)

if(POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)
endif()

if(CMAKE_BUILD_EARLY_EXPANSION)
    idf_component_register(REQUIRES esp_rom freertos soc)
    return()
endif()

if(CONFIG_TINYUSB_ENABLED)
    FetchContent_Declare(
        tinyusb
        GIT_REPOSITORY https://github.com/espressif/tinyusb.git
        GIT_TAG master
        GIT_SHALLOW TRUE
    )
    FetchContent_GetProperties(tinyusb)
    if(NOT tinyusb_POPULATED)
        FetchContent_Populate(tinyusb)
    endif()

    set(compile_options
        "-DCFG_TUSB_MCU=OPT_MCU_ESP32S3"
        "-DCFG_TUSB_DEBUG=${CONFIG_TINYUSB_DEBUG_LEVEL}"
        "-Wno-type-limits"
        "-Wno-error=unused-but-set-variable"
        "-Wno-error=unused-variable"
    )
    if(IDF_TARGET STREQUAL "esp32s2")
        list(REMOVE_ITEM compile_options "-DCFG_TUSB_MCU=OPT_MCU_ESP32S3")
        list(PREPEND compile_options "-DCFG_TUSB_MCU=OPT_MCU_ESP32S2")
    elseif(IDF_TARGET STREQUAL "esp32p4")
        list(REMOVE_ITEM compile_options "-DCFG_TUSB_MCU=OPT_MCU_ESP32S3")
        list(PREPEND compile_options "-DCFG_TUSB_MCU=OPT_MCU_ESP32P4")
    endif()

    set(srcs
        "${tinyusb_SOURCE_DIR}/src/portable/synopsys/dwc2/dcd_dwc2.c"
        "${tinyusb_SOURCE_DIR}/src/portable/synopsys/dwc2/dwc2_common.c"
        "${tinyusb_SOURCE_DIR}/src/portable/synopsys/dwc2/hcd_dwc2.c"
        "${tinyusb_SOURCE_DIR}/src/tusb.c"
        "${tinyusb_SOURCE_DIR}/src/common/tusb_fifo.c"
        "${tinyusb_SOURCE_DIR}/src/device/usbd.c"
        "${tinyusb_SOURCE_DIR}/src/class/cdc/cdc_device.c"
        "${tinyusb_SOURCE_DIR}/src/class/hid/hid_device.c"
        "${tinyusb_SOURCE_DIR}/src/class/midi/midi_device.c"
        "${tinyusb_SOURCE_DIR}/src/class/msc/msc_device.c"
        "${tinyusb_SOURCE_DIR}/src/class/audio/audio_device.c"
        "${tinyusb_SOURCE_DIR}/src/class/video/video_device.c"
        "${tinyusb_SOURCE_DIR}/src/class/dfu/dfu_rt_device.c"
        "${tinyusb_SOURCE_DIR}/src/class/dfu/dfu_device.c"
        "${tinyusb_SOURCE_DIR}/src/class/vendor/vendor_device.c"
        "${tinyusb_SOURCE_DIR}/src/class/net/ncm_device.c"
        "${tinyusb_SOURCE_DIR}/src/class/net/ecm_rndis_device.c"
        "${tinyusb_SOURCE_DIR}/src/class/usbtmc/usbtmc_device.c"
        "${tinyusb_SOURCE_DIR}/src/host/usbh.c"
        "${tinyusb_SOURCE_DIR}/src/host/hub.c"
        "${tinyusb_SOURCE_DIR}/src/class/cdc/cdc_host.c"
        "${tinyusb_SOURCE_DIR}/src/class/hid/hid_host.c"
        "${tinyusb_SOURCE_DIR}/src/class/midi/midi_host.c"
        "${tinyusb_SOURCE_DIR}/src/class/msc/msc_host.c"
    )

    set(includes_private
        "${tinyusb_SOURCE_DIR}/hw/bsp"
        "${tinyusb_SOURCE_DIR}/src"
        "${tinyusb_SOURCE_DIR}/src/device"
        "${tinyusb_SOURCE_DIR}/src/host"
        "${tinyusb_SOURCE_DIR}/src/portable/synopsys/dwc2"
    )

    idf_component_get_property(FREERTOS_ORIG_INCLUDE_PATH freertos ORIG_INCLUDE_PATH)
    set(includes_public
        "${FREERTOS_ORIG_INCLUDE_PATH}"
        "${tinyusb_SOURCE_DIR}/src"
        "${COMPONENT_DIR}/include"
    )

    idf_component_register(
        INCLUDE_DIRS ${includes_public}
        PRIV_INCLUDE_DIRS ${includes_private}
        SRCS ${srcs}
        REQUIRES esp_rom freertos soc
    )
    target_compile_options(${COMPONENT_TARGET} PRIVATE ${compile_options})
else()
    idf_component_register()
endif()
