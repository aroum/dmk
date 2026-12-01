target_sources(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/pfu_channel.c")
target_compile_definitions(${TARGET_NAME} PRIVATE DMK_USB_HID_EXTENSION_HEADER="pfu_usb_extension.h")
