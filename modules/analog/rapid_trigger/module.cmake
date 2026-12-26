target_include_directories(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_sources(${TARGET_NAME} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/rapid_trigger.c"
    "${DMK_ROOT}/dmk_core/features/ec_curve.c"
)
