# Finder (IDEA.md 6.1): a QML app on ShelfKit, KIO for listing, file operations and thumbnails. The Applications
# folder reuses the shell's AppsModel (shell/backend/apps.cpp, compiled in like shelf-settings compiles the shell's
# ShellSettings, which it also uses to follow Shelf's appearance).
find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 DBus)
find_package(KF6WindowSystem REQUIRED)
find_package(KF6KIO REQUIRED)
find_package(KF6Solid REQUIRED)
find_package(KF6Archive REQUIRED)   # File > Compress, expanding archives
find_package(KF6Service REQUIRED)   # Open With

set(FINDER_QML
    Main FinderWindow Browser Sidebar Toolbar ToolCapsule ToolButton TabBar FileIcon IconView ListModeView ColumnView
    GalleryView PreviewPane PathBar StatusBar ActionMenu GoToFolder ConnectServer GetInfoWindow InfoSection EmptyTrashAlert
    RenameField EmptyState TypeSelect ViewOptions JobAlert
    IconCell FreeIcons SmartFolderSheet HelpWindow GroupedIcons GroupHeader TagDots TagRow RenameItems MultiInfoWindow
)
set(FINDER_QML_FILES)
foreach(f ${FINDER_QML})
    set(file qml/${f}.qml)
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${f}.qml)
    list(APPEND FINDER_QML_FILES ${file})
endforeach()

set(FINDER_CORE_SOURCES
    src/finderutil.h src/finderutil.cpp
    src/finderconfig.h src/finderconfig.cpp
    src/foldermodel.h src/foldermodel.cpp
    src/fileops.h src/fileops.cpp
    src/jobui.h src/jobui.cpp
    src/places.h src/places.cpp
    ${CMAKE_SOURCE_DIR}/apps/common/undolink.h ${CMAKE_SOURCE_DIR}/apps/common/undolink.cpp
    ${CMAKE_SOURCE_DIR}/apps/common/phonestate.h ${CMAKE_SOURCE_DIR}/apps/common/phonestate.cpp
    ${CMAKE_SOURCE_DIR}/shell/backend/apps.h ${CMAKE_SOURCE_DIR}/shell/backend/apps.cpp
)
# The ShelfFinder QML module (views, models, file operations) is a static library so the Open/Save panels of the
# xdg-desktop-portal backend (portal/) reuse the very same views and models; shelf-finder is main.cpp on top.
qt_add_library(shelffinder STATIC)
set_target_properties(shelffinder PROPERTIES POSITION_INDEPENDENT_CODE ON)
qt_add_qml_module(shelffinder
    URI ShelfFinder
    VERSION 1.0
    QML_FILES ${FINDER_QML_FILES}
    SOURCES
        ${FINDER_CORE_SOURCES}
        src/thumbnails.h src/thumbnails.cpp
        ${CMAKE_SOURCE_DIR}/shelfkit/src/windowshadow.h ${CMAKE_SOURCE_DIR}/shelfkit/src/windowshadow.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/folderstack.h ${CMAKE_SOURCE_DIR}/shell/backend/folderstack.cpp
)
# Finder's menu bar reaches Shelf's global menu through KWin's appmenu protocol (src/menuexport.cpp); a static
# library so the app and tst_finder share one generated protocol client.
enable_language(C)
find_package(Qt6 REQUIRED COMPONENTS WaylandClient WaylandClientPrivate GuiPrivate)
find_package(PlasmaWaylandProtocols REQUIRED)
add_library(finder-menu STATIC src/menuexport.h src/menuexport.cpp)
set_target_properties(finder-menu PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)
qt6_generate_wayland_protocol_client_sources(finder-menu PRIVATE_CODE FILES ${PLASMA_WAYLAND_PROTOCOLS_DIR}/appmenu.xml)
target_include_directories(finder-menu PUBLIC src)
target_link_libraries(finder-menu PUBLIC Qt6::Qml Qt6::Gui Qt6::DBus Qt6::WaylandClient Qt6::WaylandClientPrivate Qt6::GuiPrivate)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(finder-menu PRIVATE -mno-direct-extern-access)
endif()
target_include_directories(shelffinder PUBLIC src ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelffinder PUBLIC Qt6::Quick Qt6::QuickControls2 Qt6::DBus shelfkit KF6::WindowSystem
                      KF6::KIOCore KF6::KIOGui KF6::Solid KF6::Archive KF6::Service)

qt_add_executable(shelf-finder src/main.cpp)
target_link_libraries(shelf-finder PRIVATE shelffinder shelffinderplugin finder-menu)
shelf_shared_fonts(shelf-finder)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    foreach(t shelffinder shelffinderplugin shelf-finder)
        target_compile_options(${t} PRIVATE -mno-direct-extern-access)
    endforeach()
endif()
# PDF thumbnails (src/thumbnails.cpp) when Poppler is there; KIO's PDF thumbnailer is a separate package
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(FINDER_POPPLER QUIET IMPORTED_TARGET poppler-qt6)
endif()
if(TARGET PkgConfig::FINDER_POPPLER)
    target_link_libraries(shelffinder PUBLIC PkgConfig::FINDER_POPPLER)
    target_compile_definitions(shelffinder PRIVATE SHELF_HAVE_POPPLER=1)
endif()

install(TARGETS shelf-finder ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.finder.desktop DESTINATION ${KDE_INSTALL_APPDIR})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_finder tests/tst_finder.cpp ${FINDER_CORE_SOURCES})
    target_include_directories(tst_finder PRIVATE src ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
    set_target_properties(tst_finder PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_finder PRIVATE shelfkit Qt6::Test Qt6::Qml Qt6::Gui Qt6::DBus KF6::KIOCore KF6::KIOGui KF6::Solid
                      KF6::WindowSystem KF6::Archive KF6::Service finder-menu)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_finder PRIVATE -mno-direct-extern-access)
    endif()
    add_test(NAME finder-core COMMAND tst_finder)
    # KIO won't trash files on tmpfs, and /tmp is tmpfs on Arch: keep the test's temp dirs on the build disk.
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/test-tmp)
    set_tests_properties(finder-core PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;TMPDIR=${CMAKE_CURRENT_BINARY_DIR}/test-tmp")
    # name order must not depend on the build user's locale (makepkg over ssh/sudo often runs with LANG=C)
    add_test(NAME finder-core-c-locale COMMAND tst_finder names model bigFolder)
    set_tests_properties(finder-core-c-locale PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;TMPDIR=${CMAKE_CURRENT_BINARY_DIR}/test-tmp;LANG=C;LC_ALL=C")
endif()
