cmake_minimum_required(VERSION 3.16)
project(BounceRust C)

add_compile_options(-Wall -Wextra -Werror -Wno-unused-function -Wno-multichar)

set(HYBRID_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../kit/SheepHybrid")

add_application(BounceRust
    "${CMAKE_CURRENT_SOURCE_DIR}/BounceRust.c"
    "${HYBRID_DIR}/SheepHybrid.c"
    "${HYBRID_DIR}/SheepHybridMac.c"
    "${HYBRID_DIR}/SheepHybridCanvas.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/BounceRust.r"
    TYPE APPL
    CREATOR BnRs
)
target_include_directories(BounceRust PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${HYBRID_DIR}"
)
