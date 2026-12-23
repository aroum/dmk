# Platform-specific configuration for Baikal
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_VERSION 1)
set(CMAKE_SYSTEM_PROCESSOR riscv)

find_program(RISCV_GCC_SYSTEM NAMES riscv32-none-elf-gcc riscv32-unknown-elf-gcc riscv64-unknown-elf-gcc riscv64-elf-gcc riscv-none-elf-gcc)

if(RISCV_GCC_SYSTEM)
    get_filename_component(TOOLCHAIN_BIN_DIR "${RISCV_GCC_SYSTEM}" DIRECTORY)
    get_filename_component(COMPILER_NAME "${RISCV_GCC_SYSTEM}" NAME_WE)
    string(REGEX REPLACE "gcc$" "" TOOLCHAIN_PREFIX_NAME "${COMPILER_NAME}")
    set(TOOLCHAIN_PREFIX "${TOOLCHAIN_BIN_DIR}/${TOOLCHAIN_PREFIX_NAME}")
else()
    message(FATAL_ERROR "RISC-V GCC toolchain (riscv32-none-elf-gcc) not found in PATH. Please install riscv-none-elf-gcc or riscv32-unknown-elf-gcc.")
endif()

get_filename_component(TOOLCHAIN_SUFFIX "${RISCV_GCC_SYSTEM}" EXT)
set(CMAKE_C_COMPILER   "${RISCV_GCC_SYSTEM}")
set(CMAKE_CXX_COMPILER "${TOOLCHAIN_PREFIX}g++${TOOLCHAIN_SUFFIX}")
set(CMAKE_ASM_COMPILER "${RISCV_GCC_SYSTEM}")
set(CMAKE_AR           "${TOOLCHAIN_PREFIX}ar${TOOLCHAIN_SUFFIX}")
set(CMAKE_OBJCOPY      "${TOOLCHAIN_PREFIX}objcopy${TOOLCHAIN_SUFFIX}")
set(CMAKE_OBJDUMP      "${TOOLCHAIN_PREFIX}objdump${TOOLCHAIN_SUFFIX}")
set(CMAKE_SIZE         "${TOOLCHAIN_PREFIX}size${TOOLCHAIN_SUFFIX}")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

add_compile_options(
    -march=rv32imac_zicsr
    -mabi=ilp32
    -mcmodel=medlow
)
add_compile_options(-ffunction-sections -fdata-sections -fno-common -fmessage-length=0)
add_compile_definitions(
    CORE_BR350S1
    _RV32_C0_
    BE_U1000
    configCPU_CLOCK_HZ=1000000
    configMTIME_BASE_ADDRESS=0x0200BFF8
    configMTIMECMP_BASE_ADDRESS=0x02004000
    RAM_ACCESS_OFFSET=0x00
)

# TinyUF2 bootloader uses the first 16 KB; application firmware runs from 0xA0004000.
set(LINKER_SCRIPT "${PLATFORM_DIR}/linker_uf2.ld")
set(FLASH_BASE_ADDR "0xA0004000")

add_link_options(-march=rv32imac_zicsr -mabi=ilp32 -mcmodel=medlow -nostartfiles)
add_link_options("-T${LINKER_SCRIPT}")
add_link_options(-Wl,--gc-sections,--print-memory-usage)
add_link_options(-specs=nosys.specs -specs=nano.specs)

set(BAIKAL_DIR "${PLATFORM_DIR}")

# Platform includes
set(PLATFORM_INC
    "${PLATFORM_DIR}"
    "${PLATFORM_DIR}/include"
    "${DMK_ROOT}/lib/freertos/include"
    "${DMK_ROOT}/lib/freertos/portable/ThirdParty/GCC/RISC-V/Baikal"
    "${DMK_ROOT}/lib/freertos/portable/ThirdParty/GCC/RISC-V/Baikal/chip_specific_extensions/RISCV_no_extensions"
    "${BAIKAL_DIR}/Drivers/BASIS/Core/Include"
    "${BAIKAL_DIR}/Drivers/BASIS/Device/BMCU/Include"
    "${BAIKAL_DIR}/Drivers/HAL/Inc"
    "${BAIKAL_DIR}/Middlewares/Third_Party/TinyUSB/src"
    "${BAIKAL_DIR}/Middlewares/Third_Party/TinyUSB/hw"
    "${BAIKAL_DIR}/Middlewares/Third_Party/TinyUSB/hw/bsp/bmcu"
)

# Platform sources
set(PLATFORM_SRC
    ${FREERTOS_COMMON_SRC}
    "${DMK_ROOT}/lib/freertos/portable/ThirdParty/GCC/RISC-V/Baikal/port.c"
    "${DMK_ROOT}/lib/freertos/portable/ThirdParty/GCC/RISC-V/Baikal/portASM.S"
    "${PLATFORM_DIR}/startup.S"
    "${PLATFORM_DIR}/syscalls.c"
    "${PLATFORM_DIR}/ws2812.c"
    "${PLATFORM_DIR}/split.c"
    "${PLATFORM_DIR}/vial_storage.c"
    "${PLATFORM_DIR}/platform_hooks.c"
    "${DMK_ROOT}/dmk_core/drivers/i2c_bitbang.c"
    "${DMK_ROOT}/dmk_core/drivers/spi_bitbang.c"
    "${DMK_ROOT}/dmk_core/drivers/app_usb_tinyusb.c"
    "${DMK_ROOT}/dmk_core/drivers/usb_descriptors.c"
    "${BAIKAL_DIR}/Drivers/HAL/Src/bmcu_gpio.c"
    "${BAIKAL_DIR}/Drivers/HAL/Src/bmcu_cru.c"
    "${BAIKAL_DIR}/Drivers/HAL/Src/bmcu_eflash.c"
    "${BAIKAL_DIR}/Drivers/HAL/Src/bmcu_wdt.c"
    "${BAIKAL_DIR}/Drivers/HAL/Src/bmcu_adc.c"
    "${BAIKAL_DIR}/Drivers/HAL/Src/bmcu_uart.c"
    "${BAIKAL_DIR}/Middlewares/Third_Party/TinyUSB/src/tusb.c"
    "${BAIKAL_DIR}/Middlewares/Third_Party/TinyUSB/src/common/tusb_fifo.c"
    "${BAIKAL_DIR}/Middlewares/Third_Party/TinyUSB/src/device/usbd.c"
    "${BAIKAL_DIR}/Middlewares/Third_Party/TinyUSB/src/class/hid/hid_device.c"
    "${BAIKAL_DIR}/Middlewares/Third_Party/TinyUSB/src/portable/bmcu/dcd_bmcu.c"
    "${BAIKAL_DIR}/Middlewares/Third_Party/TinyUSB/hw/bsp/bmcu/family.c"
)

# Platform libraries
set(PLATFORM_LIBS "")
set(DMK_PLATFORM_DRIVER_DIR "${PLATFORM_DIR}/dmk_drivers")

# Platform-specific post-build command: generates hex, bin and uf2
function(platform_post_build TARGET_NAME)
    add_custom_command(TARGET ${TARGET_NAME} POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${TARGET_NAME}> ${CMAKE_BINARY_DIR}/${TARGET_NAME}.hex
        COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${TARGET_NAME}> ${CMAKE_BINARY_DIR}/${TARGET_NAME}.bin
        COMMAND uv run python3 ${DMK_ROOT}/tools/uf2/uf2conv.py -c -b ${FLASH_BASE_ADDR} -f 0x6ecb67a8 -o ${CMAKE_BINARY_DIR}/${TARGET_NAME}.uf2 ${CMAKE_BINARY_DIR}/${TARGET_NAME}.bin
        COMMENT "Generating hex, bin and uf2 for Baikal BE-U1000"
    )
endfunction()
