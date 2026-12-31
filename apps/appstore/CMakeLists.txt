# App Store (IDEA.md 6.7): Golden Gate App Store layout on ShelfKit. Flathub apps through libflatpak (installed refs,
# updates, transactions on a worker thread), AppStream metadata parsed from the remotes' appstream.xml, Arch's packages through
# PackageKit (D-Bus; docs/packagekit.md), the AUR through git and makepkg in a sandbox (docs/aur.md). The QML module is a static library so the app, the state-machine tests and the page smoke test
# load the same code. Follows the shell's appearance (ShellSettings, same as Settings/Calculator).
find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 DBus Network)
find_package(KF6WindowSystem REQUIRED)
find_package(PkgConfig REQUIRED)
find_package(ZLIB REQUIRED)   # Arch's catalog is compressed
pkg_check_modules(FLATPAK IMPORTED_TARGET flatpak>=1.14)
if(NOT FLATPAK_FOUND)
    message(WARNING "libflatpak not found: shelf-appstore is not built")
    return()
endif()

set(APPSTORE_QML
    Main Sidebar Toolbar Page PageTitle SectionHeader NoCatalog DiscoverPage SectionPage CategoriesPage UpdatesPage
    ProductPage QuestionSheet HeroCard StoryCard AppRow AppGrid AppIconImage GetButton ScreenshotCarousel InfoItem EmptyState
    PackagePage ReviewSheet LogSheet SearchField SourceTag TextLink PillButton Warnings
)
set(APPSTORE_QML_FILES)
foreach(f ${APPSTORE_QML})
    set(file qml/${f}.qml)
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${f}.qml)
    list(APPEND APPSTORE_QML_FILES ${file})
endforeach()
# System Settings' segmented control, the same file
set(_segmented ${CMAKE_SOURCE_DIR}/apps/settings/qml/controls/Segmented.qml)
set_source_files_properties(${_segmented} PROPERTIES QT_RESOURCE_ALIAS Segmented.qml)
list(APPEND APPSTORE_QML_FILES ${_segmented})

set(APPSTORE_CORE_SOURCES
    src/catalog.h src/catalog.cpp
    src/backend.h
    src/store.h src/store.cpp
    src/fakebackend.h src/fakebackend.cpp
    src/flatpakbackend.h src/flatpakbackend.cpp
    src/packagekitbackend.h src/packagekitbackend.cpp
    src/packages.h src/packages.cpp
    src/aurclient.h src/aurclient.cpp
    src/aurbackend.h src/aurbackend.cpp
    ${CMAKE_SOURCE_DIR}/apps/common/packagekit.h ${CMAKE_SOURCE_DIR}/apps/common/packagekit.cpp
    src/imagecache.h src/imagecache.cpp
)

qt_add_library(shelfappstore STATIC)
qt_add_qml_module(shelfappstore
    URI ShelfAppStore
    VERSION 1.0
    QML_FILES ${APPSTORE_QML_FILES}
    SOURCES
        ${APPSTORE_CORE_SOURCES}
        ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp
)
qt_add_resources(shelfappstore "appstore_data" PREFIX /appstore BASE data FILES data/featured.json)
target_include_directories(shelfappstore PUBLIC src ${CMAKE_SOURCE_DIR}/apps/common ${CMAKE_SOURCE_DIR}/shell/backend
                           ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelfappstore PUBLIC Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Network shelfkit
                      PkgConfig::FLATPAK ZLIB::ZLIB)

qt_add_executable(shelf-appstore src/main.cpp)
target_link_libraries(shelf-appstore PRIVATE shelfappstore shelfappstoreplugin KF6::WindowSystem)
shelf_shared_fonts(shelf-appstore)
set(APPSTORE_TARGETS shelfappstore shelfappstoreplugin shelf-appstore)

install(TARGETS shelf-appstore ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.appstore.desktop DESTINATION ${KDE_INSTALL_APPDIR})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    set(_fixture ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures)
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/test-tmp)

    add_executable(tst_appstore_catalog tests/tst_catalog.cpp)
    target_link_libraries(tst_appstore_catalog PRIVATE shelfappstore Qt6::Test)
    target_compile_definitions(tst_appstore_catalog PRIVATE FIXTURE_DIR="${_fixture}")
    add_test(NAME appstore-catalog COMMAND tst_appstore_catalog)

    add_executable(tst_appstore_store tests/tst_store.cpp)
    target_link_libraries(tst_appstore_store PRIVATE shelfappstore Qt6::Test)
    target_compile_definitions(tst_appstore_store PRIVATE FIXTURE_DIR="${_fixture}"
                               FEATURED_JSON="${CMAKE_CURRENT_SOURCE_DIR}/data/featured.json")
    add_test(NAME appstore-store COMMAND tst_appstore_store)
    list(APPEND APPSTORE_TARGETS tst_appstore_catalog tst_appstore_store)

    find_program(DBUS_DAEMON dbus-daemon)
    if(DBUS_DAEMON)
        add_executable(tst_appstore_packagekit tests/tst_packagekit.cpp tests/fakepackagekit.h)
        target_link_libraries(tst_appstore_packagekit PRIVATE shelfappstore Qt6::Test)
        target_compile_definitions(tst_appstore_packagekit PRIVATE FIXTURE_DIR="${_fixture}" ARCH_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/arch")
        add_test(NAME appstore-packagekit COMMAND tst_appstore_packagekit)
        add_executable(pkdrive tests/pkdrive.cpp)
        target_link_libraries(pkdrive PRIVATE shelfappstore)
        add_executable(aurlook tests/aurlook.cpp)
        target_link_libraries(aurlook PRIVATE shelfappstore)
        list(APPEND APPSTORE_TARGETS tst_appstore_packagekit pkdrive aurlook)
        # The AUR: stand-ins for the server, pacman and makepkg; the sandbox around the build is real
        find_program(BWRAP bwrap)
        find_program(BSDTAR bsdtar)
        find_program(GIT git)
        find_program(VERCMP vercmp)
        if(BWRAP AND BSDTAR AND GIT AND VERCMP)
            add_executable(tst_appstore_aur tests/tst_aur.cpp tests/fakepackagekit.h)
            target_link_libraries(tst_appstore_aur PRIVATE shelfappstore Qt6::Test)
            target_compile_definitions(tst_appstore_aur PRIVATE AUR_TOOLS="${CMAKE_SOURCE_DIR}/tools/dev/aur")
            add_test(NAME appstore-aur COMMAND tst_appstore_aur)
            set_tests_properties(appstore-aur PROPERTIES TIMEOUT 240)
            list(APPEND APPSTORE_TARGETS tst_appstore_aur)
        endif()
    endif()

    # Real libflatpak transactions against a throwaway local repo, in a temporary user installation
    # (FLATPAK_USER_DIR/FLATPAK_SYSTEM_DIR point into the test's temp dir: the machine's installations are never used).
    find_program(FLATPAK_EXECUTABLE flatpak)
    if(FLATPAK_EXECUTABLE)
        add_executable(tst_appstore_flatpak tests/tst_flatpak.cpp)
        target_link_libraries(tst_appstore_flatpak PRIVATE shelfappstore Qt6::Test)
        target_compile_definitions(tst_appstore_flatpak PRIVATE FLATPAK_EXECUTABLE="${FLATPAK_EXECUTABLE}")
        add_test(NAME appstore-flatpak-transactions COMMAND tst_appstore_flatpak)
        set_tests_properties(appstore-flatpak-transactions PROPERTIES
                             ENVIRONMENT "TMPDIR=${CMAKE_CURRENT_BINARY_DIR}/test-tmp" TIMEOUT 120)
        list(APPEND APPSTORE_TARGETS tst_appstore_flatpak)
    endif()

    # Every page loads offscreen (light and dark) with no QML runtime error, on the fixture catalog + demo backend
    add_test(NAME appstore-qml-smoke
             COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/qml-smoke.sh $<TARGET_FILE:shelf-appstore> ${_fixture})
endif()

# libshelfkit exports PROTECTED symbols (Qt reduce-relocations); consumers must not use direct extern access
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    foreach(t ${APPSTORE_TARGETS})
        target_compile_options(${t} PRIVATE -mno-direct-extern-access)
    endforeach()
endif()
