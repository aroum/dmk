if(HHKB_BUILD_KEY_OVERRIDES)
    target_sources(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/hhkb_key_overrides.c")
endif()
