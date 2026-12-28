cmake_minimum_required(VERSION 3.16)
project(ToneCheck C)

add_compile_options(-Wall -Wextra -Werror -Wno-unused-function -Wno-multichar)

set(KIT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../kit/SheepKit")
set(HYBRID_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../kit/SheepHybrid")

add_library(ToneCheckLabKit STATIC
    "${KIT_DIR}/LabKit.c"
    "${KIT_DIR}/Edit.c"
)
target_include_directories(ToneCheckLabKit PUBLIC "${KIT_DIR}")
target_link_libraries(ToneCheckLabKit PUBLIC AppearanceLib NavigationLib)

add_application(ToneCheck
    "${CMAKE_CURRENT_SOURCE_DIR}/ToneCheck.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/tonecheck_core.c"
    "${HYBRID_DIR}/SheepHybrid.c"
    "${HYBRID_DIR}/SheepHybridMac.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/ToneCheck.r"
    TYPE APPL
    CREATOR TnCh
)
target_include_directories(ToneCheck PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${HYBRID_DIR}"
)
target_link_libraries(ToneCheck ToneCheckLabKit)
