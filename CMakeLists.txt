cmake_minimum_required(VERSION 3.16)
project(SheepStationApps C)
add_compile_options(-Wall -Wextra -Werror -Wno-unused-function)
add_library(SheepKit STATIC kit/SheepKit/LabKit.c kit/SheepKit/Edit.c)
target_include_directories(SheepKit PUBLIC kit/SheepKit)
target_compile_definitions(SheepKit PRIVATE LAB_DOCUMENT=1)
target_link_libraries(SheepKit PUBLIC AppearanceLib NavigationLib)
# The forked Retro68 build rules track nested Rez includes and isolate outputs.
add_application(CueSheet apps/CueSheet/CueSheet.c kit/SheepKit/LabKit.c apps/CueSheet/CueSheet.r TYPE APPL CREATOR CuSh)
target_compile_definitions(CueSheet PRIVATE LAB_DOCUMENT LAB_PALETTE LAB_PALETTE_FIELD)
target_link_libraries(CueSheet SheepKit DragLib WindowsLib)

# A separate executable for the lab. Never staged on the user image.
add_application(CueTest tests/CueTest.c tests/Monitor.r kit/SheepKit/LabKit.c kit/SheepKit/Edit.c TYPE APPL CREATOR CuT1)
target_include_directories(CueTest PRIVATE kit/SheepKit)
target_link_libraries(CueTest AppearanceLib NavigationLib AppleScriptLib)

include(family.cmake)

option(RUNTIME_PROBES "Build private classic runtime probes" OFF)
if(RUNTIME_PROBES)
add_application(EdgeTest tests/EdgeTest.c kit/SheepKit/Standard.r TYPE APPL CREATOR EdT1)
target_link_libraries(EdgeTest LabKit)

add_application(SystemProfile tests/SystemProfile.c tests/Monitor.r kit/SheepKit/LabKit.c kit/SheepKit/Edit.c TYPE APPL CREATOR SyP1)
target_include_directories(SystemProfile PRIVATE kit/SheepKit)
target_link_libraries(SystemProfile AppearanceLib NavigationLib)

add_application(RuntimeLab tests/RuntimeLab.c tests/Monitor.r kit/SheepKit/LabKit.c kit/SheepKit/Edit.c TYPE APPL CREATOR RtL1)
target_include_directories(RuntimeLab PRIVATE kit/SheepKit)
target_link_libraries(RuntimeLab AppearanceLib NavigationLib AppleScriptLib)
enable_language(CXX)
add_application(CatalogProbe tests/Carbon/main.c tests/Monitor.r kit/SheepKit/LabKit.c kit/SheepKit/Edit.c TYPE APPL CREATOR RtF1)
target_compile_definitions(CatalogProbe PRIVATE CLASSIC=1)
target_include_directories(CatalogProbe PRIVATE kit/SheepKit)
target_link_libraries(CatalogProbe AppearanceLib NavigationLib)
add_application(ScriptDelta tests/ScriptDelta.c tests/Monitor.r kit/SheepKit/LabKit.c kit/SheepKit/Edit.c TYPE APPL CREATOR AsD1)
target_include_directories(ScriptDelta PRIVATE kit/SheepKit)
target_link_libraries(ScriptDelta AppearanceLib NavigationLib AppleScriptLib)
endif()

# Only the installer build has the fork digests exported from its own HFS disc.
if(BUILD_SUITE_SETUP)
    add_application(SheepSetup installer/Setup.c kit/SheepKit/Reveal.c
                    "${CMAKE_CURRENT_BINARY_DIR}/SetupIcons.r" kit/SheepKit/Standard.r
                    TYPE APPL CREATOR SsU1)
    target_include_directories(SheepSetup PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(SheepSetup LabKit ObjectSupportLib)
endif()

option(BUILD_OVERVIEW "Build the private cooperative switcher and provider" OFF)
if(BUILD_OVERVIEW)
    # Keep the optional editor separate from the suite's standard build.
    add_application(SheepEditLab apps/SheepEdit/Editor.c
                    kit/SheepKit/Standard.r
                    apps/SheepEdit/Icons.r TYPE APPL CREATOR ShE1)
    target_link_libraries(SheepEditLab SheepKit)
    editor_windows(SheepEditLab)
    target_compile_definitions(SheepEditLab PRIVATE SHEEP_OVERVIEW=1)
    add_application(SheepOverview apps/SheepOverview/Overview.c
                    kit/SheepKit/Standard.r TYPE APPL CREATOR Ov91)
    target_link_libraries(SheepOverview LabKit IconServicesLib)
    add_application(PaperDesk tests/Overview/PaperDesk.c
                    kit/SheepKit/Standard.r TYPE APPL CREATOR Pd91)
    target_include_directories(PaperDesk PRIVATE kit/SheepKit)
endif()

option(BUILD_FIRST_APP "Build the standalone SheepKit tutorial" OFF)
if(BUILD_FIRST_APP)
    add_application(SheepCount examples/SheepCount/SheepCount.c
                    kit/SheepKit/Standard.r TYPE APPL CREATOR Sct1)
    target_link_libraries(SheepCount LabKit)
endif()

option(BUILD_FIRST_APP_RUST "Build the opt-in native Rust PowerPC starter" OFF)
if(BUILD_FIRST_APP_RUST)
    if(NOT RUST_PPC_LIB OR NOT EXISTS "${RUST_PPC_LIB}")
        message(FATAL_ERROR "Set RUST_PPC_LIB to the repacked Rust PowerPC static library")
    endif()
    add_application(SheepCountRust
                    examples/SheepCountRust/SheepCountRust.c
                    examples/SheepCountRust/rust_runtime.c
                    kit/SheepKit/Standard.r TYPE APPL CREATOR ScR1)
    target_include_directories(SheepCountRust PRIVATE examples/SheepCountRust)
    target_link_libraries(SheepCountRust LabKit "${RUST_PPC_LIB}")
endif()

option(BUILD_RUST_ABI "Build the opt-in Rust SheepKit ABI verification targets" OFF)
if(BUILD_RUST_ABI)
    if(NOT RUST_PPC_LIB OR NOT EXISTS "${RUST_PPC_LIB}")
        message(FATAL_ERROR "Set RUST_PPC_LIB to the repacked Rust PowerPC static library")
    endif()
    add_application(SheepKitRust
                    examples/SheepKitRust/SheepKitRust.c
                    kit/SheepKit/RustRuntime.c
                    kit/SheepKit/Standard.r TYPE APPL CREATOR SkR1)
    target_include_directories(SheepKitRust PRIVATE examples/SheepKitRust kit/SheepKit)
    target_link_libraries(SheepKitRust LabKit "${RUST_PPC_LIB}")

    add_application(RustAbiProbe
                    examples/SheepKitRust/RustAbiProbe.c
                    kit/SheepKit/RustRuntime.c
                    examples/SheepKitRust/RustAbiProbe.r TYPE APPL CREATOR RaP1)
    target_include_directories(RustAbiProbe PRIVATE examples/SheepKitRust kit/SheepKit kit/GuestTools)
    target_link_libraries(RustAbiProbe "${RUST_PPC_LIB}")
endif()

option(BUILD_BATCH_IMAGE "Build the opt-in native Rust PowerPC batch image converter" OFF)
if(BUILD_BATCH_IMAGE)
    if(NOT RUST_PPC_LIB OR NOT EXISTS "${RUST_PPC_LIB}")
        message(FATAL_ERROR "Set RUST_PPC_LIB to the repacked Rust PowerPC static library")
    endif()
    add_application(SheepBatchImage
                    apps/SheepBatchImage/SheepBatchImage.c
                    kit/SheepKit/RustRuntime.c
                    kit/SheepKit/Standard.r TYPE APPL CREATOR SbI1)
    target_include_directories(SheepBatchImage PRIVATE
                               apps/SheepBatchImage apps/SheepBatchImage/filter
                               kit/SheepKit kit/GuestTools)
    target_link_libraries(SheepBatchImage SheepKit "${RUST_PPC_LIB}")
    # Test build whose workers fail on purpose. Set only by `make batch-image-faults`.
    option(BATCH_IMAGE_FAULTS "Make some SheepBatchImage workers fail on purpose" OFF)
    if(BATCH_IMAGE_FAULTS)
        target_compile_definitions(SheepBatchImage PRIVATE BATCH_FAULTS=1)
    endif()
endif()

option(BUILD_NATIVE_PHOTO "Build the standalone PowerPC photo editor" OFF)
if(BUILD_NATIVE_PHOTO)
    # Rez runs in the build directory. NativePhoto.r embeds both notices.
    configure_file(examples/NativePhoto/LICENSE-MIT LICENSE-MIT COPYONLY)
    configure_file(examples/NativePhoto/LICENSE-STB LICENSE-STB COPYONLY)
    add_application(NativePhoto examples/NativePhoto/NativePhoto.c
                    examples/NativePhoto/port.c examples/NativePhoto/Codec.c examples/NativePhoto/NativePhoto.r
                    TYPE APPL CREATOR NPh9)
    target_include_directories(NativePhoto SYSTEM PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/stb")
    target_compile_options(NativePhoto PRIVATE -ffp-contract=off -fno-builtin-sqrt)
    target_link_libraries(NativePhoto SheepKit MathLib)
endif()

# A fresh token ties the guest result to this invocation of tools/ppc_probe.py.
if(DEFINED PPC_PROBE_ID)
    if(NOT PPC_PROBE_ID MATCHES "^[0-9a-f]+$")
        message(FATAL_ERROR "PPC_PROBE_ID must be lowercase hex")
    endif()
    add_application(Probe tests/Probe.c TYPE APPL CREATOR SkP1)
    target_compile_definitions(Probe PRIVATE RUN_ID="${PPC_PROBE_ID}")
endif()

option(BUILD_HARBOR_WATCH "Build the standalone Harbor Watch game" OFF)
if(BUILD_HARBOR_WATCH)
    add_application(HarborWatch apps/HarborWatch/HarborWatch.c
                    apps/HarborWatch/Icons.r kit/SheepKit/Standard.r
                    TYPE APPL CREATOR HbW1)
    target_link_libraries(HarborWatch LabKit)
endif()
