if(HHKB_BUILD_KEY_OVERRIDES)
    target_compile_definitions(${TARGET_NAME} PRIVATE DMK_GESC_BEFORE_PRESS_HEADER="hhkb_key_overrides.h" DMK_GESC_BEFORE_PRESS=hhkb_cancel_overrides)
    include("${DMK_ROOT}/modules/common/key_overrides/module.cmake")
endif()
