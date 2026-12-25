# shelf-overlay: a macOS still over the live desktop, for pixel alignment (IDEA.md 11.2). A developer tool; the stills stay in
# the repository (design/reference-pack) and are read from there.
find_package(LayerShellQt 6.0 REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Concurrent Quick DBus ShaderTools)

qt_add_executable(shelf-overlay main.cpp overlay.h overlay.cpp placement.h)
qt_add_qml_module(shelf-overlay URI ShelfOverlay VERSION 1.0 QML_FILES Picture.qml Panel.qml PanelButton.qml)
qt_add_shaders(shelf-overlay "overlay_shaders" PREFIX "/shelf-overlay" FILES negative.frag)
target_compile_definitions(shelf-overlay PRIVATE SHELF_STILLS="${CMAKE_SOURCE_DIR}/design/reference-pack/web")
target_include_directories(shelf-overlay PRIVATE ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelf-overlay PRIVATE Qt6::Quick Qt6::DBus Qt6::Concurrent shelfkit LayerShellQt::Interface)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(shelf-overlay PRIVATE -mno-direct-extern-access)   # see apps/screenshot
endif()
install(TARGETS shelf-overlay ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.overlay.desktop DESTINATION ${KDE_INSTALL_APPDIR})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_overlay tst_overlay.cpp placement.h)
    target_link_libraries(tst_overlay PRIVATE Qt6::Test Qt6::Gui)
    add_test(NAME overlay-placement COMMAND tst_overlay)
    set_tests_properties(overlay-placement PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
