cmake_minimum_required(VERSION 3.16)
project(ContainedModules C)
# Built only by guest_build.sh. The root project does not include this directory.
# /gen holds generated C, /testbench and /launcher come from a SheepStation checkout.

function(add_probe target arm)
    add_application(${target} guest_probe.c contained.c /gen/cases.c guest_probe.r TYPE APPL CREATOR CMod)
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" /gen /testbench /launcher)
    target_compile_options(${target} PRIVATE -std=gnu11 -O2 -fstack-usage -Wno-multichar
        -include "${CMAKE_CURRENT_SOURCE_DIR}/contained_entry.h")
    target_compile_definitions(${target} PRIVATE W2C2_RUNTIME_CHECKS=1 "ARM=\"${arm}\"" ${ARGN})
    target_link_libraries(${target} MPLibrary)
endfunction()

add_probe(ContainedChecked checked CM_LOOP_CHECK)
add_probe(ContainedStock stock CM_NO_ENTRY_CHECK CM_WIDE_BOUNDS)
