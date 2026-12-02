target_sources(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/socd.c")
target_include_directories(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_definitions(${TARGET_NAME} PRIVATE DMK_SOCD=1)
