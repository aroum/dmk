if(NOT DEFINE MATCHES "(^|[,;])PIEZO(=1)?($|[,;])")
    return()
endif()

include("${DMK_ROOT}/modules/common/piezo/module.cmake")
target_sources(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/feedback.c")
dmk_rp_configure_vial_storage(${TARGET_NAME} 16 18 18)
