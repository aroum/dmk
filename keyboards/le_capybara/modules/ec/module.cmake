set(HHKB_EC_DIR "${DMK_ROOT}/keyboards/hhkb_pro/modules/ec")
target_include_directories(${TARGET_NAME} PRIVATE "${HHKB_EC_DIR}")

target_sources(${TARGET_NAME} PRIVATE
    "${DMK_ROOT}/dmk_core/features/analog_snapshot.c"
    "${DMK_ROOT}/dmk_core/features/ec_curve.c"
    "${CMAKE_CURRENT_LIST_DIR}/capybara_matrix.c"
    "${CMAKE_CURRENT_LIST_DIR}/matrix.c"
    "${HHKB_EC_DIR}/rapid_trigger.c"
    "${CMAKE_CURRENT_LIST_DIR}/ec_settings.c"
)
