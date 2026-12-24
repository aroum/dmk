target_sources(${TARGET_NAME} PRIVATE
    "${DMK_ROOT}/dmk_core/features/analog_snapshot.c"
    "${DMK_ROOT}/dmk_core/features/ec_curve.c"
    "${CMAKE_CURRENT_LIST_DIR}/classic_matrix.c"
    "${CMAKE_CURRENT_LIST_DIR}/deep_repeat.c"
    "${CMAKE_CURRENT_LIST_DIR}/ec_settings.c"
    "${CMAKE_CURRENT_LIST_DIR}/matrix.c"
    "${CMAKE_CURRENT_LIST_DIR}/rapid_trigger.c"
    "${CMAKE_CURRENT_LIST_DIR}/sof_lock.c"
)
# Optimize cold configuration/storage together without changing scan/ISR codegen.
set_property(SOURCE
    "${DMK_ROOT}/dmk_core/features/vial.c"
    "${DMK_ROOT}/dmk_core/drivers/usb_descriptors.c"
    "${CMAKE_CURRENT_LIST_DIR}/deep_repeat.c"
    "${CMAKE_CURRENT_LIST_DIR}/ec_settings.c"
    "${CMAKE_CURRENT_LIST_DIR}/../via_settings/hhkb_keymap_storage.c"
    "${CMAKE_CURRENT_LIST_DIR}/../via_settings/hhkb_via_controls.c"
    APPEND PROPERTY COMPILE_OPTIONS -flto)
# Keep VIA dispatch and resumable storage within the Hybrid flash budget.
# Acquisition retains its explicit O2 setting and is compiled separately.
set_property(SOURCE "${DMK_ROOT}/dmk_core/features/vial.c"
    "${CMAKE_CURRENT_LIST_DIR}/deep_repeat.c"
    "${CMAKE_CURRENT_LIST_DIR}/../via_settings/hhkb_keymap_storage.c"
    APPEND PROPERTY COMPILE_OPTIONS -Oz)
if(HHKB_BUILD_HYBRID)
    # Hybrid nearly fills its 64 KiB bank. Keep scan and radio timing code on
    # the original optimization settings while sizing the rest of the image.
    # GCC 15.2 crashes during identical code folding with this LTO set.
    target_compile_options(${TARGET_NAME} PRIVATE -Oz -flto -fno-ipa-icf)
    set_property(SOURCE
        "${CMAKE_CURRENT_LIST_DIR}/classic_matrix.c"
        "${CMAKE_CURRENT_LIST_DIR}/matrix.c"
        "${CMAKE_CURRENT_LIST_DIR}/rapid_trigger.c"
        "${CMAKE_CURRENT_LIST_DIR}/sof_lock.c"
        "${CMAKE_CURRENT_LIST_DIR}/../hybrid/hybrid.c"
        "${CMAKE_CURRENT_LIST_DIR}/../hybrid/hybrid_stop.c"
        APPEND PROPERTY COMPILE_OPTIONS -Os -fno-lto)
endif()
# Keep the optional resolver and report handling within the 64 KiB bank.
if(NOT HHKB_BUILD_HYBRID AND NOT "HHKB_KEY_OVERRIDES=0" IN_LIST HHKB_BUILD_DEFINES)
    set_property(SOURCE "${DMK_ROOT}/dmk_core/core/keyboard.c"
        "${DMK_ROOT}/dmk_core/drivers/usb.c"
        APPEND PROPERTY COMPILE_OPTIONS -flto)
endif()
target_link_options(${TARGET_NAME} PRIVATE -flto)

target_compile_definitions(${TARGET_NAME} PRIVATE HHKB_USB_REPORT_DIAGNOSTICS=1 HHKB_DEEP_REPEAT=1)
