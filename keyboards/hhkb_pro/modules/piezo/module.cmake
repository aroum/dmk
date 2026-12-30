if(HHKB_BUILD_MIDI)
    include("${DMK_ROOT}/modules/common/piezo/module.cmake")
    # JIS Classic has less free SRAM under the same interrupt stack reserve.
    if("HHKB_JIS" IN_LIST HHKB_MODELS OR "HHKB_JIS=1" IN_LIST HHKB_MODELS)
        target_compile_definitions(${TARGET_NAME} PRIVATE PIEZO_VOICE_CAPACITY=16)
    endif()
    target_compile_definitions(${TARGET_NAME} PRIVATE DMK_KEYMAP_LOOKUP_OVERRIDE PIEZO_PITCH_BEND)
    target_sources(${TARGET_NAME} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/midi_keymap.c"
        "${CMAKE_CURRENT_LIST_DIR}/piezo_pwm_hhkb.c"
    )
endif()
