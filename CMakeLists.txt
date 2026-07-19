# Clean ESP32-P4 Function EV Board foundation: JD9366 display, audio and Wi-Fi settings.
cmake_minimum_required(VERSION 3.5)

set(CMAKE_OBJECT_PATH_MAX 512)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

set(EXTRA_COMPONENT_DIRS
    components
)

add_compile_options(
    -Wno-format
    -Wno-unused-variable
    -Wno-missing-field-initializers
    -Wno-unused-but-set-variable
    -Wno-cast-function-type
    -Wno-ignored-qualifiers
)

project(esp_p4c6_bsp_clear VERSION 1.0.0)
