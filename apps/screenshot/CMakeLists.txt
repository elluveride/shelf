# shelf-screenshot: the Cmd+Shift+5 capture toolbar (IDEA.md 5.12). Shares the capture backend with shelf-shell.
find_package(KF6WindowSystem REQUIRED)
find_package(LayerShellQt 6.0 REQUIRED)
find_package(KPipeWire 6.8 REQUIRED)   # screen recording: PipeWireRecord encodes KWin's stream
find_package(Qt6 REQUIRED COMPONENTS WaylandClient WaylandClientPrivate)
find_package(PlasmaWaylandProtocols REQUIRED)
enable_language(C)   # wayland-scanner's private code

qt_add_executable(shelf-screenshot src/main.cpp src/surface.h src/surface.cpp src/recorder.h src/recorder.cpp
    ${CMAKE_SOURCE_DIR}/shell/backend/screenshots.h ${CMAKE_SOURCE_DIR}/shell/backend/screenshots.cpp
    ${CMAKE_SOURCE_DIR}/apps/common/safesave.h ${CMAKE_SOURCE_DIR}/apps/common/safesave.cpp
    ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp)
qt_add_qml_module(shelf-screenshot
    URI ShelfScreenshot
    VERSION 1.0
    QML_FILES Main.qml RegionSelector.qml RegionGeometry.js
)
qt6_generate_wayland_protocol_client_sources(shelf-screenshot FILES ${PLASMA_WAYLAND_PROTOCOLS_DIR}/screencast.xml)
target_include_directories(shelf-screenshot PRIVATE src ${CMAKE_SOURCE_DIR}/apps/common ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelf-screenshot PRIVATE Qt6::Quick Qt6::DBus shelfkit KF6::WindowSystem LayerShellQt::Interface
                      K::KPipeWireRecord Qt6::WaylandClient Qt6::WaylandClientPrivate)
# libshelfkit exports PROTECTED symbols (Qt reduce-relocations); consumers must not use direct extern access
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(shelf-screenshot PRIVATE -mno-direct-extern-access)
endif()

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_screenshotqml tests/tst_screenshotqml.cpp)
    # the module's qmldir prefers :/qt/qml/ShelfScreenshot/, so the test carries the same QML in its resources
    qt_add_resources(tst_screenshotqml screenshot_qml PREFIX "/qt/qml/ShelfScreenshot"
        FILES Main.qml RegionSelector.qml RegionGeometry.js)
    target_include_directories(tst_screenshotqml PRIVATE ${CMAKE_SOURCE_DIR}/shelfkit/src)
    target_link_libraries(tst_screenshotqml PRIVATE Qt6::Test Qt6::Quick Qt6::Qml shelfkit)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_screenshotqml PRIVATE -mno-direct-extern-access)
    endif()
    add_dependencies(tst_screenshotqml shelf-screenshot)   # needs the module's QML copied to bin/ShelfScreenshot
    add_test(NAME screenshot-qml-integration COMMAND tst_screenshotqml)
    set_tests_properties(screenshot-qml-integration PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QSG_RHI_BACKEND=software;QML_IMPORT_PATH=${CMAKE_BINARY_DIR}/bin;SCREENSHOT_QML_DIR=${CMAKE_BINARY_DIR}/bin/ShelfScreenshot")
    add_test(NAME screenshot-app-render COMMAND shelf-screenshot)
    set_tests_properties(screenshot-app-render PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QSG_RHI_BACKEND=software;SHELF_SCREENSHOT_RENDER_PATH=${CMAKE_BINARY_DIR}/screenshot-app-render.png")
    add_test(NAME screenshot-app-smoke COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke.sh $<TARGET_FILE:shelf-screenshot>)
endif()
install(TARGETS shelf-screenshot ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.screenshot.desktop DESTINATION ${KDE_INSTALL_APPDIR})
