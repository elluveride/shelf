# Finder (IDEA.md 6.1): a QML app on ShelfKit, KIO for listing, file operations and thumbnails. The Applications
# folder reuses the shell's AppsModel (shell/backend/apps.cpp, compiled in like shelf-settings compiles the shell's
# ShellSettings, which it also uses to follow Shelf's appearance).
find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 DBus)
find_package(KF6WindowSystem REQUIRED)
find_package(KF6KIO REQUIRED)
find_package(KF6Solid REQUIRED)
find_package(KF6Archive REQUIRED)   # File > Compress, expanding archives
find_package(KF6Service REQUIRED)   # Open With

qt_add_executable(shelf-finder src/main.cpp)
set(FINDER_QML
    Main FinderWindow Browser Sidebar Toolbar ToolCapsule ToolButton TabBar FileIcon IconView ListModeView ColumnView
    GalleryView PreviewPane PathBar StatusBar ActionMenu GoToFolder GetInfoWindow InfoSection EmptyTrashAlert
    RenameField EmptyState TypeSelect FinderScrollBar SmoothWheel
)
set(FINDER_QML_FILES)
foreach(f ${FINDER_QML})
    set(file qml/${f}.qml)
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${f}.qml)
    list(APPEND FINDER_QML_FILES ${file})
endforeach()
# the Dock's document icon (sheet + folded corner + extension), shared rather than copied
set(FINDER_SHARED_QML ${CMAKE_SOURCE_DIR}/shell/dock/DocIcon.qml)
set_source_files_properties(${FINDER_SHARED_QML} PROPERTIES QT_RESOURCE_ALIAS DocIcon.qml)

set(FINDER_CORE_SOURCES
    src/finderutil.h src/finderutil.cpp
    src/finderconfig.h src/finderconfig.cpp
    src/foldermodel.h src/foldermodel.cpp
    src/fileops.h src/fileops.cpp
    src/places.h src/places.cpp
    ${CMAKE_SOURCE_DIR}/shell/backend/apps.h ${CMAKE_SOURCE_DIR}/shell/backend/apps.cpp
)
qt_add_qml_module(shelf-finder
    URI ShelfFinder
    VERSION 1.0
    QML_FILES ${FINDER_QML_FILES} ${FINDER_SHARED_QML}
    SOURCES
        ${FINDER_CORE_SOURCES}
        src/thumbnails.h src/thumbnails.cpp
        src/docicon.h src/docicon.cpp
        ${CMAKE_SOURCE_DIR}/shelfkit/src/windowshadow.h ${CMAKE_SOURCE_DIR}/shelfkit/src/windowshadow.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/folderstack.h ${CMAKE_SOURCE_DIR}/shell/backend/folderstack.cpp
)
target_include_directories(shelf-finder PRIVATE src ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelf-finder PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::DBus shelfkit KF6::WindowSystem
                      KF6::KIOCore KF6::KIOGui KF6::Solid KF6::Archive KF6::Service)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(shelf-finder PRIVATE -mno-direct-extern-access)
endif()

install(TARGETS shelf-finder ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.finder.desktop DESTINATION ${KDE_INSTALL_APPDIR})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_finder tests/tst_finder.cpp ${FINDER_CORE_SOURCES})
    target_include_directories(tst_finder PRIVATE src ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
    set_target_properties(tst_finder PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_finder PRIVATE Qt6::Test Qt6::Qml Qt6::Gui Qt6::DBus KF6::KIOCore KF6::KIOGui KF6::Solid
                      KF6::WindowSystem KF6::Archive KF6::Service)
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
