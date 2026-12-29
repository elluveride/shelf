# shelf-polkit-agent (M4 "no KDE UI"): polkit authentication prompts in Shelf sessions, instead of
# polkit-kde-authentication-agent-1. PolkitQt6-1 Agent does the polkitd/PAM conversation; the dialog is QML.
find_package(PolkitQt6-1 REQUIRED)
find_package(KF6WindowSystem REQUIRED)

qt_add_library(shelfpolkitagent STATIC)
set(AGENT_QML Appearance AuthDialog PanelField)
set(AGENT_QML_FILES)
foreach(f ${AGENT_QML})
    set_source_files_properties(qml/${f}.qml PROPERTIES QT_RESOURCE_ALIAS ${f}.qml)
    list(APPEND AGENT_QML_FILES qml/${f}.qml)
endforeach()
qt_add_qml_module(shelfpolkitagent
    URI ShelfPolkitAgent
    VERSION 1.0
    QML_FILES ${AGENT_QML_FILES}
    SOURCES
        ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp
)
target_include_directories(shelfpolkitagent PUBLIC src ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelfpolkitagent PUBLIC Qt6::Quick Qt6::QuickControls2 shelfkit)

qt_add_executable(shelf-polkit-agent
    src/main.cpp src/agent.h src/agent.cpp
    ${CMAKE_SOURCE_DIR}/shelfkit/src/windowshadow.h ${CMAKE_SOURCE_DIR}/shelfkit/src/windowshadow.cpp)
target_link_libraries(shelf-polkit-agent PRIVATE shelfpolkitagent shelfpolkitagentplugin PolkitQt6-1::Agent
                      PolkitQt6-1::Core KF6::WindowSystem)
shelf_shared_fonts(shelf-polkit-agent)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    foreach(t shelfpolkitagent shelfpolkitagentplugin shelf-polkit-agent)
        target_compile_options(${t} PRIVATE -mno-direct-extern-access)
    endforeach()
endif()
install(TARGETS shelf-polkit-agent DESTINATION ${KDE_INSTALL_LIBDIR})
# app id for the XDG portal; without it every start logs "App info not found for 'org.shelf.polkitagent'"
configure_file(org.shelf.polkitagent.desktop.in ${CMAKE_CURRENT_BINARY_DIR}/org.shelf.polkitagent.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.shelf.polkitagent.desktop DESTINATION ${KDE_INSTALL_APPDIR})

if(BUILD_TESTING)
    # the dialog loads offscreen without QML errors (no polkit involved: --demo never registers)
    add_test(NAME polkit-agent-qml-smoke COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/qml-smoke.sh $<TARGET_FILE:shelf-polkit-agent>)
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/test-home)
    set_tests_properties(polkit-agent-qml-smoke PROPERTIES ENVIRONMENT
        "XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-home/config")
endif()
