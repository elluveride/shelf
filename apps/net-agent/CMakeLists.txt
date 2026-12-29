# shelf-net-agent (M4 "no KDE UI"): NetworkManager secret agent, BlueZ pairing agent and kpasswdserver for KIO,
# all asking with one Golden Gate alert (qml/NetAlert.qml). See src/main.cpp.
find_package(KF6WindowSystem REQUIRED)
find_package(KF6KIO REQUIRED COMPONENTS KIOCore)

qt_add_library(shelfnetagent STATIC)
set(NETAGENT_QML Appearance NetAlert AlertField CheckRow)
set(NETAGENT_QML_FILES)
foreach(f ${NETAGENT_QML})
    set_source_files_properties(qml/${f}.qml PROPERTIES QT_RESOURCE_ALIAS ${f}.qml)
    list(APPEND NETAGENT_QML_FILES qml/${f}.qml)
endforeach()
qt_add_qml_module(shelfnetagent
    URI ShelfNetAgent
    VERSION 1.0
    QML_FILES ${NETAGENT_QML_FILES}
    SOURCES
        ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp
)
target_include_directories(shelfnetagent PUBLIC src ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelfnetagent PUBLIC Qt6::Quick Qt6::QuickControls2 shelfkit)

# the agents (no QML): shared by the executable and the tests
add_library(shelfnetagentcore STATIC
    src/netrequest.h src/netrequest.cpp src/nmsecretagent.h src/nmsecretagent.cpp
    src/bluezagent.h src/bluezagent.cpp src/passwdserver.h src/passwdserver.cpp
    src/secretstore.h src/secretstore.cpp)
set_target_properties(shelfnetagentcore PROPERTIES AUTOMOC ON)
target_include_directories(shelfnetagentcore PUBLIC src)
target_link_libraries(shelfnetagentcore PUBLIC Qt6::Core Qt6::DBus KF6::KIOCore)

qt_add_executable(shelf-net-agent src/main.cpp
    ${CMAKE_SOURCE_DIR}/shelfkit/src/windowshadow.h ${CMAKE_SOURCE_DIR}/shelfkit/src/windowshadow.cpp)
target_link_libraries(shelf-net-agent PRIVATE shelfnetagent shelfnetagentplugin shelfnetagentcore KF6::WindowSystem)
shelf_shared_fonts(shelf-net-agent)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    foreach(t shelfnetagent shelfnetagentplugin shelf-net-agent shelfnetagentcore)
        target_compile_options(${t} PRIVATE -mno-direct-extern-access)
    endforeach()
endif()
install(TARGETS shelf-net-agent DESTINATION ${KDE_INSTALL_LIBDIR})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    # every alert loads offscreen without QML errors (--demo never touches a bus)
    add_test(NAME net-agent-qml-smoke COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/qml-smoke.sh $<TARGET_FILE:shelf-net-agent>)
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/test-home)
    set_tests_properties(net-agent-qml-smoke PROPERTIES ENVIRONMENT
        "XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-home/config")
    # the agents against python mocks of NetworkManager / bluetoothd / a Secret Service and KIO's real
    # KPasswdServerClient, on private buses only (tools/dev/netmock/private-system-bus.sh)
    add_executable(kpasswd-client tests/kpasswd-client.cpp)
    target_link_libraries(kpasswd-client PRIVATE Qt6::Core KF6::KIOCore)
    add_executable(tst_netagent tests/tst_netagent.cpp ${CMAKE_SOURCE_DIR}/shell/backend/wifijoin.h
                   ${CMAKE_SOURCE_DIR}/shell/backend/wifijoin.cpp)
    target_compile_definitions(tst_netagent PRIVATE KPASSWD_CLIENT="$<TARGET_FILE:kpasswd-client>")
    target_include_directories(tst_netagent PRIVATE ${CMAKE_SOURCE_DIR}/shell/tests ${CMAKE_SOURCE_DIR}/shell/backend)
    set_target_properties(tst_netagent PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_netagent PRIVATE shelfnetagentcore Qt6::Test)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_netagent PRIVATE -mno-direct-extern-access)
    endif()
    add_test(NAME net-agent-mocks COMMAND ${CMAKE_SOURCE_DIR}/tools/dev/netmock/private-system-bus.sh
             $<TARGET_FILE:tst_netagent>)
    set_tests_properties(net-agent-mocks PROPERTIES ENVIRONMENT "NETMOCK_DIR=${CMAKE_SOURCE_DIR}/tools/dev/netmock"
                         TIMEOUT 120)
endif()
