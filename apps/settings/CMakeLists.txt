# System Settings (IDEA.md M4): a QML app on ShelfKit. It edits ~/.config/shelf/shell.conf through the shell's own
# ShellSettings class (compiled in here, with FolderStack for the Dock stack options), and the running shell picks every change up live (the class watches the file).
find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 DBus Sql)
find_package(KF6WindowSystem REQUIRED)

qt_add_executable(shelf-settings src/main.cpp)
set(SETTINGS_QML
    Main Sidebar Toolbar Panes.js DisplayLayout.js
    controls/Group controls/SettingRow controls/SectionHeader controls/Switch controls/Slider controls/PopupButton
    controls/PaneIcon controls/LinkRow controls/ChoiceTile controls/ColorDot controls/PushButton controls/StaticPane controls/ModeArt
    controls/FocusRing controls/HeroBox controls/SegmentedControl controls/HelpButton
    controls/CheckBox controls/FooterButtons
    panes/AppearancePane panes/DesktopDockPane panes/WallpaperPane panes/GeneralPane panes/AboutPane
    panes/StoragePane panes/DateTimePane panes/LanguagePane panes/DisplaysPane panes/SoundPane panes/WifiPane
    panes/BluetoothPane panes/NetworkPane panes/NotificationsPane panes/KeyboardPane panes/MenuBarPane
    panes/BatteryPane panes/GenericPane panes/ClockAppearancePane panes/LockScreenPane panes/JarvisPane
)
set(SETTINGS_QML_FILES)
foreach(f ${SETTINGS_QML})
    if(f MATCHES "\\.js$")
        set(file qml/${f})
    else()
        set(file qml/${f}.qml)
    endif()
    get_filename_component(n ${file} NAME)
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${n})
    list(APPEND SETTINGS_QML_FILES ${file})
endforeach()

qt_add_qml_module(shelf-settings
    URI ShelfSettings
    VERSION 1.0
    QML_FILES ${SETTINGS_QML_FILES}
    SOURCES
        src/systeminfo.h src/systeminfo.cpp
        src/jarvissettings.h src/jarvissettings.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/folderstack.h ${CMAKE_SOURCE_DIR}/shell/backend/folderstack.cpp
)
target_include_directories(shelf-settings PRIVATE src ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelf-settings PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Sql shelfkit KF6::WindowSystem)
target_compile_definitions(shelf-settings PRIVATE SHELF_VERSION="${PROJECT_VERSION}")
# libshelfkit exports PROTECTED symbols (Qt reduce-relocations); consumers must not use direct extern access
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(shelf-settings PRIVATE -mno-direct-extern-access)
endif()

install(TARGETS shelf-settings ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.settings.desktop DESTINATION ${KDE_INSTALL_APPDIR})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_systeminfo tests/tst_systeminfo.cpp src/systeminfo.cpp)
    target_include_directories(tst_systeminfo PRIVATE src ${CMAKE_SOURCE_DIR}/shelfkit/src)
    set_target_properties(tst_systeminfo PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_systeminfo PRIVATE Qt6::Test Qt6::Qml Qt6::Gui shelfkit)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_systeminfo PRIVATE -mno-direct-extern-access)
    endif()
    add_test(NAME settings-systeminfo COMMAND tst_systeminfo)
    # Displays pane geometry (DisplayLayout.js: kscreen-doctor JSON, snapping, argument lists). Same lookup as the root
    # CMakeLists (which runs it only after this directory is added).
    find_program(QMLTESTRUNNER_EXECUTABLE NAMES qmltestrunner qmltestrunner6 PATHS /usr/lib/qt6/bin)
    if(QMLTESTRUNNER_EXECUTABLE)
        add_test(NAME settings-display-layout
                 COMMAND ${QMLTESTRUNNER_EXECUTABLE} -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/qml)
        set_tests_properties(settings-display-layout PROPERTIES
                             ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    endif()
endif()
