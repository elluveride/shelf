# xdg-desktop-portal-shelf (IDEA.md 6.x, M4 "no KDE UI reachable"): Shelf's portal backend. The Open/Save panels
# are Finder's own views and models (the ShelfFinder static QML module from apps/finder), hosted in a panel window.
find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 DBus WaylandClient WaylandClientPrivate GuiPrivate)
find_package(KF6WindowSystem REQUIRED)
find_package(KF6Service REQUIRED)
enable_language(C)

# the request/response mapping (no UI): shared by the backend and tst_portal
add_library(shelfportalcore STATIC
    src/portaltypes.h src/portaltypes.cpp
    src/filechooserrequest.h src/filechooserrequest.cpp
    src/portal.h src/portal.cpp
    src/filechooser.h src/filechooser.cpp
    src/dialogs.h src/dialogs.cpp
    src/panelrequest.h src/panelrequest.cpp
    src/screenshot.h src/screenshot.cpp
)
set_target_properties(shelfportalcore PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)
target_include_directories(shelfportalcore PUBLIC src)
target_link_libraries(shelfportalcore PUBLIC shelfkit Qt6::Core Qt6::DBus Qt6::Qml Qt6::Gui KF6::Service)

qt_add_executable(xdg-desktop-portal-shelf
    src/main.cpp
    src/panelhost.h src/panelhost.cpp
    src/windowparent.h src/windowparent.cpp
)
set(QT_WL_PROTOCOLS ${QT6_INSTALL_PREFIX}/${QT6_INSTALL_DATA}/wayland/protocols)
qt6_generate_wayland_protocol_client_sources(xdg-desktop-portal-shelf PRIVATE_CODE FILES
    ${QT_WL_PROTOCOLS}/xdg-shell/xdg-shell.xml
    ${QT_WL_PROTOCOLS}/xdg-foreign/xdg-foreign-unstable-v2.xml
    ${QT_WL_PROTOCOLS}/xdg-dialog/xdg-dialog-v1.xml)

set(PORTAL_QML PortalApp FilePanel PanelButton PanelPopup PanelCheckBox PanelToolbar SaveHeader AccessoryBar PanelAlert
    PanelMenu DialogWindow AppChooserDialog AccessDialog)
set(PORTAL_QML_FILES)
foreach(f ${PORTAL_QML})
    set_source_files_properties(qml/${f}.qml PROPERTIES QT_RESOURCE_ALIAS ${f}.qml)
    list(APPEND PORTAL_QML_FILES qml/${f}.qml)
endforeach()
qt_add_qml_module(xdg-desktop-portal-shelf
    URI ShelfPortal
    VERSION 1.0
    QML_FILES ${PORTAL_QML_FILES}
)
target_link_libraries(xdg-desktop-portal-shelf PRIVATE shelfportalcore shelffinder shelffinderplugin
                      Qt6::Quick Qt6::QuickControls2 Qt6::WaylandClient Qt6::WaylandClientPrivate Qt6::GuiPrivate
                      KF6::WindowSystem)
shelf_shared_fonts(xdg-desktop-portal-shelf)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    foreach(t shelfportalcore xdg-desktop-portal-shelf)
        target_compile_options(${t} PRIVATE -mno-direct-extern-access)
    endforeach()
endif()

# next to xdg-desktop-portal-kde (/usr/lib on Arch)
install(TARGETS xdg-desktop-portal-shelf DESTINATION ${KDE_INSTALL_LIBDIR})
configure_file(org.freedesktop.impl.portal.desktop.shelf.service.in
               ${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.impl.portal.desktop.shelf.service @ONLY)
configure_file(xdg-desktop-portal-shelf.service.in ${CMAKE_CURRENT_BINARY_DIR}/xdg-desktop-portal-shelf.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.impl.portal.desktop.shelf.service DESTINATION ${KDE_INSTALL_DBUSSERVICEDIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/xdg-desktop-portal-shelf.service DESTINATION ${KDE_INSTALL_SYSTEMDUSERUNITDIR})
# Fail-safe (see the unit): relays every call to KDE's backend when the Shelf backend keeps failing
configure_file(xdg-desktop-portal-shelf-relay.service.in ${CMAKE_CURRENT_BINARY_DIR}/xdg-desktop-portal-shelf-relay.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/xdg-desktop-portal-shelf-relay.service DESTINATION ${KDE_INSTALL_SYSTEMDUSERUNITDIR})
install(PROGRAMS shelf-portal-relay DESTINATION ${KDE_INSTALL_LIBDIR})
install(FILES shelf.portal shelf-settings.portal DESTINATION ${KDE_INSTALL_DATADIR}/xdg-desktop-portal/portals)
# KWin grants ScreenShot2 by matching the caller's executable against desktop files' Exec (canonical path)
configure_file(org.shelf.portal.desktop.in ${CMAKE_CURRENT_BINARY_DIR}/org.shelf.portal.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.shelf.portal.desktop DESTINATION ${KDE_INSTALL_APPDIR})
# The Shelf-session routing (session/xdg-desktop-portal/kde-portals.conf) is installed by session/.

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_portal tests/tst_portal.cpp)
    set_target_properties(tst_portal PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_portal PRIVATE shelfportalcore Qt6::Test)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_portal PRIVATE -mno-direct-extern-access)
    endif()
    # the D-Bus round trip needs a bus of its own: never the developer's session bus
    find_program(DBUS_RUN_SESSION dbus-run-session)
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/test-home)
    if(DBUS_RUN_SESSION)
        add_test(NAME portal-filechooser COMMAND ${DBUS_RUN_SESSION} --config-file=${CMAKE_SOURCE_DIR}/tools/dev/bare-bus.conf -- $<TARGET_FILE:tst_portal>)
    else()
        add_test(NAME portal-filechooser COMMAND tst_portal)
    endif()
    set_tests_properties(portal-filechooser PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-home/config;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-home/data")
    # a stand-in app that asks through Qt's xdg-desktop-portal theme (tools/dev/portal-e2e.sh; not installed)
    find_package(Qt6 REQUIRED COMPONENTS Widgets)
    add_executable(portal-test-client tests/portal-test-client.cpp)
    set_target_properties(portal-test-client PROPERTIES AUTOMOC ON)
    target_link_libraries(portal-test-client PRIVATE Qt6::Widgets Qt6::DBus)
    # every panel kind loads offscreen without QML errors (shell-qml-smoke style)
    add_test(NAME portal-qml-smoke COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/qml-smoke.sh $<TARGET_FILE:xdg-desktop-portal-shelf>)
    set_tests_properties(portal-qml-smoke PROPERTIES ENVIRONMENT
        "HOME=${CMAKE_CURRENT_BINARY_DIR}/test-home;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-home/config;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-home/data")
endif()
