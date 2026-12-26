if(HHKB_BUILD_KEY_OVERRIDES)
    target_compile_definitions(${TARGET_NAME} PRIVATE DMK_GESC_BEFORE_PRESS_HEADER="hhkb_key_overrides.h" DMK_GESC_BEFORE_PRESS=hhkb_cancel_overrides)
    target_sources(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/hhkb_key_overrides.c")
endif()
