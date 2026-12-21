# The UART protocol is shared with the Flipper app: core/esp_proto.c
idf_component_register(
    SRCS "main.c" "../../core/esp_proto.c"
    INCLUDE_DIRS "." "../../core"
    REQUIRES driver esp_wifi esp_event nvs_flash bootloader_support esp_hw_support
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
