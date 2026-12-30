target_sources(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/piezo.c")
target_include_directories(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}")

if(MCU STREQUAL "rp2040" OR MCU STREQUAL "rp2350")
    target_sources(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/piezo_pwm_rp.c")
    target_link_libraries(${TARGET_NAME} PRIVATE hardware_pwm)
endif()
