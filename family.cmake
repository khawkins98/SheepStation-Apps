# The ordinary LabKit loop omits the document hooks required by SheepEdit.
set(kit kit/SheepKit)
add_library(LabKit STATIC ${kit}/LabKit.c ${kit}/Edit.c)
target_include_directories(LabKit PUBLIC ${kit})
target_link_libraries(LabKit PUBLIC AppearanceLib NavigationLib)

# Retro68 derives each Rez output name from the basename alone. Give each
# target a separate input, so independent parallel recipes never share an output.
function(family_icons name)
    configure_file("apps/${name}/Icons.r" "${CMAKE_CURRENT_BINARY_DIR}/${name}Icons.r" COPYONLY)
endfunction()

function(family_app name src signature)
    set(rez "${CMAKE_CURRENT_BINARY_DIR}/${name}Size.r")
    configure_file("${kit}/Standard.r" "${rez}" COPYONLY)
    family_icons(${name})
    add_application(${name} apps/${name}/${src}.c "${rez}" "${CMAKE_CURRENT_BINARY_DIR}/${name}Icons.r" ${ARGN} TYPE APPL CREATOR ${signature})
    if(name STREQUAL "SheepEdit")
        target_link_libraries(${name} SheepKit)
    else()
        target_link_libraries(${name} LabKit)
    endif()
endfunction()

family_icons(SheepShell)
add_application(SheepShell "${CMAKE_CURRENT_BINARY_DIR}/SheepShellIcons.r" apps/SheepShell/Shell.c apps/SheepShell/Shell.r
    apps/SheepShell/Engine.c ${kit}/Reveal.c ${kit}/LabKit.c TYPE APPL CREATOR ShL1)
target_link_libraries(SheepShell LabKit ObjectSupportLib DragLib WindowsLib)
target_compile_definitions(SheepShell PRIVATE LAB_PALETTE LAB_GROUP_FIELD)
family_icons(SheepDisk)
add_application(SheepDisk "${CMAKE_CURRENT_BINARY_DIR}/SheepDiskIcons.r" apps/SheepDisk/Atlas.c apps/SheepDisk/Disk.r
    ${kit}/Reveal.c ${kit}/LabKit.c TYPE APPL CREATOR AtL1)
target_link_libraries(SheepDisk LabKit ObjectSupportLib DragLib WindowsLib)
# A cold themed Finder exceeded two seconds in the nested ScriptDeck request.
# Bound the reveal and the single alias selection readback.
target_compile_definitions(SheepDisk PRIVATE LAB_PALETTE LAB_FINDER_WAIT=300 LAB_SELECTION_ALIAS=1)
family_icons(Scout)
add_application(Scout "${CMAKE_CURRENT_BINARY_DIR}/ScoutIcons.r" apps/Scout/Scout.c apps/Scout/Scout.r ${kit}/Reveal.c ${kit}/LabKit.c TYPE APPL CREATOR ScOt)
target_link_libraries(Scout LabKit ObjectSupportLib WindowsLib)
target_compile_definitions(Scout PRIVATE LAB_PALETTE LAB_GROUP_FIELD LAB_SELECTION_ALIAS=1)
family_app(SheepCommander Commander CmD1 apps/SheepCommander/Commander.r ${kit}/LabKit.c)
target_compile_definitions(SheepCommander PRIVATE LAB_PALETTE)
target_link_libraries(SheepCommander WindowsLib)
family_app(SheepArchive Archive ShA1 ${kit}/LabKit.c)
target_compile_definitions(SheepArchive PRIVATE LAB_PALETTE)
target_link_libraries(SheepArchive WindowsLib)
option(BUILD_SHEEP_UPDATE "Build the private Sheep Update catalog" OFF)
if(BUILD_SHEEP_UPDATE)
    # Share the delivery icon with the in-process panel under its own ID.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS updates/UpdateIcons.r)
    file(READ updates/UpdateIcons.r panel_art)
    string(FIND "${panel_art}" "data 'ICN#' (-16455" start)
    string(SUBSTRING "${panel_art}" ${start} -1 badge)
    string(REPLACE "-16455" "129" badge "${badge}")
    set(icon_id 130)
    foreach(app SheepMonitor SheepDisk SheepEdit SheepShell SheepCommander SheepArchive SheepFetch Scout ScriptDeck WaveDeck CueSheet PressCheck PressView TimeCapsule)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS apps/${app}/Icons.r)
        file(READ apps/${app}/Icons.r art)
        string(FIND "${art}" "data 'ICN#' (128" first)
        string(SUBSTRING "${art}" ${first} -1 suite)
        # Document icon families in CueSheet and ScriptDeck keep their own IDs.
        string(FIND "${suite}" "data 'ICN#' (129" next_family)
        if(NOT next_family EQUAL -1)
            string(SUBSTRING "${suite}" 0 ${next_family} suite)
        endif()
        string(REPLACE "(128," "(${icon_id}," suite "${suite}")
        string(APPEND badge "\n${suite}")
        math(EXPR icon_id "${icon_id} + 1")
    endforeach()
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/PanelIcon.r" CONTENT "${badge}")
    family_app(SheepPkg Packages ShP1 updates/Update.c "${CMAKE_CURRENT_BINARY_DIR}/PanelIcon.r")
    target_compile_definitions(SheepPkg PRIVATE SHEEP_CENTER=1)
    target_link_libraries(SheepPkg ObjectSupportLib)
else()
    family_app(SheepPkg Packages ShP1)
endif()
# Both editor targets compile the same palette-aware event loop. Keep the
# opt-in sharing protocol confined to the separate lab target.
function(editor_windows target)
    target_sources(${target} PRIVATE ${kit}/LabKit.c)
    target_compile_definitions(${target} PRIVATE LAB_DOCUMENT LAB_PALETTE LAB_PALETTE_FIELD)
    target_link_libraries(${target} WindowsLib)
endfunction()
family_app(SheepEdit Editor ShE1)
editor_windows(SheepEdit)
family_app(SheepFetch Fetch ShF1 ${kit}/LabKit.c)
target_compile_definitions(SheepFetch PRIVATE LAB_PALETTE)
target_link_libraries(SheepFetch WindowsLib)
family_app(PressCheck PressCheck PrCk ${kit}/LabKit.c)
target_compile_definitions(PressCheck PRIVATE LAB_PALETTE)
target_link_libraries(PressCheck WindowsLib)
family_app(ScriptDeck ScriptDeck ScD1 ${kit}/LabKit.c)
target_compile_definitions(ScriptDeck PRIVATE LAB_PALETTE)
target_link_libraries(ScriptDeck AppleScriptLib WindowsLib)
family_app(WaveDeck WaveDeck WvDk ${kit}/LabKit.c)
target_compile_definitions(WaveDeck PRIVATE LAB_PALETTE)
target_link_libraries(WaveDeck WindowsLib)

# The second Monitor build is only a local upgrade fixture for TimeCapsule.
# Rez only tracks its primary input. Reconfigure when generated icons change,
# keeping each output distinct from CueTest's Monitor.r.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    apps/SheepMonitor/Monitor.r apps/SheepMonitor/Icons.r)
file(READ apps/SheepMonitor/Monitor.r monitor_base)
file(READ apps/SheepMonitor/Icons.r monitor_icons)
string(REPLACE "#include \"Icons.r\"" "${monitor_icons}" monitor_source "${monitor_base}")
foreach(name IN ITEMS SheepMonitor MonitorUpdate MonitorLive)
    set(monitor_rez "${CMAKE_CURRENT_BINARY_DIR}/${name}Application.r")
    file(GENERATE OUTPUT "${monitor_rez}" CONTENT "${monitor_source}")
    add_application(${name} apps/SheepMonitor/Monitor.c "${monitor_rez}" TYPE APPL CREATOR MnL1)
    target_link_libraries(${name} LabKit)
endforeach()
target_sources(MonitorLive PRIVATE ${kit}/LabKit.c)
target_link_libraries(MonitorLive WindowsLib)
target_compile_definitions(MonitorLive PRIVATE PKG_UPDATE=1 LIVE_MONITOR=1 LAB_PALETTE)
target_compile_definitions(MonitorUpdate PRIVATE PKG_UPDATE=1)

find_program(VAULT_PYTHON python3 REQUIRED)
add_custom_command(
    OUTPUT MonitorPins.h "Vault/Monitor 1.shp" "Vault/Monitor 2.shp"
    COMMAND "${VAULT_PYTHON}" "${CMAKE_CURRENT_SOURCE_DIR}/apps/TimeCapsule/vault.py" "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS SheepMonitor_APPL MonitorUpdate_APPL SheepMonitor.bin MonitorUpdate.bin apps/TimeCapsule/vault.py
    VERBATIM)
add_custom_target(MonitorPackages DEPENDS MonitorPins.h "Vault/Monitor 1.shp" "Vault/Monitor 2.shp")
family_app(TimeCapsule TimeCapsule TmC1 ${kit}/Reveal.c ${kit}/LabKit.c)
add_dependencies(TimeCapsule MonitorPackages)
target_include_directories(TimeCapsule PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(TimeCapsule PRIVATE LAB_PALETTE)
target_link_libraries(TimeCapsule ObjectSupportLib WindowsLib)

# Keep the offline updater and its trial catalog separate from the normal suite.
if(BUILD_SHEEP_UPDATE)
    set(update_dir "${CMAKE_CURRENT_BINARY_DIR}/updates")
    target_compile_definitions(TimeCapsule PRIVATE SHEEP_MANAGED=1)
    target_compile_definitions(SheepShell PRIVATE SHEEP_MANAGED=1)
    foreach(sender SheepDisk Scout SheepEdit ScriptDeck WaveDeck SheepFetch SheepArchive)
        target_compile_definitions(${sender} PRIVATE SHEEP_MANAGED=1)
    endforeach()
    set(catalog_deps PressView.bin MonitorLive_APPL MonitorLive.bin)
    set(catalog_files updates/PressView.shp "updates/Monitor 7.shp")
    foreach(app SheepDisk SheepEdit SheepShell SheepCommander SheepArchive SheepFetch Scout ScriptDeck WaveDeck CueSheet PressCheck TimeCapsule)
        list(APPEND catalog_deps ${app}_APPL ${app}.bin)
        list(APPEND catalog_files updates/${app}.shp)
    endforeach()
    add_custom_command(
        OUTPUT updates/Releases.h updates/catalog.json
               "updates/Monitor 1.shp" "updates/Monitor 2.shp"
               ${catalog_files}
        COMMAND "${VAULT_PYTHON}" -B "${CMAKE_CURRENT_SOURCE_DIR}/updates/catalog.py"
                "${CMAKE_CURRENT_BINARY_DIR}"
        DEPENDS MonitorPackages ${catalog_deps}
                "Vault/Monitor 1.shp" "Vault/Monitor 2.shp"
                updates/catalog.py apps/TimeCapsule/vault.py
        VERBATIM)
    add_custom_target(UpdateCatalog DEPENDS updates/Releases.h updates/catalog.json ${catalog_files})
    # The launcher has no package buffers and exits after the handoff.
    configure_file("updates/Launcher.r" "${update_dir}/UpdateSize.r" COPYONLY)
    add_application(SheepUpdate updates/Launcher.c updates/UpdateIcons.r
                    "${update_dir}/UpdateSize.r" TYPE APPL CREATOR SUd1)
    add_dependencies(SheepPkg UpdateCatalog)
    add_dependencies(SheepUpdate SheepPkg_APPL)
    target_include_directories(SheepPkg PRIVATE "${update_dir}")
    target_link_libraries(SheepUpdate LabKit ObjectSupportLib)
endif()
