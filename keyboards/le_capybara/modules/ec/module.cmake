include("${DMK_ROOT}/modules/analog/calibration/module.cmake")
include("${DMK_ROOT}/modules/analog/rapid_trigger/module.cmake")

target_sources(${TARGET_NAME} PRIVATE
    "${DMK_ROOT}/dmk_core/features/analog_snapshot.c"
    "${CMAKE_CURRENT_LIST_DIR}/capybara_matrix.c"
    "${CMAKE_CURRENT_LIST_DIR}/matrix.c"
    "${CMAKE_CURRENT_LIST_DIR}/ec_settings.c"
)
