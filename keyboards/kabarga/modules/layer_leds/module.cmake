target_sources(${TARGET_NAME} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/layer_leds.c"
)
target_include_directories(${TARGET_NAME} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}"
)

if(MCU STREQUAL "nrf52840")
    # D10 and D16 are the NFC pins on nRF52840.
    target_compile_definitions(${TARGET_NAME} PRIVATE CONFIG_NFCT_PINS_AS_GPIOS)
endif()
