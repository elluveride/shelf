find_package(LayerShellQt 6.0 REQUIRED)

qt_add_executable(shelf-shell main.cpp)
find_package(KF6GuiAddons REQUIRED)   # KSystemClipboard: Spotlight's clipboard history
set_source_files_properties(spotlight/SystemActions.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
# System Settings' pane table, for Spotlight's results (one source: the Settings app's own)
set_source_files_properties(../apps/settings/qml/Panes.js PROPERTIES QT_RESOURCE_ALIAS spotlight/SettingsPanes.js)
set_source_files_properties(../apps/settings/qml/SearchIndex.js PROPERTIES QT_RESOURCE_ALIAS spotlight/SettingsIndex.js)
# the Jarvis app's rich card, with System Settings' switch, for Spotlight's answer card
set_source_files_properties(../apps/jarvis/qml/JarvisCard.qml PROPERTIES QT_RESOURCE_ALIAS spotlight/JarvisCard.qml)
foreach(f Switch FocusRing)
    set_source_files_properties(../apps/settings/qml/controls/${f}.qml PROPERTIES QT_RESOURCE_ALIAS spotlight/${f}.qml)
endforeach()
qt_add_qml_module(shelf-shell
    URI ShelfShell
    VERSION 1.0
    SOURCES
        backend/apps.h backend/apps.cpp
        backend/appinfo.h backend/appinfo.cpp
        ${CMAKE_SOURCE_DIR}/shelfkit/src/windowshadow.h ${CMAKE_SOURCE_DIR}/shelfkit/src/windowshadow.cpp
        backend/shellstate.h backend/shellstate.cpp
        backend/notifications.h backend/notifications.cpp
        backend/windows.h backend/windows.cpp
        backend/windoworder.h backend/windoworder.cpp backend/gesturesettle.h
        backend/mainscreen.h backend/mainscreen.cpp
        backend/screenmodel.h backend/screenmodel.cpp
        backend/appmenu.h backend/appmenu.cpp
        backend/menukind.h backend/menukind.cpp
        backend/screenshots.h backend/screenshots.cpp
        ${CMAKE_SOURCE_DIR}/apps/common/safesave.h ${CMAKE_SOURCE_DIR}/apps/common/safesave.cpp
        ${CMAKE_SOURCE_DIR}/apps/common/undolink.h ${CMAKE_SOURCE_DIR}/apps/common/undolink.cpp
        backend/settings.h backend/settings.cpp backend/filesaver.h backend/inifile.h
        backend/soundplayer.h backend/soundplayer.cpp
        backend/folderstack.h backend/folderstack.cpp
        backend/cclayout.h backend/cclayout.cpp
        backend/widgets.h backend/widgets.cpp
        backend/calendarevents.h backend/calendarevents.cpp
        backend/weather.h backend/weather.cpp
        backend/startup.h backend/startguard.h backend/kwinwatch.h backend/kwinwatch.cpp backend/launch.h backend/prewarm.h backend/prewarm.cpp
        backend/widgetsources.h backend/widgetsources.cpp
        backend/jarvis.h backend/jarvis.cpp
        backend/worldclock.h backend/worldclock.cpp
        backend/nowplaying.h backend/nowplaying.cpp
        backend/musiclink.h backend/musiclink.cpp backend/songbanner.h backend/songbanner.cpp
        backend/recentitems.h backend/recentitems.cpp
        backend/inputsources.h backend/inputsources.cpp backend/keylayouts.h backend/keylayouts.cpp
        backend/systemnotices.h backend/systemnotices.cpp backend/diskspace.h backend/diskspace.cpp backend/backgrounditems.h backend/backgrounditems.cpp
        backend/docklayout.h backend/docklayout.cpp
        backend/windowthumbs.h backend/windowthumbs.cpp backend/windowshot.h backend/windowshot.cpp
        backend/portalsettings.h backend/portalsettings.cpp
        backend/keysender.h backend/keysender.cpp backend/keychord.h backend/keychord.cpp
        backend/brightness.h backend/brightness.cpp
        backend/filesearch.h backend/filesearch.cpp
        backend/dictionary.h backend/dictionary.cpp
        backend/emojistore.h backend/emojistore.cpp backend/emojipicker.h backend/emojipicker.cpp backend/emojiwindows.h backend/emojiwindows.cpp
        backend/filepreview.h backend/filepreview.cpp ../apps/quicklook/src/previewinfo.h ../apps/quicklook/src/previewinfo.cpp
        backend/controldetails.h backend/controldetails.cpp
        backend/wifijoin.h backend/wifijoin.cpp
        backend/bluetooth.h backend/bluetooth.cpp
        backend/clipboardhistory.h backend/clipboardhistory.cpp backend/phoneclipboard.h backend/phoneclipboard.cpp
        ${CMAKE_SOURCE_DIR}/apps/common/phonestate.h ${CMAKE_SOURCE_DIR}/apps/common/phonestate.cpp
        backend/statusitems.h backend/statusitems.cpp
        backend/launcherentries.h backend/launcherentries.cpp
        backend/desktopfiles.h backend/desktopfiles.cpp
        backend/surfacememory.h backend/surfacememory.cpp
        backend/sharedfonts.h backend/sharedfonts.cpp backend/glcontexts.h backend/glcontexts.cpp
        backend/wallpaperprovider.h backend/wallpaperprovider.cpp
        backend/livewallpaper.h backend/livewallpaper.cpp
        backend/displaywake.h backend/displaywake.cpp backend/displaylink.h backend/displaylink.cpp
        backend/speech.h backend/speech.cpp backend/hovertext.h backend/hovertext.cpp backend/spaces.h backend/spaces.cpp
        backend/minuteclock.h backend/minuteclock.cpp
        backend/nightlight.h backend/nightlight.cpp backend/screenshare.h backend/screenshare.cpp backend/nightuntil.h
        backend/wakewatch.h backend/sleepreport.h
        backend/clockhands.h backend/clockhands.cpp
        backend/seenarea.h backend/seenarea.cpp
        backend/glasslink.h backend/glasslink.cpp
        backend/lockfeed.h backend/lockfeed.cpp
        backend/userswitch.h backend/userswitch.cpp
        backend/alerts.h backend/alerts.cpp
        backend/appremover.h backend/appremover.cpp
        ${CMAKE_SOURCE_DIR}/apps/common/packagekit.h ${CMAKE_SOURCE_DIR}/apps/common/packagekit.cpp
        backend/recording.h
    QML_FILES
        Main.qml OnDemand.qml PanelMotion.qml FirstFrame.qml HoverIntent.qml
        desktop/Desktop.qml desktop/WidgetCard.qml desktop/CalendarWidget.qml desktop/WeatherWidget.qml
        desktop/ClockWidget.qml desktop/SystemWidget.qml desktop/RemoveBadge.qml desktop/WidgetGallery.qml
        desktop/BatteriesWidget.qml desktop/NotesWidget.qml desktop/PhotosWidget.qml
        desktop/WidgetEditor.qml desktop/AnalogClock.qml desktop/WorldClockWidget.qml desktop/NowPlayingWidget.qml desktop/AlbumArt.qml
        desktop/Widgets.js desktop/DesktopIcons.qml desktop/DesktopLayout.js
        menubar/MenuBar.qml menubar/MenuTitle.qml menubar/StatusButton.qml menubar/StatusItem.qml menubar/BatteryGlyph.qml
        menubar/MenuPopup.qml menubar/MenuPanel.qml menubar/Menus.js menubar/FullScreenBar.qml menubar/BarOrder.js menubar/Overflow.js menubar/ClockFormat.js menubar/DragGhost.qml
        windows/TileMenu.qml windows/TileGlyph.qml
        dock/Dock.qml dock/DockItem.qml dock/FileIcon.qml dock/StackPile.qml dock/StackPopup.qml dock/DockSeparator.qml dock/DockExtras.qml
        spotlight/Spotlight.qml spotlight/SearchPill.qml spotlight/GlassPanel.qml spotlight/Calculator.js
        spotlight/Conversions.js spotlight/AnswerCard.qml spotlight/GrowPanel.qml spotlight/FilePreviewPane.qml spotlight/DefinitionCard.qml
        spotlight/Actions.js spotlight/SystemActions.qml ../apps/settings/qml/Panes.js ../apps/settings/qml/SearchIndex.js
        ../apps/jarvis/qml/JarvisCard.qml ../apps/settings/qml/controls/Switch.qml ../apps/settings/qml/controls/FocusRing.qml
        voice/VoicePill.qml jarvis/WritePanel.qml emoji/EmojiPanel.qml
        controlcenter/ControlCenter.qml controlcenter/CCTile.qml controlcenter/CCWide.qml
        controlcenter/CCCircle.qml controlcenter/CCSlider.qml controlcenter/NowPlaying.qml controlcenter/NowPlayingDetail.qml controlcenter/PlayerProgress.qml
        controlcenter/CCControl.qml controlcenter/CCGallery.qml controlcenter/CCDetail.qml controlcenter/WifiPasswordForm.qml
        notifications/NotificationCard.qml notifications/Banners.qml notifications/NotificationCenter.qml
        notifications/NotificationGroup.qml notifications/ClearButton.qml notifications/HeaderText.qml
        hud/Hud.qml
        switcher/Switcher.qml
        apps/AppsView.qml apps/AppCell.qml apps/AppRow.qml
        screenshot/RegionSelector.qml screenshot/Thumbnail.qml
        session/SessionDialog.qml session/ShellAlert.qml session/ForceQuit.qml
        about/AboutPanel.qml
        accessibility/HoverTextPanel.qml desktop/SpacePicture.qml
        music/MusicApp.qml music/MiniPlayer.qml
)
# --demo Weather data (a recorded Open-Meteo response; WeatherService::useDemoData)
set_source_files_properties(tests/data/open-meteo-forecast-phoenix.json PROPERTIES QT_RESOURCE_ALIAS weather-demo.json)
qt_add_resources(shelf-shell weather_demo PREFIX /shelf FILES tests/data/open-meteo-forecast-phoenix.json)
target_link_libraries(shelf-shell PRIVATE KF6::GuiAddons)
# sharedfonts.cpp and glcontexts.cpp stand in front of these two: the libraries Qt uses must find them in the executable
find_package(Freetype REQUIRED)
find_package(Fontconfig REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(EGL REQUIRED IMPORTED_TARGET egl)
pkg_check_modules(XKB REQUIRED IMPORTED_TARGET xkbcommon)   # which layouts can type a password (keylayouts.cpp)
pkg_check_modules(SOUNDS REQUIRED IMPORTED_TARGET libpipewire-0.3 sndfile)   # soundplayer.cpp
target_link_libraries(shelf-shell PRIVATE Freetype::Freetype Fontconfig::Fontconfig PkgConfig::EGL PkgConfig::XKB PkgConfig::SOUNDS ${CMAKE_DL_LIBS})
target_link_options(shelf-shell PRIVATE LINKER:--export-dynamic-symbol=FT_New_Face LINKER:--export-dynamic-symbol=FT_Init_FreeType
    LINKER:--export-dynamic-symbol=eglCreateContext)
enable_language(C)   # wayland-scanner's private-code is C
find_package(Qt6 REQUIRED COMPONENTS WaylandClient WaylandClientPrivate)
find_package(PlasmaWaylandProtocols REQUIRED)
pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
qt6_generate_wayland_protocol_client_sources(shelf-shell
    FILES ${WAYLAND_PROTOCOLS_DIR}/staging/ext-idle-notify/ext-idle-notify-v1.xml ${PLASMA_WAYLAND_PROTOCOLS_DIR}/plasma-window-management.xml ${PLASMA_WAYLAND_PROTOCOLS_DIR}/fake-input.xml)
find_package(KF6GlobalAccel REQUIRED)
find_package(KF6WindowSystem REQUIRED)
find_package(KF6Screen REQUIRED)
find_package(KF6Config REQUIRED)   # ksmserverrc: the session alert's "Reopen windows" check box
find_package(Qt6 REQUIRED COMPONENTS Network)
target_include_directories(shelf-shell PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/backend ${CMAKE_SOURCE_DIR}/shelfkit/src ${CMAKE_SOURCE_DIR}/apps/common)
target_link_libraries(shelf-shell PRIVATE Qt6::Quick Qt6::Qml Qt6::DBus Qt6::Network LayerShellQt::Interface shelfkit Qt6::WaylandClient Qt6::WaylandClientPrivate
                      KF6::GlobalAccel KF6::WindowSystem KF6::Screen KF6::ScreenDpms KF6::ConfigCore)
target_compile_definitions(shelf-shell PRIVATE SHELF_VERSION="${PROJECT_VERSION}" SHELF_ABOUT_SHADOW)
# libshelfkit exports PROTECTED symbols (Qt reduce-relocations); consumers must not use direct extern access
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(shelf-shell PRIVATE -mno-direct-extern-access)
endif()
install(TARGETS shelf-shell ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
# app id for the XDG portal (QGuiApplication::desktopFileName); without it every start logs "App info not found"
install(FILES org.shelf.shell.desktop DESTINATION ${KDE_INSTALL_APPDIR})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_apps tests/tst_apps.cpp backend/apps.cpp)
    add_executable(tst_sharedfonts tests/tst_sharedfonts.cpp backend/sharedfonts.cpp)
    target_include_directories(tst_sharedfonts PRIVATE backend)
    set_target_properties(tst_sharedfonts PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_sharedfonts PRIVATE Qt6::Test Freetype::Freetype ${CMAKE_DL_LIBS})
    add_test(NAME shell-sharedfonts COMMAND tst_sharedfonts)
    set_target_properties(tst_sharedfonts PROPERTIES ENABLE_EXPORTS ON)
    add_test(NAME shell-sharedfonts-off COMMAND tst_sharedfonts switchedOff)
    set_tests_properties(shell-sharedfonts-off PROPERTIES ENVIRONMENT "SHELF_MEMORY_SAVERS=0")
    add_library(fake-egl SHARED tests/fake-egl.c)
    set_target_properties(fake-egl PROPERTIES LINKER_LANGUAGE C C_VISIBILITY_PRESET default)
    add_executable(tst_glcontexts tests/tst_glcontexts.cpp backend/glcontexts.h backend/glcontexts.cpp)
    target_include_directories(tst_glcontexts PRIVATE backend)
    set_target_properties(tst_glcontexts PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_glcontexts PRIVATE Qt6::Test fake-egl ${CMAKE_DL_LIBS})
    add_test(NAME shell-glcontexts COMMAND tst_glcontexts)
    add_test(NAME shell-glcontexts-off COMMAND tst_glcontexts)
    set_tests_properties(shell-glcontexts-off PROPERTIES ENVIRONMENT "SHELF_MEMORY_SAVERS=0")
    # without these in its dynamic symbols the shell quietly needs 80 MB more
    add_test(NAME shell-own-symbols COMMAND sh -c "nm -D --defined-only $<TARGET_FILE:shelf-shell> | grep -cE ' T (FT_New_Face|FT_Init_FreeType|eglCreateContext)$' | grep -qx 3")
    add_executable(tst_controldetails tests/tst_controldetails.cpp backend/controldetails.cpp backend/wifijoin.cpp
                   backend/bluetooth.cpp)
    target_include_directories(tst_controldetails PRIVATE backend ${SHELF_GEN_DIR}/cpp)
    add_dependencies(tst_controldetails shelf_tokens)
    set_target_properties(tst_controldetails PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_controldetails PRIVATE Qt6::Test Qt6::Qml Qt6::DBus)
    add_test(NAME shell-controldetails COMMAND tst_controldetails)
    # Wi-Fi join (NetworkManager) and Bluetooth (BlueZ) against python mocks on a private bus that stands in for
    # the system bus (DBUS_SYSTEM_BUS_ADDRESS); the owner's real NetworkManager / bluetoothd are never called
    add_executable(tst_netmock tests/tst_netmock.cpp backend/wifijoin.cpp backend/bluetooth.cpp)
    target_include_directories(tst_netmock PRIVATE backend)
    set_target_properties(tst_netmock PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_netmock PRIVATE Qt6::Test Qt6::Qml Qt6::DBus)
    add_test(NAME shell-netmock COMMAND ${CMAKE_SOURCE_DIR}/tools/dev/netmock/private-system-bus.sh
             $<TARGET_FILE:tst_netmock>)
    set_tests_properties(shell-netmock PROPERTIES ENVIRONMENT "NETMOCK_DIR=${CMAKE_SOURCE_DIR}/tools/dev/netmock"
                         TIMEOUT 90)
    add_executable(tst_appinfo tests/tst_appinfo.cpp backend/appinfo.h backend/appinfo.cpp backend/apps.h backend/apps.cpp)
    target_include_directories(tst_appinfo PRIVATE backend)
    set_target_properties(tst_appinfo PROPERTIES AUTOMOC ON)
    target_compile_definitions(tst_appinfo PRIVATE SHELF_VERSION="${PROJECT_VERSION}")
    target_link_libraries(tst_appinfo PRIVATE shelfkit Qt6::Test Qt6::Qml Qt6::Quick KF6::WindowSystem)
    add_test(NAME shell-appinfo COMMAND tst_appinfo)
    set_tests_properties(shell-appinfo PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(tst_filesearch tests/tst_filesearch.cpp backend/filesearch.cpp ../apps/quicklook/src/previewinfo.cpp)
    target_include_directories(tst_filesearch PRIVATE backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
    set_target_properties(tst_filesearch PROPERTIES AUTOMOC ON)
    target_include_directories(tst_filesearch PRIVATE ${SHELF_GEN_DIR}/cpp)
    add_dependencies(tst_filesearch shelf_tokens)
    target_link_libraries(tst_filesearch PRIVATE shelfkit Qt6::Test Qt6::Qml Qt6::Gui)
    add_test(NAME shell-filesearch COMMAND tst_filesearch)
    add_executable(tst_filepreview tests/tst_filepreview.cpp backend/filepreview.cpp ../apps/quicklook/src/previewinfo.cpp)
    target_include_directories(tst_filepreview PRIVATE backend ${CMAKE_SOURCE_DIR}/shelfkit/src ${SHELF_GEN_DIR}/cpp)
    set_target_properties(tst_filepreview PROPERTIES AUTOMOC ON)
    add_dependencies(tst_filepreview shelf_tokens)
    target_link_libraries(tst_filepreview PRIVATE shelfkit Qt6::Test Qt6::Qml Qt6::Quick)
    add_test(NAME shell-filepreview COMMAND tst_filepreview)
    set_tests_properties(shell-filepreview PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(tst_phoneshell tests/tst_phoneshell.cpp backend/phoneclipboard.cpp backend/clipboardhistory.cpp ${CMAKE_SOURCE_DIR}/apps/common/phonestate.cpp)
    target_include_directories(tst_phoneshell PRIVATE backend ${CMAKE_SOURCE_DIR}/apps/common ${SHELF_GEN_DIR}/cpp)
    add_dependencies(tst_phoneshell shelf_tokens)
    set_target_properties(tst_phoneshell PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_phoneshell PRIVATE Qt6::Test Qt6::Qml Qt6::Gui Qt6::DBus KF6::GuiAddons)
    add_test(NAME shell-phone COMMAND tst_phoneshell)
    set_tests_properties(shell-phone PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent")
    add_executable(tst_clipboardhistory tests/tst_clipboardhistory.cpp backend/clipboardhistory.cpp)
    target_include_directories(tst_clipboardhistory PRIVATE backend ${SHELF_GEN_DIR}/cpp)
    add_dependencies(tst_clipboardhistory shelf_tokens)
    set_target_properties(tst_clipboardhistory PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_clipboardhistory PRIVATE Qt6::Test Qt6::Qml Qt6::Gui KF6::GuiAddons)
    add_test(NAME shell-clipboardhistory COMMAND tst_clipboardhistory)
    set_tests_properties(shell-clipboardhistory PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(tst_desktopfiles tests/tst_desktopfiles.cpp backend/desktopfiles.cpp backend/alerts.cpp
                   ${CMAKE_SOURCE_DIR}/apps/common/undolink.h ${CMAKE_SOURCE_DIR}/apps/common/undolink.cpp)
    target_include_directories(tst_desktopfiles PRIVATE backend ${CMAKE_SOURCE_DIR}/apps/common)
    set_target_properties(tst_desktopfiles PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_desktopfiles PRIVATE Qt6::Test Qt6::Qml Qt6::Gui Qt6::DBus)
    add_test(NAME shell-desktopfiles COMMAND tst_desktopfiles)   # its temp dir (and Trash) is in the build tree: one volume
    add_executable(tst_appremover tests/tst_appremover.cpp backend/appremover.cpp backend/alerts.cpp
                   ${CMAKE_SOURCE_DIR}/apps/common/packagekit.h ${CMAKE_SOURCE_DIR}/apps/common/packagekit.cpp)
    target_include_directories(tst_appremover PRIVATE backend ${CMAKE_SOURCE_DIR}/apps/common)
    set_target_properties(tst_appremover PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_appremover PRIVATE Qt6::Test Qt6::Qml Qt6::DBus)
    add_test(NAME shell-appremover COMMAND tst_appremover)
    # Switch User: a private system bus with mock-accounts.py (logind, SDDM) and a session bus with the test's own screen locker
    add_executable(tst_userswitch tests/tst_userswitch.cpp backend/userswitch.h backend/userswitch.cpp)
    target_include_directories(tst_userswitch PRIVATE backend tests)
    set_target_properties(tst_userswitch PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_userswitch PRIVATE Qt6::Test Qt6::Qml Qt6::DBus)
    add_test(NAME shell-userswitch COMMAND ${CMAKE_SOURCE_DIR}/tools/dev/netmock/private-system-bus.sh $<TARGET_FILE:tst_userswitch>)
    set_tests_properties(shell-userswitch PROPERTIES ENVIRONMENT "NETMOCK_DIR=${CMAKE_SOURCE_DIR}/tools/dev/netmock" TIMEOUT 60)
    add_executable(tst_dictionary tests/tst_dictionary.cpp backend/dictionary.cpp)
    target_include_directories(tst_dictionary PRIVATE backend)
    set_target_properties(tst_dictionary PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_dictionary PRIVATE Qt6::Test Qt6::Qml)
    target_compile_definitions(tst_dictionary PRIVATE SHELF_DICT="${CMAKE_BINARY_DIR}/generated/dictionary/english.dict")
    add_dependencies(tst_dictionary shelf_dictionary)
    add_test(NAME shell-dictionary COMMAND tst_dictionary)
    add_executable(tst_emoji tests/tst_emoji.cpp backend/emojistore.h backend/emojistore.cpp backend/emojipicker.h backend/emojipicker.cpp)
    target_include_directories(tst_emoji PRIVATE backend ${SHELF_GEN_DIR}/cpp ${CMAKE_SOURCE_DIR}/shelfkit/src)
    set_target_properties(tst_emoji PROPERTIES AUTOMOC ON)
    target_compile_definitions(tst_emoji PRIVATE EMOJI_FILE="${CMAKE_SOURCE_DIR}/data/emoji/emoji.tsv")
    target_link_libraries(tst_emoji PRIVATE shelfkit Qt6::Test Qt6::Qml Qt6::Quick Qt6::DBus KF6::GuiAddons Fontconfig::Fontconfig)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_emoji PRIVATE -mno-direct-extern-access)
    endif()
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/emoji-test)
    add_test(NAME shell-emoji COMMAND ${CMAKE_COMMAND} -E env -- sh -c "rm -rf config && exec $<TARGET_FILE:tst_emoji>" WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/emoji-test)
    set_tests_properties(shell-emoji PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;LC_ALL=C.UTF-8;DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/emoji-test/config")
    add_executable(tst_brightness tests/tst_brightness.cpp backend/brightness.cpp)
    target_include_directories(tst_brightness PRIVATE backend)
    set_target_properties(tst_brightness PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_brightness PRIVATE Qt6::Test)
    add_test(NAME shell-brightness COMMAND tst_brightness)
    add_executable(tst_keychord tests/tst_keychord.cpp backend/keychord.cpp)
    target_include_directories(tst_keychord PRIVATE backend)
    set_target_properties(tst_keychord PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_keychord PRIVATE Qt6::Test)
    add_test(NAME shell-keychord COMMAND tst_keychord)
    add_executable(tst_prewarm tests/tst_prewarm.cpp backend/prewarm.cpp)
    set_target_properties(tst_prewarm PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_prewarm PRIVATE Qt6::Test Fontconfig::Fontconfig PkgConfig::EGL)
    add_test(NAME shell-prewarm COMMAND tst_prewarm)

    add_executable(tst_nightlight tests/tst_nightlight.cpp backend/nightlight.h backend/nightlight.cpp)
    target_include_directories(tst_nightlight PRIVATE backend)
    set_target_properties(tst_nightlight PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_nightlight PRIVATE Qt6::Test Qt6::Qml Qt6::DBus KF6::ConfigCore)
    add_test(NAME shell-nightlight COMMAND tst_nightlight)
    qt_add_executable(tst_wakewatch tests/tst_wakewatch.cpp backend/wakewatch.h)
    target_include_directories(tst_wakewatch PRIVATE backend)
    target_link_libraries(tst_wakewatch PRIVATE Qt6::Core Qt6::DBus Qt6::Test)
    add_test(NAME shell-wakewatch COMMAND ${CMAKE_SOURCE_DIR}/tools/dev/netmock/private-system-bus.sh $<TARGET_FILE:tst_wakewatch>)
    qt_add_executable(tst_sleepreport tests/tst_sleepreport.cpp backend/sleepreport.h)
    target_include_directories(tst_sleepreport PRIVATE backend)
    target_link_libraries(tst_sleepreport PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME shell-sleepreport COMMAND tst_sleepreport)
    qt_add_executable(tst_startup tests/tst_startup.cpp backend/kwinwatch.h backend/kwinwatch.cpp backend/startguard.h backend/launch.h backend/startup.h)
    target_include_directories(tst_startup PRIVATE backend)
    target_link_libraries(tst_startup PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME shell-startup COMMAND tst_startup)
    qt_add_executable(tst_hardware tests/tst_hardware.cpp backend/hardware.h)
    target_include_directories(tst_hardware PRIVATE backend)
    target_link_libraries(tst_hardware PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME shell-hardware COMMAND tst_hardware)
    qt_add_executable(tst_portalsettings tests/tst_portalsettings.cpp backend/portalsettings.h backend/portalsettings.cpp)
    target_include_directories(tst_portalsettings PRIVATE backend)
    target_link_libraries(tst_portalsettings PRIVATE Qt6::Core Qt6::DBus Qt6::Test)
    add_test(NAME shell-portalsettings COMMAND tst_portalsettings)
    qt_add_executable(tst_minuteclock tests/tst_minuteclock.cpp backend/minuteclock.h backend/minuteclock.cpp)
    target_link_libraries(tst_minuteclock PRIVATE Qt6::Core Qt6::Qml Qt6::Test)
    add_test(NAME shell-minuteclock COMMAND tst_minuteclock)
    # the same program with a wall clock of its own that can be set (tools/dev/clockshim)
    add_library(clockshim MODULE ${CMAKE_SOURCE_DIR}/tools/dev/clockshim/clockshim.c)
    set_target_properties(clockshim PROPERTIES PREFIX "" AUTOMOC OFF C_VISIBILITY_PRESET default)
    target_link_libraries(clockshim PRIVATE ${CMAKE_DL_LIBS})
    add_test(NAME shell-clockwatch COMMAND tst_minuteclock clockSet clockSetAgainAndAgain)
    set_tests_properties(shell-clockwatch PROPERTIES
        ENVIRONMENT "LD_PRELOAD=$<TARGET_FILE:clockshim>;CLOCKSHIM=${CMAKE_CURRENT_BINARY_DIR}/clockshim.offset")
    add_executable(tst_appmenu tests/tst_appmenu.cpp backend/appmenu.cpp backend/menukind.cpp backend/keychord.cpp)
    target_include_directories(tst_appmenu PRIVATE backend)
    target_compile_definitions(tst_appmenu PRIVATE SHELF_MENUS_JS="${CMAKE_CURRENT_SOURCE_DIR}/menubar/Menus.js")
    set_target_properties(tst_appmenu PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_appmenu PRIVATE Qt6::Test Qt6::Qml Qt6::DBus)
    add_test(NAME shell-appmenu COMMAND tst_appmenu)
    add_executable(tst_screenshots tests/tst_screenshots.cpp backend/screenshots.cpp ${CMAKE_SOURCE_DIR}/apps/common/safesave.h ${CMAKE_SOURCE_DIR}/apps/common/safesave.cpp)
    target_include_directories(tst_screenshots PRIVATE backend ${CMAKE_SOURCE_DIR}/apps/common)
    set_target_properties(tst_screenshots PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_screenshots PRIVATE Qt6::Test Qt6::Qml Qt6::Gui Qt6::DBus)
    add_test(NAME shell-screenshots COMMAND tst_screenshots)
    add_executable(tst_panelmotion tests/tst_panelmotion.cpp)
    target_compile_definitions(tst_panelmotion PRIVATE SHELL_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_include_directories(tst_panelmotion PRIVATE ${CMAKE_SOURCE_DIR}/shelfkit/src)
    set_target_properties(tst_panelmotion PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_panelmotion PRIVATE Qt6::Test Qt6::Quick shelfkit)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_panelmotion PRIVATE -mno-direct-extern-access)
    endif()
    add_test(NAME shell-panelmotion COMMAND tst_panelmotion)
    set_tests_properties(shell-panelmotion PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(tst_writesource tests/tst_writesource.cpp backend/jarvis.cpp)
    target_include_directories(tst_writesource PRIVATE backend ${SHELF_GEN_DIR}/cpp)
    add_dependencies(tst_writesource shelf_tokens)
    set_target_properties(tst_writesource PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_writesource PRIVATE Qt6::Test Qt6::Qml Qt6::Gui Qt6::DBus)
    # on a bus of its own that starts nothing: the developer's Jarvis must not be asked
    add_test(NAME shell-writesource COMMAND dbus-run-session --config-file=${CMAKE_SOURCE_DIR}/tools/dev/bare-bus.conf -- env SHELF_PRIVATE_BUS=1 $<TARGET_FILE:tst_writesource>)
    set_tests_properties(shell-writesource PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(tst_filesaver tests/tst_filesaver.cpp backend/filesaver.h backend/inifile.h)
    target_include_directories(tst_filesaver PRIVATE backend)
    set_target_properties(tst_filesaver PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_filesaver PRIVATE Qt6::Test)
    set_target_properties(tst_filesaver PROPERTIES ENABLE_EXPORTS ON)   # its slow fdatasync
    add_test(NAME shell-filesaver COMMAND tst_filesaver)
    add_executable(tst_settings tests/tst_settings.cpp backend/settings.cpp)
    target_include_directories(tst_settings PRIVATE backend)
    set_target_properties(tst_settings PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_settings PRIVATE Qt6::Test Qt6::Qml)
    add_test(NAME shell-settings COMMAND tst_settings)
    # stand-ins for orca and spd-say: no sound
    add_executable(tst_speech tests/tst_speech.cpp backend/speech.h backend/speech.cpp)
    target_include_directories(tst_speech PRIVATE backend)
    set_target_properties(tst_speech PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_speech PRIVATE Qt6::Test Qt6::DBus)
    add_test(NAME shell-speech COMMAND tst_speech)
    add_executable(tst_docklayout tests/tst_docklayout.cpp backend/docklayout.cpp)
    target_include_directories(tst_docklayout PRIVATE backend)
    set_target_properties(tst_docklayout PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_docklayout PRIVATE Qt6::Test Qt6::Qml)
    add_test(NAME shell-docklayout COMMAND tst_docklayout)
    add_executable(tst_windoworder tests/tst_windoworder.cpp backend/windoworder.cpp)
    target_include_directories(tst_windoworder PRIVATE backend)
    set_target_properties(tst_windoworder PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_windoworder PRIVATE Qt6::Test)
    add_test(NAME shell-windoworder COMMAND tst_windoworder)
    add_executable(tst_notifications tests/tst_notifications.cpp backend/displaywake.h backend/displaywake.cpp backend/notifications.cpp backend/settings.cpp backend/screenshare.h backend/screenshare.cpp)
    target_include_directories(tst_notifications PRIVATE backend)
    set_target_properties(tst_notifications PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_notifications PRIVATE PkgConfig::SOUNDS Qt6::Test Qt6::Qml Qt6::Gui Qt6::DBus)
    add_test(NAME shell-notifications COMMAND tst_notifications)
    # no session bus: the model must never register org.freedesktop.Notifications on the developer's bus
    set_tests_properties(shell-notifications PROPERTIES ENVIRONMENT "DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent;XDG_CACHE_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-cache")
    add_executable(tst_folderstack tests/tst_folderstack.cpp backend/folderstack.cpp)
    target_include_directories(tst_folderstack PRIVATE backend)
    set_target_properties(tst_folderstack PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_folderstack PRIVATE Qt6::Test Qt6::Qml Qt6::Gui)
    add_test(NAME shell-folderstack COMMAND tst_folderstack)
    add_executable(tst_livewallpaper tests/tst_livewallpaper.cpp backend/livewallpaper.cpp)
    target_include_directories(tst_livewallpaper PRIVATE backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
    set_target_properties(tst_livewallpaper PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_livewallpaper PRIVATE Qt6::Test Qt6::Qml Qt6::Gui shelfkit)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_livewallpaper PRIVATE -mno-direct-extern-access)
    endif()
    add_test(NAME shell-livewallpaper COMMAND tst_livewallpaper)
    set_tests_properties(shell-livewallpaper PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(tst_cclayout tests/tst_cclayout.cpp backend/cclayout.cpp)
    target_include_directories(tst_cclayout PRIVATE backend)
    target_compile_definitions(tst_cclayout PRIVATE SHELF_CCCONTROL_QML="${CMAKE_CURRENT_SOURCE_DIR}/controlcenter/CCControl.qml")
    set_target_properties(tst_cclayout PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_cclayout PRIVATE Qt6::Test Qt6::Qml)
    add_test(NAME shell-cclayout COMMAND tst_cclayout)
    add_executable(tst_widgets tests/tst_widgets.cpp backend/widgets.cpp)
    target_include_directories(tst_widgets PRIVATE backend)
    set_target_properties(tst_widgets PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_widgets PRIVATE Qt6::Test Qt6::Qml Qt6::DBus)
    add_test(NAME shell-widgets COMMAND tst_widgets)
    add_executable(tst_calendarevents tests/tst_calendarevents.cpp backend/calendarevents.cpp backend/minuteclock.cpp)
    target_include_directories(tst_calendarevents PRIVATE backend)
    set_target_properties(tst_calendarevents PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_calendarevents PRIVATE Qt6::Test Qt6::Qml)
    add_test(NAME shell-calendarevents COMMAND tst_calendarevents)
    add_executable(tst_weather tests/tst_weather.cpp backend/weather.cpp backend/widgetsources.cpp)
    target_include_directories(tst_weather PRIVATE backend)
    set_target_properties(tst_weather PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_weather PRIVATE Qt6::Test Qt6::Qml Qt6::DBus Qt6::Network)
    target_compile_definitions(tst_weather PRIVATE SHELF_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
    add_test(NAME shell-weather COMMAND tst_weather)
    # LANG=C: Celsius, 24 h labels (makepkg's locale)
    add_test(NAME shell-weather-c-locale COMMAND tst_weather)
    set_tests_properties(shell-weather-c-locale PROPERTIES ENVIRONMENT "LANG=C;LC_ALL=C")
    add_executable(tst_worldclock tests/tst_worldclock.cpp backend/worldclock.cpp)
    target_include_directories(tst_worldclock PRIVATE backend)
    set_target_properties(tst_worldclock PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_worldclock PRIVATE Qt6::Test Qt6::Qml)
    add_test(NAME shell-worldclock COMMAND tst_worldclock)
    add_executable(tst_recentitems tests/tst_recentitems.cpp backend/recentitems.cpp)
    target_include_directories(tst_recentitems PRIVATE backend)
    set_target_properties(tst_recentitems PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_recentitems PRIVATE Qt6::Test Qt6::Qml)
    add_test(NAME shell-recentitems COMMAND tst_recentitems)
    # Now Playing against fake MPRIS players (tests/fake-mpris.py, python3-gobject) on a private bus: never the
    # developer's session (the test skips without SHELF_PRIVATE_BUS=1)
    add_executable(tst_nowplaying tests/tst_nowplaying.cpp backend/nowplaying.cpp)
    target_include_directories(tst_nowplaying PRIVATE backend)
    set_target_properties(tst_nowplaying PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_nowplaying PRIVATE Qt6::Test Qt6::Qml Qt6::Gui Qt6::DBus Qt6::Network)
    target_compile_definitions(tst_nowplaying PRIVATE SHELF_FAKE_MPRIS="${CMAKE_CURRENT_SOURCE_DIR}/tests/fake-mpris.py")
    find_program(DBUS_RUN_SESSION dbus-run-session)
    if(DBUS_RUN_SESSION)
        add_test(NAME shell-nowplaying COMMAND ${DBUS_RUN_SESSION} --config-file=${CMAKE_SOURCE_DIR}/tools/dev/bare-bus.conf -- env SHELF_PRIVATE_BUS=1 $<TARGET_FILE:tst_nowplaying>)
    endif()
    add_executable(tst_inputsources tests/tst_inputsources.cpp backend/inputsources.cpp backend/keylayouts.cpp)
    target_include_directories(tst_inputsources PRIVATE backend)
    set_target_properties(tst_inputsources PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_inputsources PRIVATE Qt6::Test Qt6::Qml Qt6::DBus PkgConfig::XKB)
    if(DBUS_RUN_SESSION)
        add_test(NAME shell-inputsources COMMAND ${DBUS_RUN_SESSION} --config-file=${CMAKE_SOURCE_DIR}/tools/dev/bare-bus.conf -- env SHELF_PRIVATE_BUS=1 $<TARGET_FILE:tst_inputsources>)
    endif()
    add_executable(tst_systemnotices tests/tst_systemnotices.cpp backend/systemnotices.cpp backend/diskspace.cpp backend/backgrounditems.cpp backend/notifications.cpp)
    target_include_directories(tst_systemnotices PRIVATE backend)
    set_target_properties(tst_systemnotices PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_systemnotices PRIVATE Qt6::Test Qt6::Qml Qt6::Gui Qt6::DBus)
    target_compile_definitions(tst_systemnotices PRIVATE SHELF_MOCK_UPOWER="${CMAKE_SOURCE_DIR}/tools/dev/netmock/mock-upower.py")
    add_test(NAME shell-systemnotices COMMAND ${CMAKE_SOURCE_DIR}/tools/dev/netmock/private-system-bus.sh $<TARGET_FILE:tst_systemnotices>)
    add_executable(tst_musiclink tests/tst_musiclink.cpp backend/musiclink.cpp backend/songbanner.cpp backend/notifications.cpp backend/nowplaying.cpp)
    target_include_directories(tst_musiclink PRIVATE backend)
    set_target_properties(tst_musiclink PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_musiclink PRIVATE Qt6::Test Qt6::Qml Qt6::Gui Qt6::DBus Qt6::Network)
    target_compile_definitions(tst_musiclink PRIVATE SHELF_FAKE_MPRIS="${CMAKE_CURRENT_SOURCE_DIR}/tests/fake-mpris.py")
    if(DBUS_RUN_SESSION)
        add_test(NAME shell-musiclink COMMAND ${DBUS_RUN_SESSION} --config-file=${CMAKE_SOURCE_DIR}/tools/dev/bare-bus.conf -- env SHELF_PRIVATE_BUS=1
                 timeout -k 5 100 $<TARGET_FILE:tst_musiclink>)   # ctest's own limit ends dbus-run-session and leaves the test running
    endif()
    add_executable(tst_lockfeed tests/tst_lockfeed.cpp backend/lockfeed.cpp backend/userswitch.h backend/userswitch.cpp backend/notifications.cpp backend/nowplaying.cpp)
    target_include_directories(tst_lockfeed PRIVATE backend)
    set_target_properties(tst_lockfeed PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_lockfeed PRIVATE Qt6::Test Qt6::Qml Qt6::Gui Qt6::DBus Qt6::Network)
    target_compile_definitions(tst_lockfeed PRIVATE SHELF_FAKE_MPRIS="${CMAKE_CURRENT_SOURCE_DIR}/tests/fake-mpris.py")
    if(DBUS_RUN_SESSION)
        add_test(NAME shell-lockfeed COMMAND ${DBUS_RUN_SESSION} --config-file=${CMAKE_SOURCE_DIR}/tools/dev/bare-bus.conf -- env SHELF_PRIVATE_BUS=1 $<TARGET_FILE:tst_lockfeed>)
    endif()
    add_executable(tst_statusitems tests/tst_statusitems.cpp backend/statusitems.cpp backend/launcherentries.cpp backend/appmenu.cpp
                   backend/menukind.cpp)
    target_include_directories(tst_statusitems PRIVATE backend)
    set_target_properties(tst_statusitems PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_statusitems PRIVATE shelfkit Qt6::Test Qt6::Qml Qt6::Quick Qt6::DBus)
    target_compile_definitions(tst_statusitems PRIVATE SHELF_FAKE_ITEM="${CMAKE_CURRENT_SOURCE_DIR}/tests/fake-statusitem.py")
    if(DBUS_RUN_SESSION)
        add_test(NAME shell-statusitems COMMAND ${DBUS_RUN_SESSION} --config-file=${CMAKE_SOURCE_DIR}/tools/dev/bare-bus.conf -- env SHELF_PRIVATE_BUS=1 QT_QPA_PLATFORM=offscreen
                 $<TARGET_FILE:tst_statusitems>)
    endif()
    target_include_directories(tst_apps PRIVATE backend)
    set_target_properties(tst_apps PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_apps PRIVATE shelfkit Qt6::Test Qt6::Qml Qt6::Gui KF6::WindowSystem)
    add_test(NAME shell-apps COMMAND tst_apps)
    add_test(NAME shell-qml-smoke COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/qml-smoke.sh $<TARGET_FILE:shelf-shell>)
    if(DBUS_RUN_SESSION)   # one shell per session: a second one steps aside, --replace takes over (private bus)
        add_test(NAME shell-single-instance COMMAND ${DBUS_RUN_SESSION}
                 --config-file=${CMAKE_SOURCE_DIR}/tools/dev/bare-bus.conf -- bash
                 ${CMAKE_CURRENT_SOURCE_DIR}/tests/single-instance.sh $<TARGET_FILE:shelf-shell>)
    endif()
endif()
