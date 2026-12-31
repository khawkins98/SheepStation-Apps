cmake_minimum_required(VERSION 3.16)
project(SheepWeb C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_compile_options(-Wall -Wextra -Werror -Wno-unused-function -Wno-multichar)

set(KIT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../kit/SheepKit")

add_library(SheepWebLabKit STATIC
    "${KIT_DIR}/LabKit.c"
    "${KIT_DIR}/Edit.c"
)
target_include_directories(SheepWebLabKit PUBLIC "${KIT_DIR}")
target_link_libraries(SheepWebLabKit PUBLIC AppearanceLib ControlsLib NavigationLib WindowsLib ColorPickerLib)

add_application(SheepWeb
    "${CMAKE_CURRENT_SOURCE_DIR}/SheepWeb.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sw_wire.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sw_state.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/SheepWeb.r"
    "${CMAKE_CURRENT_SOURCE_DIR}/SheepWebIcons.r"
    TYPE APPL
    CREATOR ShWb
)
target_include_directories(SheepWeb PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${KIT_DIR}"
)
target_link_libraries(SheepWeb SheepWebLabKit AppearanceLib ControlsLib NavigationLib WindowsLib ColorPickerLib)
