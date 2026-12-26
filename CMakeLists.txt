cmake_minimum_required(VERSION 3.16)
project(SheepStationApps C)
add_compile_options(-Wall -Wextra -Werror -Wno-unused-function)
add_library(SheepKit STATIC kit/SheepKit/LabKit.c kit/SheepKit/Edit.c)
target_include_directories(SheepKit PUBLIC kit/SheepKit)
target_compile_definitions(SheepKit PRIVATE LAB_DOCUMENT=1)
target_link_libraries(SheepKit PUBLIC AppearanceLib NavigationLib)
# Retro68 Rez only tracks the primary input. Refresh embedded resources on edit.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  apps/CueSheet/CueSheet.r apps/CueSheet/Icons.r apps/CueSheet/Dictionary.r)
file(READ apps/CueSheet/CueSheet.r cue_resources)
foreach(part IN ITEMS Icons Dictionary)
    file(READ apps/CueSheet/${part}.r component)
    string(REPLACE "#include \"${part}.r\"" "${component}" cue_resources "${cue_resources}")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/CueResources.r" CONTENT "${cue_resources}")
add_application(CueSheet apps/CueSheet/CueSheet.c kit/SheepKit/LabKit.c "${CMAKE_CURRENT_BINARY_DIR}/CueResources.r" TYPE APPL CREATOR CuSh)
target_compile_definitions(CueSheet PRIVATE LAB_DOCUMENT LAB_PALETTE LAB_PALETTE_FIELD)
target_link_libraries(CueSheet SheepKit DragLib WindowsLib)

# A separate executable for the lab. Never staged on the user image.
add_application(CueTest tests/CueTest.c tests/Monitor.r kit/SheepKit/LabKit.c kit/SheepKit/Edit.c TYPE APPL CREATOR CuT1)
target_include_directories(CueTest PRIVATE kit/SheepKit)
target_link_libraries(CueTest AppearanceLib NavigationLib AppleScriptLib)

include(family.cmake)

option(RUNTIME_PROBES "Build private classic runtime probes" OFF)
if(RUNTIME_PROBES)
configure_file(kit/SheepKit/Standard.r EdgeTestSize.r COPYONLY)
add_application(EdgeTest tests/EdgeTest.c "${CMAKE_CURRENT_BINARY_DIR}/EdgeTestSize.r" TYPE APPL CREATOR EdT1)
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
    configure_file(kit/SheepKit/Standard.r SheepSetupSize.r COPYONLY)
    add_application(SheepSetup installer/Setup.c kit/SheepKit/Reveal.c
                    "${CMAKE_CURRENT_BINARY_DIR}/SetupIcons.r" "${CMAKE_CURRENT_BINARY_DIR}/SheepSetupSize.r"
                    TYPE APPL CREATOR SsU1)
    target_include_directories(SheepSetup PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(SheepSetup LabKit ObjectSupportLib)
endif()

option(BUILD_OVERVIEW "Build the private cooperative switcher and provider" OFF)
if(BUILD_OVERVIEW)
    foreach(target IN ITEMS PaperDesk SheepOverview SheepEditLab)
        configure_file(kit/SheepKit/Standard.r "${target}Size.r" COPYONLY)
    endforeach()
    # CMake caches options. A reused lab build tree must still produce a
    # standard SheepEdit.bin for the suite and the managed catalog.
    configure_file(apps/SheepEdit/Icons.r SheepEditLabIcons.r COPYONLY)
    add_application(SheepEditLab apps/SheepEdit/Editor.c
                    "${CMAKE_CURRENT_BINARY_DIR}/SheepEditLabSize.r"
                    "${CMAKE_CURRENT_BINARY_DIR}/SheepEditLabIcons.r" TYPE APPL CREATOR ShE1)
    target_link_libraries(SheepEditLab SheepKit)
    editor_windows(SheepEditLab)
    target_compile_definitions(SheepEditLab PRIVATE SHEEP_OVERVIEW=1)
    add_application(SheepOverview apps/SheepOverview/Overview.c
                    "${CMAKE_CURRENT_BINARY_DIR}/SheepOverviewSize.r" TYPE APPL CREATOR Ov91)
    target_link_libraries(SheepOverview LabKit IconServicesLib)
    add_application(PaperDesk tests/Overview/PaperDesk.c
                    "${CMAKE_CURRENT_BINARY_DIR}/PaperDeskSize.r" TYPE APPL CREATOR Pd91)
    target_include_directories(PaperDesk PRIVATE kit/SheepKit)
endif()

option(BUILD_FIRST_APP "Build the standalone SheepKit tutorial" OFF)
if(BUILD_FIRST_APP)
    configure_file(kit/SheepKit/Standard.r SheepCountSize.r COPYONLY)
    add_application(SheepCount examples/SheepCount/SheepCount.c
                    "${CMAKE_CURRENT_BINARY_DIR}/SheepCountSize.r" TYPE APPL CREATOR Sct1)
    target_link_libraries(SheepCount LabKit)
endif()

option(BUILD_NATIVE_PHOTO "Build the standalone PowerPC photo editor" OFF)
if(BUILD_NATIVE_PHOTO)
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
