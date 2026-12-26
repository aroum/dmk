if(NOT DEFINE MATCHES "(^|[,;])NIZKOTENO_T8(=1)?($|[,;])")
    return()
endif()

dmk_rp_configure_vial_storage(${TARGET_NAME} 12 14 14)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

if(VIAL_ENABLED)
    set(nizkoteno_via_json "${CMAKE_CURRENT_BINARY_DIR}/nizkoteno_t8_via.json")
    dmk_register_module_via_json(${TARGET_NAME} "${nizkoteno_via_json}")
    add_custom_command(
        OUTPUT "${nizkoteno_via_json}"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../language_model/generate_via.py"
            "${ACTUAL_KEYBOARD_DIR}/via.json" "${nizkoteno_via_json}" --t8
        DEPENDS "${CMAKE_CURRENT_LIST_DIR}/../language_model/generate_via.py" "${ACTUAL_KEYBOARD_DIR}/via.json"
        VERBATIM
    )
endif()
set(NIZKOTENO_DICTIONARY "" CACHE FILEPATH "Path to Russian Kazuar combined dictionary")
set(NIZKOTENO_DICTIONARY_WORDS 400000 CACHE STRING "Number of Russian word forms for T8")
set(NIZKOTENO_S1_WEIGHTS "" CACHE FILEPATH "Russian S1 MKS1 model file")
if(NOT EXISTS "${NIZKOTENO_DICTIONARY}" OR NOT EXISTS "${NIZKOTENO_S1_WEIGHTS}")
    message(FATAL_ERROR "T8 requires NIZKOTENO_DICTIONARY and NIZKOTENO_S1_WEIGHTS")
endif()

set(t8_dictionary "${CMAKE_CURRENT_BINARY_DIR}/nizkoteno_t8_data.h")
set(neural_header "${CMAKE_CURRENT_BINARY_DIR}/nizkoteno_neural_weights.h")
set(language_module "${CMAKE_CURRENT_LIST_DIR}/../language_model")
add_custom_command(
    OUTPUT "${t8_dictionary}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/export_dictionary.py"
        "${NIZKOTENO_DICTIONARY}" "${t8_dictionary}" --words "${NIZKOTENO_DICTIONARY_WORDS}"
    DEPENDS "${CMAKE_CURRENT_LIST_DIR}/export_dictionary.py" "${language_module}/export_model.py"
        "${NIZKOTENO_DICTIONARY}"
    VERBATIM
)
add_custom_command(
    OUTPUT "${neural_header}"
    COMMAND "${Python3_EXECUTABLE}" "${language_module}/export_s1_header.py"
        s1 "${NIZKOTENO_S1_WEIGHTS}" "${neural_header}"
    DEPENDS "${language_module}/export_s1_header.py" "${NIZKOTENO_S1_WEIGHTS}"
    VERBATIM
)
target_sources(${TARGET_NAME} PRIVATE "${t8_dictionary}" "${neural_header}"
    "${CMAKE_CURRENT_LIST_DIR}/predict.c" "${CMAKE_CURRENT_LIST_DIR}/runtime.c"
    "${language_module}/s1_engine.c" "${language_module}/s1_rank.c")
target_include_directories(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}" "${language_module}")
target_link_options(${TARGET_NAME} PRIVATE
    "LINKER:--wrap=usb_process_key"
    "LINKER:--wrap=flash_range_erase"
    "LINKER:--wrap=flash_range_program"
)
target_link_libraries(${TARGET_NAME} PRIVATE m)

target_compile_definitions(${TARGET_NAME} PRIVATE SYS_CLK_HZ=200000000)
pico_clone_default_boot_stage2(nizkoteno_t8_boot2)
target_compile_definitions(nizkoteno_t8_boot2 PRIVATE PICO_FLASH_SPI_CLKDIV=4)
pico_set_boot_stage2(${TARGET_NAME} nizkoteno_t8_boot2)
