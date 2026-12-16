cmake_minimum_required(VERSION 3.20)
project(PressView LANGUAGES C CXX)
set(CLASSIC_SDK_ROOT /work/sdk)
set(CLASSIC_SDK_MULTIVERSAL ON CACHE BOOL "Multiversal")
set(CLASSIC_SDK_NATIVE OFF CACHE BOOL "PowerPC only")
add_subdirectory("${CLASSIC_SDK_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/sdk")
# The pinned SDK only disables Yoga's startup file writes in its native
# target. A PowerPC release must also leave the app folder and Unix share alone.
target_compile_definitions(classic_sdk_yoga PRIVATE RELEASE_BUILD=1)
target_compile_definitions(classicui PUBLIC CLASSICUI_NATIVE_BUTTONS=1)
classic_sdk_add_application(PressView CREATOR "PrVw" DOCUMENT "${CMAKE_CURRENT_SOURCE_DIR}/Enamel.beige" SOURCES main.cpp)
target_link_libraries(PressView PRIVATE NavigationLib AppearanceLib)
