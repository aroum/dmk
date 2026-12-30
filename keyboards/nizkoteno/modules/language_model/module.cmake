if(NOT DEFINE MATCHES "(^|[,;])NIZKOTENO_LANGUAGE_MODEL(=1)?($|[,;])")
    return()
endif()

dmk_rp_configure_vial_storage(${TARGET_NAME} 8 10 12)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

if(VIAL_ENABLED)
    set(nizkoteno_via_json "${CMAKE_CURRENT_BINARY_DIR}/nizkoteno_language_model_via.json")
    dmk_register_module_via_json(${TARGET_NAME} "${nizkoteno_via_json}")
    add_custom_command(
        OUTPUT "${nizkoteno_via_json}"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/generate_via.py"
            "${ACTUAL_KEYBOARD_DIR}/via.json" "${nizkoteno_via_json}"
        DEPENDS "${CMAKE_CURRENT_LIST_DIR}/generate_via.py" "${ACTUAL_KEYBOARD_DIR}/via.json"
        VERBATIM
    )
endif()
set(NIZKOTENO_DICTIONARY "" CACHE FILEPATH "Path to Kazuar ru_wordlist.combined.gz")
set(NIZKOTENO_DICTIONARY_WORDS 30000 CACHE STRING "Number of Russian word forms")
if(NOT EXISTS "${NIZKOTENO_DICTIONARY}")
    message(FATAL_ERROR "Set NIZKOTENO_DICTIONARY to Kazuar's dictionaries/ru_wordlist.combined.gz")
endif()

set(model_data "${CMAKE_CURRENT_BINARY_DIR}/nizkoteno_model_data.h")
add_custom_command(
    OUTPUT "${model_data}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/export_model.py"
        "${NIZKOTENO_DICTIONARY}" "${model_data}" --words "${NIZKOTENO_DICTIONARY_WORDS}"
    DEPENDS "${CMAKE_CURRENT_LIST_DIR}/export_model.py" "${NIZKOTENO_DICTIONARY}"
    VERBATIM
)
target_sources(${TARGET_NAME} PRIVATE
    "${model_data}"
    "${CMAKE_CURRENT_LIST_DIR}/model.c"
    "${CMAKE_CURRENT_LIST_DIR}/runtime.c"
    "${CMAKE_CURRENT_LIST_DIR}/timing.c"
)
target_include_directories(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${CMAKE_CURRENT_LIST_DIR}")
target_link_options(${TARGET_NAME} PRIVATE
    "LINKER:--wrap=usb_process_key"
    "LINKER:--wrap=usb_process_modifiers"
    "LINKER:--wrap=usb_process_key_with_modifiers"
    "LINKER:--wrap=flash_range_erase"
    "LINKER:--wrap=flash_range_program"
)

# Pico SDK configures VREG to 1.15 V before switching PLL_SYS to 200 MHz.
# Keep the USB PLL at 48 MHz and run the external flash at 50 MHz.
target_compile_definitions(${TARGET_NAME} PRIVATE SYS_CLK_HZ=200000000 DMK_USB_REPORT_TRACKING DEBUG_CONSOLE_ENABLE=1)
pico_clone_default_boot_stage2(nizkoteno_model_boot2)
target_compile_definitions(nizkoteno_model_boot2 PRIVATE PICO_FLASH_SPI_CLKDIV=4)
pico_set_boot_stage2(${TARGET_NAME} nizkoteno_model_boot2)

set(NIZKOTENO_S1_WEIGHTS "" CACHE FILEPATH "Optional Russian S1 MKS1 model file")
set(NIZKOTENO_S2_WEIGHTS "" CACHE FILEPATH "Optional Russian S2 MKS2 model file")
option(NIZKOTENO_S1_FULL_COMPLETION "Compare three complete S1 candidates per prefix" OFF)
if(NIZKOTENO_S1_FULL_COMPLETION)
    if(NOT NIZKOTENO_S1_WEIGHTS OR NIZKOTENO_S2_WEIGHTS)
        message(FATAL_ERROR "Full S1 completion requires S1 weights")
    endif()
    target_compile_definitions(${TARGET_NAME} PRIVATE NIZKOTENO_S1_FULL_COMPLETION)
endif()
if(NIZKOTENO_S1_WEIGHTS AND NIZKOTENO_S2_WEIGHTS)
    message(FATAL_ERROR "Select one Russian neural model for each build")
endif()
if(NIZKOTENO_S1_WEIGHTS OR NIZKOTENO_S2_WEIGHTS)
    if(NIZKOTENO_S2_WEIGHTS)
        set(neural_variant s2)
        set(neural_weights "${NIZKOTENO_S2_WEIGHTS}")
        target_compile_definitions(${TARGET_NAME} PRIVATE NIZKOTENO_RUSSIAN_S2)
    else()
        set(neural_variant s1)
        set(neural_weights "${NIZKOTENO_S1_WEIGHTS}")
    endif()
    if(NOT EXISTS "${neural_weights}")
        message(FATAL_ERROR "Russian ${neural_variant} needs an existing model file")
    endif()
    set(neural_header "${CMAKE_CURRENT_BINARY_DIR}/nizkoteno_neural_weights.h")
    add_custom_command(
        OUTPUT "${neural_header}"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/export_s1_header.py"
            "${neural_variant}" "${neural_weights}" "${neural_header}"
        DEPENDS "${CMAKE_CURRENT_LIST_DIR}/export_s1_header.py" "${neural_weights}"
        VERBATIM
    )
    target_sources(${TARGET_NAME} PRIVATE "${neural_header}"
        "${CMAKE_CURRENT_LIST_DIR}/s1_engine.c" "${CMAKE_CURRENT_LIST_DIR}/s1_rank.c")
    target_compile_definitions(${TARGET_NAME} PRIVATE NIZKOTENO_NEURAL_MODEL)
    target_link_libraries(${TARGET_NAME} PRIVATE m)
endif()
