include("${DMK_ROOT}/modules/common/grave_escape/module.cmake")
target_sources(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/hhkb_grave_escape.c")
target_compile_definitions(${TARGET_NAME} PRIVATE
    DMK_GESC_SETTINGS_HEADER="ec_settings.h"
    DMK_GESC_IGNORE=hhkb_gesc_ignore
    DMK_GESC_OVERRIDES=hhkb_gesc_overrides)
