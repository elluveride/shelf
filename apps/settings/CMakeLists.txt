# System Settings (IDEA.md M4): a QML app on ShelfKit. It edits ~/.config/shelf/shell.conf through the shell's own
# ShellSettings class (compiled in here, with FolderStack for the Dock stack options), and the running shell picks every change up live (the class watches the file).
find_package(Qt6 REQUIRED COMPONENTS Widgets Quick QuickControls2 DBus Sql)
find_package(KF6WindowSystem REQUIRED)
find_package(KF6Config REQUIRED)

find_package(PkgConfig REQUIRED)
pkg_check_modules(XKB REQUIRED IMPORTED_TARGET xkbcommon)
qt_add_executable(shelf-settings src/main.cpp)
# Backends for Accessibility, Spotlight, Privacy & Security, Users & Groups, Mouse/Trackpad, Sound, Keyboard, Night
# Shift, Lock Screen/Battery power settings and the KWin half of Desktop & Dock (unit-tested with fakes)
set(SETTINGS_BACKENDS
    src/commandrunner.h src/commandrunner.cpp src/kdeconfig.h src/kdeconfig.cpp
    src/accessibility.h src/accessibility.cpp src/pointertheme.h src/pointertheme.cpp src/spotlightindex.h src/spotlightindex.cpp
    src/privacy.h src/privacy.cpp src/users.h src/users.cpp src/secret.h src/secret.cpp src/inputdevices.h src/inputdevices.cpp
    src/audio.h src/audio.cpp src/vpn.h src/vpn.cpp src/wireguardfile.h src/wireguardfile.cpp src/keyboard.h src/keyboard.cpp ${CMAKE_SOURCE_DIR}/shell/backend/keylayouts.h ${CMAKE_SOURCE_DIR}/shell/backend/keylayouts.cpp src/nightshift.h src/nightshift.cpp ${CMAKE_SOURCE_DIR}/shell/backend/nightuntil.h src/networktime.h src/networktime.cpp src/batteryhistory.h src/batteryhistory.cpp
    src/extrapackages.h src/extrapackages.cpp ${CMAKE_SOURCE_DIR}/apps/common/packagekit.h ${CMAKE_SOURCE_DIR}/apps/common/packagekit.cpp
    ${CMAKE_SOURCE_DIR}/apps/appstore/src/backend.h ${CMAKE_SOURCE_DIR}/apps/appstore/src/packages.h ${CMAKE_SOURCE_DIR}/apps/appstore/src/packages.cpp
    ${CMAKE_SOURCE_DIR}/apps/appstore/src/packagekitbackend.h ${CMAKE_SOURCE_DIR}/apps/appstore/src/packagekitbackend.cpp
    src/power.h src/power.cpp src/windowmanager.h src/windowmanager.cpp
    ${CMAKE_SOURCE_DIR}/shell/backend/userpicture.h ${CMAKE_SOURCE_DIR}/shell/backend/userpicture.cpp
    src/fontlist.h src/fontlist.cpp src/iconchooser.h src/iconchooser.cpp src/systempanes.h src/systempanes.cpp ${CMAKE_SOURCE_DIR}/shell/backend/backgrounditems.h ${CMAKE_SOURCE_DIR}/shell/backend/backgrounditems.cpp ${CMAKE_SOURCE_DIR}/shell/backend/apps.h ${CMAKE_SOURCE_DIR}/shell/backend/apps.cpp
)
set(SETTINGS_QML
    Main Sidebar Toolbar Panes.js SearchIndex.js DisplayLayout.js
    controls/Group controls/SettingRow controls/SectionHeader controls/Switch controls/Slider controls/PopupButton controls/FontButton
    controls/PaneIcon controls/LinkRow controls/ChoiceTile controls/ColorDot controls/PushButton controls/StaticPane controls/ModeArt
    controls/FocusRing controls/HeroBox controls/SegmentedControl controls/BatteryChart controls/ExtraInstall controls/HelpButton
    controls/CheckBox controls/FooterButtons controls/PaneSheet
    panes/AppearancePane panes/CustomizeIconsSheet panes/DesktopDockPane panes/WallpaperPane panes/GeneralPane panes/AboutPane
    panes/StoragePane panes/DateTimePane panes/LanguagePane panes/DisplaysPane panes/SoundPane panes/WifiPane panes/InputSourcesSheet panes/TextReplacementsSheet panes/VpnPane
    panes/BluetoothPane panes/NetworkPane panes/NotificationsPane panes/KeyboardPane panes/MenuBarPane
    panes/BatteryPane panes/ClockAppearancePane panes/ScreenSaverPane panes/LockScreenPane panes/JarvisPane panes/JarvisLocal
    controls/Tip controls/TipRow controls/ActionMenu controls/AlertSheet controls/SheetField controls/SecretField controls/RadioRow controls/Segmented controls/HeroCard controls/DeviceArt controls/ValueLinkRow controls/FocusLook controls/FocusApps controls/MusicInstall
    panes/AccessibilityPane panes/AccessibilityDisplayPane panes/AccessibilityMotionPane panes/AccessibilityZoomPane panes/VoiceOverPane panes/SpeakPane
    panes/SpotlightPane panes/FocusPane panes/FocusDndPane panes/FocusModePane panes/PrivacyPane panes/PrivacyListPane panes/UsersPane
    panes/MousePane panes/MouseAdvancedPane panes/TrackpadPane
    panes/LoginItemsPane panes/SoftwareUpdatePane panes/SharingPane panes/StartupDiskPane panes/PrintersPane
    panes/KeyboardShortcutsPane panes/NightShiftPane panes/NotificationAppPane panes/WifiJoinSheet panes/WifiDetailsSheet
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

# the screen saver's own picture is the pane's preview
set(_saver ../../themes/lockscreen/org.shelf.lockscreen/contents/lockscreen/saver/SaverPicture.qml)
set_source_files_properties(${_saver} PROPERTIES QT_RESOURCE_ALIAS SaverPicture.qml)
list(APPEND SETTINGS_QML_FILES ${_saver})

include(${CMAKE_SOURCE_DIR}/apps/common/musicsetup.cmake)
qt_add_qml_module(shelf-settings
    URI ShelfSettings
    VERSION 1.0
    QML_FILES ${SETTINGS_QML_FILES}
    SOURCES
        src/systeminfo.h src/systeminfo.cpp
        src/jarvissettings.h src/jarvissettings.cpp
        ${SETTINGS_BACKENDS} ${SHELF_MUSICSETUP_SOURCES}
        ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/bluetooth.h ${CMAKE_SOURCE_DIR}/shell/backend/bluetooth.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/wifijoin.h ${CMAKE_SOURCE_DIR}/shell/backend/wifijoin.cpp
        src/wifi.h src/wifi.cpp src/secretinput.h src/secretinput.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/spaces.h ${CMAKE_SOURCE_DIR}/shell/backend/spaces.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/folderstack.h ${CMAKE_SOURCE_DIR}/shell/backend/folderstack.cpp
)
target_include_directories(shelf-settings PRIVATE src ${CMAKE_SOURCE_DIR}/apps/appstore/src ${CMAKE_SOURCE_DIR}/apps/common ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelf-settings PRIVATE Qt6::Widgets Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Sql shelfkit KF6::WindowSystem KF6::ConfigCore PkgConfig::XKB crypt)
shelf_musicsetup(shelf-settings)
shelf_shared_fonts(shelf-settings)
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
    target_include_directories(tst_systeminfo PRIVATE src ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
    set_target_properties(tst_systeminfo PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_systeminfo PRIVATE Qt6::Test Qt6::Qml Qt6::Gui shelfkit)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_systeminfo PRIVATE -mno-direct-extern-access)
    endif()
    add_test(NAME settings-systeminfo COMMAND tst_systeminfo)
    add_executable(tst_settingsbackends tests/tst_settingsbackends.cpp)
    target_sources(tst_settingsbackends PRIVATE ${SETTINGS_BACKENDS} ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp)
    target_include_directories(tst_settingsbackends PRIVATE src ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shelfkit/src ${CMAKE_SOURCE_DIR}/apps/common ${CMAKE_SOURCE_DIR}/apps/appstore/src)
    set_target_properties(tst_settingsbackends PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_settingsbackends PRIVATE shelfkit Qt6::Test Qt6::Qml Qt6::Gui Qt6::DBus KF6::ConfigCore KF6::WindowSystem PkgConfig::XKB crypt)
    add_test(NAME settings-backends COMMAND tst_settingsbackends)
    add_executable(tst_iconchooser tests/tst_iconchooser.cpp src/iconchooser.h src/iconchooser.cpp)
    target_include_directories(tst_iconchooser PRIVATE src ${CMAKE_SOURCE_DIR}/shelfkit/src)
    set_target_properties(tst_iconchooser PROPERTIES AUTOMOC ON)
    target_compile_definitions(tst_iconchooser PRIVATE SHELF_SETTINGS="$<TARGET_FILE:shelf-settings>")
    target_link_libraries(tst_iconchooser PRIVATE shelfkit Qt6::Test Qt6::Qml Qt6::Gui)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_iconchooser PRIVATE -mno-direct-extern-access)
    endif()
    add_test(NAME settings-iconchooser COMMAND tst_iconchooser)
    set_tests_properties(settings-iconchooser PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(tst_jarvissettings tests/tst_jarvissettings.cpp src/jarvissettings.cpp src/jarvissettings.h)
    target_include_directories(tst_jarvissettings PRIVATE src)
    set_target_properties(tst_jarvissettings PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_jarvissettings PRIVATE Qt6::Test Qt6::Qml Qt6::DBus Qt6::Sql)
    # Claude account states against the fake CLI (agent/tests/fake_claude.py); never a real `claude`
    target_compile_definitions(tst_jarvissettings PRIVATE SHELF_TEST_PYTHON="${Python3_EXECUTABLE}"
                               SHELF_FAKE_CLAUDE="${CMAKE_SOURCE_DIR}/agent/tests/fake_claude.py")
    add_test(NAME settings-jarvis COMMAND tst_jarvissettings)
    # empty PATH: no secret-tool (the real keychain); no session bus: no daemon
    set_tests_properties(settings-jarvis PROPERTIES ENVIRONMENT
        "PATH=/nonexistent;DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent;QT_QPA_PLATFORM=offscreen")
    # the real xdg-permission-store on a private bus; the test starts its own store with a temp XDG_DATA_HOME and
    # checks the bus name belongs to it before writing (never the developer's own store)
    find_program(DBUS_RUN_SESSION_EXECUTABLE dbus-run-session)
    if(DBUS_RUN_SESSION_EXECUTABLE AND EXISTS /usr/lib/xdg-permission-store)
        add_test(NAME settings-permission-store
                 COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} --config-file=${CMAKE_SOURCE_DIR}/tools/dev/bare-bus.conf -- $<TARGET_FILE:tst_settingsbackends> realPermissionStoreOnPrivateBus)
        set_tests_properties(settings-permission-store PROPERTIES ENVIRONMENT "SHELF_TEST_PRIVATE_BUS=1")
    endif()
    # Settings > Wi-Fi against mock-nm.py on a private stand-in system bus; never the real NetworkManager
    add_executable(tst_wifi tests/tst_wifi.cpp src/wifi.h src/wifi.cpp
                   ${CMAKE_SOURCE_DIR}/shell/backend/wifijoin.h ${CMAKE_SOURCE_DIR}/shell/backend/wifijoin.cpp
                   ${CMAKE_SOURCE_DIR}/shell/backend/bluetooth.h ${CMAKE_SOURCE_DIR}/shell/backend/bluetooth.cpp)
    target_include_directories(tst_wifi PRIVATE src ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shell/tests)
    set_target_properties(tst_wifi PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_wifi PRIVATE Qt6::Test Qt6::Qml Qt6::DBus)
    add_test(NAME settings-wifi COMMAND ${CMAKE_SOURCE_DIR}/tools/dev/netmock/private-system-bus.sh $<TARGET_FILE:tst_wifi>)
    set_tests_properties(settings-wifi PROPERTIES ENVIRONMENT "NETMOCK_DIR=${CMAKE_SOURCE_DIR}/tools/dev/netmock" TIMEOUT 90)
    # VPN: importing and switching, against mock-nm.py's VPNs
    add_executable(tst_vpn tests/tst_vpn.cpp src/vpn.h src/vpn.cpp src/wireguardfile.h src/wireguardfile.cpp src/commandrunner.h src/commandrunner.cpp)
    target_include_directories(tst_vpn PRIVATE src ${CMAKE_SOURCE_DIR}/shell/tests)
    set_target_properties(tst_vpn PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_vpn PRIVATE Qt6::Test Qt6::Qml Qt6::DBus)
    add_test(NAME settings-vpn COMMAND ${CMAKE_SOURCE_DIR}/tools/dev/netmock/private-system-bus.sh $<TARGET_FILE:tst_vpn>)
    set_tests_properties(settings-vpn PROPERTIES ENVIRONMENT "NETMOCK_DIR=${CMAKE_SOURCE_DIR}/tools/dev/netmock;NETMOCK_VPN=1" TIMEOUT 60)
    # network time against mock-timedate.py
    add_executable(tst_networktime tests/tst_networktime.cpp src/networktime.h src/networktime.cpp)
    target_include_directories(tst_networktime PRIVATE src ${CMAKE_SOURCE_DIR}/shell/tests)
    set_target_properties(tst_networktime PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_networktime PRIVATE Qt6::Test Qt6::Qml Qt6::DBus)
    add_test(NAME settings-networktime COMMAND ${CMAKE_SOURCE_DIR}/tools/dev/netmock/private-system-bus.sh $<TARGET_FILE:tst_networktime>)
    set_tests_properties(settings-networktime PROPERTIES ENVIRONMENT "NETMOCK_DIR=${CMAKE_SOURCE_DIR}/tools/dev/netmock" TIMEOUT 60)
    # battery history against mock-upower.py
    add_executable(tst_batteryhistory tests/tst_batteryhistory.cpp src/batteryhistory.h src/batteryhistory.cpp)
    target_include_directories(tst_batteryhistory PRIVATE src ${CMAKE_SOURCE_DIR}/shell/tests)
    set_target_properties(tst_batteryhistory PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_batteryhistory PRIVATE Qt6::Test Qt6::Qml Qt6::DBus)
    add_test(NAME settings-batteryhistory COMMAND ${CMAKE_SOURCE_DIR}/tools/dev/netmock/private-system-bus.sh $<TARGET_FILE:tst_batteryhistory>)
    set_tests_properties(settings-batteryhistory PROPERTIES ENVIRONMENT "NETMOCK_DIR=${CMAKE_SOURCE_DIR}/tools/dev/netmock" TIMEOUT 60)
    # Users & Groups against mock-accounts.py, never the real AccountsService
    add_executable(tst_users tests/tst_users.cpp src/users.h src/users.cpp src/secret.h src/secret.cpp src/secretinput.h src/secretinput.cpp
                   ${CMAKE_SOURCE_DIR}/shell/backend/userpicture.h ${CMAKE_SOURCE_DIR}/shell/backend/userpicture.cpp)
    target_include_directories(tst_users PRIVATE src ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shell/tests)
    set_target_properties(tst_users PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_users PRIVATE Qt6::Test Qt6::Qml Qt6::Gui Qt6::Quick Qt6::DBus crypt)
    add_test(NAME settings-users COMMAND ${CMAKE_SOURCE_DIR}/tools/dev/netmock/private-system-bus.sh $<TARGET_FILE:tst_users>)
    set_tests_properties(settings-users PROPERTIES ENVIRONMENT "NETMOCK_DIR=${CMAKE_SOURCE_DIR}/tools/dev/netmock;QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
    # every pane and sub-pane, dark and light, with and without a mouse+touchpad fixture: zero QML warnings
    add_test(NAME settings-qml-smoke COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/settings-smoke.sh
             $<TARGET_FILE:shelf-settings> ${CMAKE_CURRENT_SOURCE_DIR}/tests/input-fixture.json
             ${CMAKE_CURRENT_SOURCE_DIR}/tests/fake-tools)
    # no session bus: a stray real D-Bus call would fail instead of reaching the owner's KWin/portal
    set_tests_properties(settings-backends PROPERTIES ENVIRONMENT "DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent;DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent")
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
