# Setup Assistant (IDEA.md 9.3): the first-login onboarding app. install.sh leaves
# ~/.local/share/shelf/setup-assistant.pending; the XDG autostart entry runs `shelf-setup-assistant --autostart`,
# which shows the assistant only in a Shelf session while .pending exists and .done doesn't. Every choice is written
# through the shell's own ShellSettings (same shell.conf keys as System Settings), so the shell follows live and
# Settings shows the same values afterwards. System Settings' controls are compiled in from apps/settings/qml.
find_package(Qt6 REQUIRED COMPONENTS Widgets Quick QuickControls2 DBus)
find_package(KF6WindowSystem REQUIRED)

set(SETUP_QML Main.qml SetupPage.qml SetupButton.qml KeyboardArt.qml
    WelcomePage.qml WifiPage.qml AppearancePage.qml AccentPage.qml WallpaperPage.qml DockPage.qml MusicPage.qml KeyboardPage.qml
    PicturePage.qml DonePage.qml)
set(SETUP_SETTINGS_CONTROLS ChoiceTile ColorDot Slider Switch PushButton PopupButton Group SettingRow PaneIcon ModeArt
    FocusRing CheckBox RadioRow MusicInstall)
set(SETUP_QML_FILES)
foreach(f ${SETUP_QML})
    get_filename_component(n ${f} NAME)
    set_source_files_properties(qml/${f} PROPERTIES QT_RESOURCE_ALIAS ${n})
    list(APPEND SETUP_QML_FILES qml/${f})
endforeach()
foreach(c ${SETUP_SETTINGS_CONTROLS})
    set(file ${CMAKE_SOURCE_DIR}/apps/settings/qml/controls/${c}.qml)
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${c}.qml)
    list(APPEND SETUP_QML_FILES ${file})
endforeach()

include(${CMAKE_SOURCE_DIR}/apps/common/musicsetup.cmake)

# A static QML module so the app and the offscreen flow test load the very same QML + backend
qt_add_library(shelfsetup STATIC)
qt_add_qml_module(shelfsetup
    URI ShelfSetup
    VERSION 1.0
    QML_FILES ${SETUP_QML_FILES}
    SOURCES
        src/setupassistant.h src/setupassistant.cpp
        src/networksetup.h src/networksetup.cpp
        ${SHELF_MUSICSETUP_SOURCES}
        ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/userpicture.h ${CMAKE_SOURCE_DIR}/shell/backend/userpicture.cpp
)
target_include_directories(shelfsetup PUBLIC src ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelfsetup PUBLIC Qt6::Quick Qt6::QuickControls2 shelfkit)
shelf_musicsetup(shelfsetup)
# the root helper's installed path (the polkit policy names the same file)
target_compile_definitions(shelfsetup PRIVATE SHELF_KEYD_HELPER_PATH="${CMAKE_INSTALL_PREFIX}/lib/shelf/shelf-keyd-layout")

qt_add_executable(shelf-setup-assistant src/main.cpp)
target_include_directories(shelf-setup-assistant PRIVATE ${CMAKE_SOURCE_DIR}/apps/settings/src)
target_link_libraries(shelf-setup-assistant PRIVATE shelfsetup shelfsetupplugin Qt6::Widgets Qt6::DBus KF6::WindowSystem)

# libshelfkit exports PROTECTED symbols (Qt reduce-relocations); consumers must not use direct extern access
set(SETUP_TARGETS shelfsetup shelfsetupplugin shelf-setup-assistant)

install(TARGETS shelf-setup-assistant ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.setupassistant.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES org.shelf.setupassistant.autostart.desktop DESTINATION ${KDE_INSTALL_AUTOSTARTDIR}
        RENAME org.shelf.setupassistant.desktop)
install(PROGRAMS helper/shelf-keyd-layout DESTINATION lib/shelf)
install(FILES helper/org.shelf.keyd-layout.policy DESTINATION ${KDE_INSTALL_DATADIR}/polkit-1/actions)

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test QuickTest)
    add_executable(tst_setupassistant tests/tst_setupassistant.cpp)
    target_link_libraries(tst_setupassistant PRIVATE shelfsetup Qt6::Test)
    add_test(NAME setup-assistant-backend COMMAND tst_setupassistant)

    add_executable(tst_setupflow tests/tst_setupflow.cpp ${CMAKE_SOURCE_DIR}/apps/appstore/src/fakebackend.h
                   ${CMAKE_SOURCE_DIR}/apps/appstore/src/fakebackend.cpp)
    target_link_libraries(tst_setupflow PRIVATE shelfsetup shelfsetupplugin Qt6::Test Qt6::QuickTest)
    add_test(NAME setup-assistant-flow COMMAND tst_setupflow)
    set_tests_properties(setup-assistant-flow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    list(APPEND SETUP_TARGETS tst_setupassistant tst_setupflow)

    add_test(NAME setup-assistant-keyd-helper
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_setup_assistant.py KeydHelper)
    add_test(NAME setup-assistant-autostart
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_setup_assistant.py Autostart)
    set_tests_properties(setup-assistant-autostart PROPERTIES
                         ENVIRONMENT "SETUP_ASSISTANT_BIN=$<TARGET_FILE:shelf-setup-assistant>")
endif()

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    foreach(t ${SETUP_TARGETS})
        target_compile_options(${t} PRIVATE -mno-direct-extern-access)
    endforeach()
endif()
