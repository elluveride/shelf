# Per-app Cmd keys (IDEA.md 5.10): the system service that hands apps.conf's overrides to keyd. The layouts themselves
# are installed by the shelf-keyd package.
qt_add_library(shelfkeydmap STATIC appd/appmap.h appd/appmap.cpp)
target_link_libraries(shelfkeydmap PUBLIC Qt6::Core)
target_include_directories(shelfkeydmap PUBLIC appd)
qt_add_executable(shelf-keyd-appd appd/main.cpp)
target_link_libraries(shelf-keyd-appd PRIVATE shelfkeydmap Qt6::DBus)
install(TARGETS shelf-keyd-appd DESTINATION lib/shelf)
set(SHELF_KEYD_APPD ${CMAKE_INSTALL_PREFIX}/lib/shelf/shelf-keyd-appd)
configure_file(appd/shelf-keyd-appd.service.in ${CMAKE_CURRENT_BINARY_DIR}/shelf-keyd-appd.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/shelf-keyd-appd.service DESTINATION lib/systemd/system)
install(FILES appd/org.shelf.KeydApps1.conf DESTINATION ${KDE_INSTALL_DATADIR}/dbus-1/system.d)
install(FILES appd/org.shelf.KeydApps1.service DESTINATION ${KDE_INSTALL_DATADIR}/dbus-1/system-services)

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_keydapps tests/tst_keydapps.cpp)
    set_target_properties(tst_keydapps PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_keydapps PRIVATE shelfkeydmap Qt6::Test Qt6::DBus)
    target_compile_definitions(tst_keydapps PRIVATE SHELF_KEYD_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
                               SHELF_KEYD_APPD="$<TARGET_FILE:shelf-keyd-appd>")
    add_dependencies(tst_keydapps shelf-keyd-appd)
    find_program(DBUS_RUN_SESSION dbus-run-session)
    if(DBUS_RUN_SESSION)   # the private bus stands in for the system bus: the real keyd is never touched
        add_test(NAME keyd-apps COMMAND ${DBUS_RUN_SESSION} --config-file=${CMAKE_SOURCE_DIR}/tools/dev/bare-bus.conf -- env SHELF_PRIVATE_BUS=1 $<TARGET_FILE:tst_keydapps>)
    endif()
endif()
