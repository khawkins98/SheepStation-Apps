cmake_minimum_required(VERSION 3.16)
project(TypeCheck C)

add_compile_options(-Wall -Wextra -Werror -Wno-unused-function -Wno-multichar)

set(KIT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../kit/SheepKit")
set(HYBRID_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../kit/SheepHybrid")

add_library(TypeCheckLabKit STATIC
    "${KIT_DIR}/LabKit.c"
    "${KIT_DIR}/Edit.c"
)
target_include_directories(TypeCheckLabKit PUBLIC "${KIT_DIR}")
target_link_libraries(TypeCheckLabKit PUBLIC AppearanceLib NavigationLib)

add_application(TypeCheck
    "${CMAKE_CURRENT_SOURCE_DIR}/TypeCheck.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/typecheck_core.c"
    "${HYBRID_DIR}/SheepHybrid.c"
    "${HYBRID_DIR}/SheepHybridMac.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/TypeCheck.r"
    TYPE APPL
    CREATOR TpCh
)
target_include_directories(TypeCheck PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${HYBRID_DIR}"
)
target_link_libraries(TypeCheck TypeCheckLabKit)
