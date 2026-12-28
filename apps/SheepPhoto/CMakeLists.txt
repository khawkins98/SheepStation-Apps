cmake_minimum_required(VERSION 3.16)
project(SheepPhoto C)

add_compile_options(-Wall -Wextra -Werror -Wno-unused-function -Wno-multichar)

set(KIT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../kit/SheepKit")
set(HYBRID_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../kit/SheepHybrid")
set(HYBRID_UI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ui")

add_library(SheepPhotoLabKit STATIC
    "${KIT_DIR}/LabKit.c"
    "${KIT_DIR}/Edit.c"
)
target_include_directories(SheepPhotoLabKit PUBLIC "${KIT_DIR}")
target_compile_definitions(SheepPhotoLabKit PRIVATE LAB_DOCUMENT LAB_PALETTE)
target_link_libraries(SheepPhotoLabKit PUBLIC AppearanceLib ControlsLib NavigationLib WindowsLib ColorPickerLib)

add_application(SheepPhoto
    "${CMAKE_CURRENT_SOURCE_DIR}/SheepPhoto.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_state.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_journal.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_dialog.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_levels.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_curves.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_huesat.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_colorbal.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_canvassize.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_gallery.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_menus.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_docwin.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_tools_ui.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_layers_ui.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_color_ui.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_info_ui.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_studios.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_studios_ui.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_m10.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sp_shell.c"
    "${HYBRID_DIR}/SheepHybrid.c"
    "${HYBRID_DIR}/SheepHybridMac.c"
    "${HYBRID_DIR}/SheepHybridCanvas.c"
    "${HYBRID_UI_DIR}/shui_manifest.c"
    "${HYBRID_UI_DIR}/shui_menu.c"
    "${HYBRID_UI_DIR}/shui_dock.c"
    "${HYBRID_UI_DIR}/shui_overlay.c"
    "${HYBRID_UI_DIR}/shui_dialog.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/SheepPhoto.r"
    TYPE APPL
    CREATOR ShPh
)
target_compile_definitions(SheepPhoto PRIVATE LAB_DOCUMENT LAB_PALETTE)
target_include_directories(SheepPhoto PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${KIT_DIR}"
    "${HYBRID_DIR}"
    "${HYBRID_UI_DIR}"
)
target_link_libraries(SheepPhoto SheepPhotoLabKit AppearanceLib ControlsLib NavigationLib WindowsLib ColorPickerLib m)
