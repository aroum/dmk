if(NOT (MCU STREQUAL "rp2040" OR MCU STREQUAL "rp2350"))
    message(FATAL_ERROR "The piezo module requires Raspberry Pi PWM hardware")
endif()

target_sources(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/piezo.c")
target_include_directories(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(${TARGET_NAME} PRIVATE hardware_pwm)
