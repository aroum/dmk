target_include_directories(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_sources(${TARGET_NAME} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/analog_midi.c"
)

# Firmware integration for boards that publish calibrated depth samples.
function(dmk_analog_midi_enable_runtime target)
    target_compile_definitions(${target} PRIVATE DMK_ANALOG_MIDI=1)
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/analog_midi_runtime.c")
endfunction()
