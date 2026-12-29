cmake_minimum_required(VERSION 3.16)
project(SheepStationGuestApps C)

# Opt-in: `make guest-tools` builds these for the SheepStation Guest Tools disc.
# The application suite's own CMakeLists never includes this directory.
# Creator NSGT is SheepStation Guest Tools' own; nothing registers documents to it.
function(add_guest_tool target)
    # Inline each local icon into the generated Rez input. An icon-only edit then
    # rebuilds the application even if Rez does not report nested includes.
    set(sources "")
    foreach(source IN LISTS ARGN)
        if(source MATCHES "^[a-z_]+[.]r$")
            set(input "${CMAKE_CURRENT_SOURCE_DIR}/${source}")
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${input}")
            file(READ "${input}" rez)
            if(rez MATCHES "#include \"(icons/[a-z_]+[.]r)\"")
                set(icon "${CMAKE_MATCH_1}")
                set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                    "${CMAKE_CURRENT_SOURCE_DIR}/${icon}")
                file(READ "${CMAKE_CURRENT_SOURCE_DIR}/${icon}" artwork)
                string(REPLACE "#include \"${icon}\"" "${artwork}" rez "${rez}")
                set(source "${CMAKE_CURRENT_BINARY_DIR}/${source}")
                file(GENERATE OUTPUT "${source}" CONTENT "${rez}")
            endif()
        endif()
        list(APPEND sources "${source}")
    endforeach()
    add_application(${target} ${sources} TYPE APPL CREATOR NSGT)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Werror)
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../kit/GuestTools")
    # StandardAlert lives in AppearanceLib (Mac OS 8.5 and later; 9.2.2 has it).
    target_link_libraries(${target} AppearanceLib)
    # tools/guest_tools.py reads the map to check that NOTICE.txt covers every library.
    target_link_options(${target} PRIVATE "LINKER:-Map=${target}.map")
endfunction()

add_guest_tool(GuestSystemReport
    guest_system_report.c
    guest_system_report.r)

add_guest_tool(NetworkCheck
    network_check.c
    network_check.r)

add_guest_tool(SetTimeZone
    set_time_zone.c
    set_time_zone.r)

add_guest_tool(SharedFolderHelper
    shared_folder_helper.c
    shared_folder_helper.r)

add_guest_tool(OpenStartPage
    open_start_page.c
    open_start_page.r)

add_guest_tool(SystemPreset
    system_preset.c
    system_preset.r)

add_guest_tool(DesktopSetup
    desktop_setup.c
    desktop_setup.r)
target_link_libraries(DesktopSetup ObjectSupportLib)

add_guest_tool(SheepStationDock
    sheepstation_dock.c
    sheepstation_dock.r)
