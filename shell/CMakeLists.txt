find_package(LayerShellQt 6.0 REQUIRED)

qt_add_executable(shelf-shell main.cpp)
qt_add_qml_module(shelf-shell
    URI ShelfShell
    VERSION 1.0
    SOURCES
        backend/apps.h backend/apps.cpp
        backend/shellstate.h backend/shellstate.cpp
        backend/notifications.h backend/notifications.cpp
    QML_FILES
        Main.qml
        desktop/Desktop.qml desktop/WidgetCard.qml desktop/CalendarWidget.qml desktop/WeatherWidget.qml
        menubar/MenuBar.qml menubar/MenuTitle.qml menubar/StatusButton.qml menubar/BatteryGlyph.qml
        menubar/MenuPopup.qml menubar/Menus.js
        dock/Dock.qml dock/DockItem.qml
        spotlight/Spotlight.qml spotlight/Calculator.js
        controlcenter/ControlCenter.qml controlcenter/CCTile.qml controlcenter/CCWide.qml
        controlcenter/CCCircle.qml controlcenter/CCSlider.qml controlcenter/NowPlaying.qml
        notifications/NotificationCard.qml notifications/Banners.qml notifications/NotificationCenter.qml
        hud/Hud.qml
)
find_package(KF6GlobalAccel REQUIRED)
find_package(KF6WindowSystem REQUIRED)
target_include_directories(shelf-shell PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelf-shell PRIVATE Qt6::Quick Qt6::Qml Qt6::DBus LayerShellQt::Interface shelfkit
                      KF6::GlobalAccel KF6::WindowSystem)
# libshelfkit exports PROTECTED symbols (Qt reduce-relocations); consumers must not use direct extern access
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(shelf-shell PRIVATE -mno-direct-extern-access)
endif()
install(TARGETS shelf-shell ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_apps tests/tst_apps.cpp backend/apps.cpp)
    target_include_directories(tst_apps PRIVATE backend)
    set_target_properties(tst_apps PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_apps PRIVATE Qt6::Test Qt6::Qml Qt6::Gui)
    add_test(NAME shell-apps COMMAND tst_apps)
endif()
