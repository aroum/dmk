# Platform-specific configuration for Raspberry Pi (RP2040/RP2350)

# Set Pico SDK path if not defined
if(NOT DEFINED PICO_SDK_PATH)
    set(PICO_SDK_PATH "${CMAKE_CURRENT_LIST_DIR}/pico-sdk" CACHE PATH "Path to the Raspberry Pi Pico SDK")
endif()
set(PICOTOOL_FORCE_FETCH_FROM_GIT ON CACHE BOOL "Build matching picotool from source")

# Check if SDK path exists
if(NOT EXISTS "${PICO_SDK_PATH}")
    message(FATAL_ERROR "Pico SDK not found at ${PICO_SDK_PATH}. Please make sure it is cloned there.")
endif()

if(MCU STREQUAL "rp2350")
    set(PICO_PLATFORM "rp2350" CACHE STRING "Platform for Pico SDK" FORCE)
endif()

# Include Pico SDK init file
include("${PICO_SDK_PATH}/pico_sdk_init.cmake")

# Select FreeRTOS port based on MCU
if(MCU STREQUAL "rp2040")
    set(FREERTOS_PORT_DIR "${DMK_ROOT}/lib/freertos/portable/GCC/ARM_CM0")
    set(FREERTOS_PORT_SRC "${FREERTOS_PORT_DIR}/port.c")
elseif(MCU STREQUAL "rp2350")
    set(FREERTOS_PORT_DIR "${DMK_ROOT}/lib/freertos/portable/ThirdParty/Community-Supported-Ports/GCC/RP2350_ARM_NTZ/non_secure")
    set(FREERTOS_PORT_SRC
        "${FREERTOS_PORT_DIR}/port.c"
        "${FREERTOS_PORT_DIR}/portasm.c"
    )
endif()

# Platform includes
set(PLATFORM_INC
    "${PLATFORM_DIR}"
    "${PLATFORM_DIR}/include"
    "${DMK_ROOT}/lib/freertos/include"
    "${FREERTOS_PORT_DIR}"
)

# Platform sources
set(PLATFORM_SRC
    ${FREERTOS_COMMON_SRC}
    ${FREERTOS_PORT_SRC}
    "${DMK_ROOT}/dmk_core/drivers/app_usb_tinyusb.c"
    "${DMK_ROOT}/dmk_core/drivers/usb_descriptors.c"
    "${PLATFORM_DIR}/vial_storage.c"
    "${PLATFORM_DIR}/platform_hooks.c"
)
set(DMK_PLATFORM_DRIVER_DIR "${PLATFORM_DIR}/drivers")

# Platform libraries
set(PLATFORM_LIBS
    pico_stdlib
    hardware_exception
    hardware_clocks
    pico_multicore
    tinyusb_device
    tinyusb_board
    hardware_pio
    hardware_flash
    hardware_watchdog
    hardware_uart
)

# Modules can select two 8 KiB VIA journal banks and reserve additional sectors at the end of flash.
# Bank numbers are the start offsets counted backwards from the end, in 4 KiB sectors.
function(dmk_rp_configure_vial_storage target bank0 bank1 reserved_sectors)
    get_property(configured TARGET ${target} PROPERTY DMK_FLASH_RESERVED_SECTORS SET)
    if(configured)
        message(FATAL_ERROR "Multiple modules configured VIA/Vial storage for ${target}")
    endif()
    math(EXPR next_bank "${bank0} + 2")
    if(bank0 LESS 4 OR bank1 LESS next_bank OR reserved_sectors LESS bank1)
        message(FATAL_ERROR "Invalid VIA/Vial journal sector placement for ${target}")
    endif()
    set_property(TARGET ${target} PROPERTY DMK_FLASH_RESERVED_SECTORS "${reserved_sectors}")
    target_compile_definitions(${target} PRIVATE
        DMK_FLASH_SECTOR_VIAL_BANK0=${bank0}
        DMK_FLASH_SECTOR_VIAL_BANK1=${bank1}
        DMK_FLASH_RESERVED_SECTORS=${reserved_sectors}
        DMK_VIAL_SKIP_LEGACY_STORAGE
    )
endfunction()

# Platform-specific post-build command
function(platform_post_build TARGET_NAME)
    get_property(storage_sectors TARGET ${TARGET_NAME} PROPERTY DMK_FLASH_RESERVED_SECTORS)
    if(storage_sectors)
        # Keep journal offsets and the linker's flash size in sync.
        math(EXPR flash_bytes "${PICO_FLASH_SIZE_BYTES}")
        math(EXPR reserved_bytes "${storage_sectors} * 4096")
        if(reserved_bytes GREATER_EQUAL flash_bytes)
            message(FATAL_ERROR "Persistent storage exceeds available flash for ${TARGET_NAME}")
        endif()
        pico_override_flash_size(${TARGET_NAME} "${flash_bytes}")
    else()
        file(STRINGS "${DMK_ROOT}/dmk_core/include/flash_storage.h" storage_sectors_line
            REGEX "^#define DMK_FLASH_RESERVED_SECTORS [0-9]+u?$")
        string(REGEX MATCH "[0-9]+" storage_sectors "${storage_sectors_line}")
    endif()
    # Fail the build rather than let settings writes erase application code.
    set(storage_assert "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}_storage.ld")
    file(WRITE "${storage_assert}"
        "ASSERT(__flash_binary_end <= 0x10000000 + ${PICO_FLASH_SIZE_BYTES} - ${storage_sectors} * 4096, \"Firmware overlaps DMK persistent storage\");\n")
    target_link_options(${TARGET_NAME} PRIVATE "LINKER:-T,${storage_assert}")
    pico_add_extra_outputs(${TARGET_NAME})
    if(RGB_ENABLED)
        target_sources(${TARGET_NAME} PRIVATE "${PLATFORM_DIR}/pio/ws2812.c")
        pico_generate_pio_header(${TARGET_NAME} "${PLATFORM_DIR}/pio/WS2812.pio")
    endif()
    if(SPLIT_ENABLED)
        target_sources(${TARGET_NAME} PRIVATE "${PLATFORM_DIR}/split.c")
        pico_generate_pio_header(${TARGET_NAME} "${PLATFORM_DIR}/pio/split.pio")
    endif()
    if(ADC_ENABLED)
        target_link_libraries(${TARGET_NAME} PRIVATE hardware_adc)
    endif()
    if(I2C_ENABLED)
        target_sources(${TARGET_NAME} PRIVATE "${PLATFORM_DIR}/i2c_backend.c")
        target_link_libraries(${TARGET_NAME} PRIVATE hardware_i2c)
    endif()
    if(SPI_ENABLED)
        target_sources(${TARGET_NAME} PRIVATE "${PLATFORM_DIR}/spi_backend.c")
        target_link_libraries(${TARGET_NAME} PRIVATE hardware_spi)
    endif()
endfunction()
