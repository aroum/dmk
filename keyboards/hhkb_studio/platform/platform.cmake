set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

find_program(CMAKE_C_COMPILER arm-none-eabi-gcc REQUIRED)
find_program(CMAKE_CXX_COMPILER arm-none-eabi-g++ REQUIRED)
set(CMAKE_ASM_COMPILER "${CMAKE_C_COMPILER}")
find_program(STUDIO_OBJCOPY arm-none-eabi-objcopy REQUIRED)
find_program(STUDIO_PYTHON python3 REQUIRED)

include(FetchContent)
FetchContent_Declare(studio_cmsis_l4
    GIT_REPOSITORY https://github.com/STMicroelectronics/cmsis-device-l4.git
    GIT_TAG dc04e41afbd7c204cd09f2fa5dd29658efbaff6c
    SOURCE_SUBDIR Include)
FetchContent_MakeAvailable(studio_cmsis_l4)

set(RTOS_PORT "${DMK_ROOT}/lib/freertos/portable/GCC/ARM_CM4F")
set(TINYUSB_DIR "${DMK_ROOT}/platforms/raspberrypi/pico-sdk/lib/tinyusb")
if(NOT EXISTS "${TINYUSB_DIR}/src/tusb.h")
    message(FATAL_ERROR "HHKB Studio requires the Pico SDK TinyUSB checkout")
endif()

set(STUDIO_ARCH -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard)
add_compile_options(${STUDIO_ARCH} -fno-builtin)
# Battery weak sleep (STOP2) is on by default; the inactivity timeout defaults
# to 30 minutes via the DIA Power saving / Matrix wake / sleep-minutes settings.
# A command-line define (not config.h) is used so the #ifdef STUDIO_DEEP_SLEEP
# in studio_power.h is visible in every translation unit regardless of include
# order.
add_compile_definitions(STM32L433xx CFG_TUSB_MCU=OPT_MCU_STM32L4 CFG_TUSB_CONFIG_FILE="studio_tusb_config.h" STUDIO_DEEP_SLEEP DMK_SOCD DMK_GRAVE_ESCAPE DMK_MATRIX_SCAN_OBSERVER)
add_compile_definitions(DMK_GESC_SETTINGS_HEADER="studio_behavior.h" DMK_GESC_IGNORE=studio_gesc_ignore DMK_GESC_OVERRIDES=studio_gesc_overrides)
set(PLATFORM_INC
    "${PLATFORM_DIR}"
    "${DMK_ROOT}/modules/common/socd"
    "${DMK_ROOT}/modules/common/grave_escape"
    "${studio_cmsis_l4_SOURCE_DIR}/Include"
    "${DMK_ROOT}/keyboards/hhkb_pro/modules/stm32/dep/cmsis_core/Include"
    "${DMK_ROOT}/keyboards/modules/stm32_common/include"
    "${DMK_ROOT}/lib/freertos/include"
    "${RTOS_PORT}"
    "${TINYUSB_DIR}/src")
set(PLATFORM_SRC
    ${FREERTOS_COMMON_SRC}
    "${RTOS_PORT}/port.c"
    "${PLATFORM_DIR}/platform.c"
    "${PLATFORM_DIR}/studio_pointer.c"
    "${PLATFORM_DIR}/studio_vial_storage.c"
    "${DMK_ROOT}/modules/common/socd/socd.c"
    # Grave Escape must consume its key before the Studio completion subscriber.
    "${DMK_ROOT}/modules/common/grave_escape/grave_escape.c"
    "${PLATFORM_DIR}/studio_matrix_irq.c"
    "${PLATFORM_DIR}/studio_ps2.c"
    "${PLATFORM_DIR}/studio_pads.c"
    "${PLATFORM_DIR}/studio_radio.c"
    "${PLATFORM_DIR}/studio_radio_protocol.c"
    "${PLATFORM_DIR}/studio_battery.c"
    "${PLATFORM_DIR}/studio_led.c"
    "${PLATFORM_DIR}/studio_power.c"
    "${studio_cmsis_l4_SOURCE_DIR}/Source/Templates/gcc/startup_stm32l433xx.s"
    "${PLATFORM_DIR}/drivers/app_usb_tinyusb.c"
    "${DMK_ROOT}/dmk_core/drivers/usb_descriptors.c"
    "${TINYUSB_DIR}/src/tusb.c"
    "${TINYUSB_DIR}/src/common/tusb_fifo.c"
    "${TINYUSB_DIR}/src/device/usbd.c"
    "${TINYUSB_DIR}/src/device/usbd_control.c"
    "${TINYUSB_DIR}/src/class/hid/hid_device.c"
    "${TINYUSB_DIR}/src/class/midi/midi_device.c"
    "${TINYUSB_DIR}/src/portable/st/stm32_fsdev/dcd_stm32_fsdev.c")
string(REPLACE "," ";" STUDIO_BUILD_DEFINES "${DEFINE}")
list(TRANSFORM STUDIO_BUILD_DEFINES STRIP)
if("HHKB_KEY_OVERRIDES" IN_LIST STUDIO_BUILD_DEFINES OR "HHKB_KEY_OVERRIDES=1" IN_LIST STUDIO_BUILD_DEFINES)
    add_compile_definitions(DMK_GESC_BEFORE_PRESS_HEADER="hhkb_key_overrides.h" DMK_GESC_BEFORE_PRESS=hhkb_cancel_overrides)
    set(STUDIO_KEY_OVERRIDES_DIR "${DMK_ROOT}/keyboards/hhkb_pro/modules/key_overrides")
    list(APPEND PLATFORM_INC "${STUDIO_KEY_OVERRIDES_DIR}")
    list(APPEND PLATFORM_SRC "${STUDIO_KEY_OVERRIDES_DIR}/hhkb_key_overrides.c")
endif()

set(LINKER_SCRIPT "${PLATFORM_DIR}/studio.ld")
set(PLATFORM_LIBS ${STUDIO_ARCH} --specs=nosys.specs --specs=nano.specs -T${LINKER_SCRIPT})

if(DEFINE MATCHES "(^|[,;])[ \t]*STUDIO_LANGUAGE_MODEL(=[^,;]*)?[ \t]*([,;]|$)")
    set(STUDIO_COMPLETION_DIR "${PLATFORM_DIR}/completion")
    set(STUDIO_COMPLETION_DATA "${CMAKE_BINARY_DIR}/studio_completion_model.S")
    configure_file("${STUDIO_COMPLETION_DIR}/model_data.S.in" "${STUDIO_COMPLETION_DATA}" @ONLY)
    list(APPEND PLATFORM_SRC
        "${STUDIO_COMPLETION_DIR}/model.c"
        "${STUDIO_COMPLETION_DIR}/studio_completion.c"
        "${STUDIO_COMPLETION_DIR}/studio_typo.c"
        "${STUDIO_COMPLETION_DATA}")
    list(APPEND PLATFORM_INC "${STUDIO_COMPLETION_DIR}")
    list(APPEND PLATFORM_LIBS m)
endif()

function(platform_configure_target target)
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${LINKER_SCRIPT}")
    if(STUDIO_COMPLETION_DATA)
        set_source_files_properties("${STUDIO_COMPLETION_DATA}" PROPERTIES
            OBJECT_DEPENDS "${STUDIO_COMPLETION_DIR}/student.bin;${STUDIO_COMPLETION_DIR}/words.bin")
    endif()
endfunction()

function(platform_post_build target)
    set(raw "${CMAKE_BINARY_DIR}/${target}.bin")
    set(image "${CMAKE_BINARY_DIR}/${target}.main.bin")
    set(packer "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../tools/firmup.py")
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${packer}")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${STUDIO_OBJCOPY}" -O binary "$<TARGET_FILE:${target}>" "${raw}"
        COMMAND "${STUDIO_PYTHON}" "${packer}" pack "${raw}" "${image}"
        BYPRODUCTS "${raw}" "${image}"
        VERBATIM)
endfunction()
