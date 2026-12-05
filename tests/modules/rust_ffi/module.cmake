if(NOT MCU STREQUAL "rp2040")
    message(FATAL_ERROR "The rust_ffi example requires MCU=rp2040")
endif()

find_program(DMK_RUSTC NAMES rustc REQUIRED)

set(rust_ffi_source "${CMAKE_CURRENT_LIST_DIR}/lib.rs")
set(rust_ffi_archive "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}_rust_ffi.a")

add_custom_command(
    OUTPUT "${rust_ffi_archive}"
    COMMAND "${DMK_RUSTC}"
        --edition=2024 --target=thumbv6m-none-eabi --crate-type=staticlib
        -C panic=abort -C opt-level=s -C codegen-units=1
        -o "${rust_ffi_archive}" "${rust_ffi_source}"
    DEPENDS "${rust_ffi_source}"
    VERBATIM
)
add_custom_target(${TARGET_NAME}_rust_ffi DEPENDS "${rust_ffi_archive}")
add_dependencies(${TARGET_NAME} ${TARGET_NAME}_rust_ffi)
target_sources(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/rust_ffi.c")
target_link_libraries(${TARGET_NAME} PRIVATE "${rust_ffi_archive}")

# Pull in the Rust object even though DMK already provides weak hooks.
target_link_options(${TARGET_NAME} PRIVATE "LINKER:-u,dmk_rust_ffi_probe_anchor")
